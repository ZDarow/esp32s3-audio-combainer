/*
 * SPDX-FileCopyrightText: 2026 Kilo Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * DLNA MediaRenderer компонент — SSDP обнаружение
 *
 * Реализует обнаружение устройства в локальной сети через SSDP протокол
 * (UDP порт 1900, мультикаст 239.255.255.250).
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"

#include "dlna_renderer.h"
#include "dlna_http.h"
#include "audio_pipeline.h"

static const char *TAG = "dlna_renderer";

/* SSDP константы */
#define SSDP_PORT             1900
#define SSDP_MULTICAST_ADDR   "239.255.255.250"
#define SSDP_MX_SECONDS       3
#define SSDP_SEARCH_TARGET    "urn:schemas-upnp-org:device:MediaRenderer:1"
#define SSDP_NOTIFY_INTERVAL  30000  /* 30 секунд */

/* Устройство */
#define DLNA_FRIENDLY_NAME    "ESP32-S3 Audio Renderer"
#define DLNA_MODEL_NAME       "AudioCombainer"
#define DLNA_MODEL_NUMBER     "1.0"
#define DLNA_MANUFACTURER     "Kilo Project"

/* Статус рендерера */
static bool s_renderer_running = false;

/* Дескриптор аудиопайплайна для управления воспроизведением */
void *s_audio_pipeline = NULL;

/* Состояние воспроизведения (для SOAP ответов) */
static int s_playback_state = 0;      /* 0=stopped, 1=playing, 2=paused */
static int s_volume = 80;             /* Громкость 0..100 */
static bool s_mute = false;           /* Режим тишины */
static int s_volume_before_mute = 80; /* Громкость до выключения звука */
static char s_current_url[256] = {0}; /* Текущий URL трека */
static char s_current_title[128] = {0}; /* Текущее название трека */

/* Задача SSDP */
static TaskHandle_t s_ssdp_task = NULL;

/* Группа событий */
static EventGroupHandle_t s_ssdp_event_group = NULL;
#define SSDP_BIT_STOPPED  BIT0

/* ============================================================================
 * SSDP функции
 * ============================================================================ */

/* Построить ответ на M-SEARCH */
static size_t ssdp_build_search_response(char *out, size_t out_size,
                                          const char *location_url)
{
    const char *format =
        "HTTP/1.1 200 OK\r\n"
        "CACHE-CONTROL: max-age=%d\r\n"
        "ST: %s\r\n"
        "USN: uuid:%s::%s\r\n"
        "EXT:\r\n"
        "SERVER: ESP32-S3/1.0 UPnP/1.0 AudioCombainer/1.0\r\n"
        "LOCATION: %s\r\n"
        "\r\n";

    return snprintf(out, out_size, format,
        SSDP_MX_SECONDS,
        SSDP_SEARCH_TARGET,
        DLNA_MODEL_NUMBER,
        SSDP_SEARCH_TARGET,
        location_url);
}

/* Построить NOTIFY alive сообщение */
static size_t ssdp_build_notify_alive(char *out, size_t out_size,
                                       const char *location_url)
{
    const char *format =
        "NOTIFY * HTTP/1.1\r\n"
        "HOST: %s:%d\r\n"
        "CACHE-CONTROL: max-age=%d\r\n"
        "LOCATION: %s\r\n"
        "NT: %s\r\n"
        "NTS: ssdp:alive\r\n"
        "SERVER: ESP32-S3/1.0 UPnP/1.0 AudioCombainer/1.0\r\n"
        "USN: uuid:%s::%s\r\n"
        "\r\n";

    return snprintf(out, out_size, format,
        SSDP_MULTICAST_ADDR, SSDP_PORT,
        SSDP_MX_SECONDS,
        location_url,
        SSDP_SEARCH_TARGET,
        DLNA_MODEL_NUMBER,
        SSDP_SEARCH_TARGET);
}

/* Задача SSDP — прослушивает M-SEARCH и отправляет NOTIFY alive */
static void ssdp_task(void *pvParameters)
{
    int sock = -1;
    struct sockaddr_in dest_addr;
    char rx_buffer[1024];
    char tx_buffer[1024];
    char location_url[256];

    snprintf(location_url, sizeof(location_url),
        "http://0.0.0.0:%d/description.xml", SSDP_PORT);

    /* Создаём UDP сокет */
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Не удалось создать сокет: errno %d", errno);
        vTaskDelete(NULL);
        return;
    }

    /* Разрешаем переиспользование адреса */
    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    /* Привязываем к порту 1900 */
    dest_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_port = htons(SSDP_PORT);

    if (bind(sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr)) < 0) {
        ESP_LOGE(TAG, "Не удалось привязаться к порту %d: errno %d", SSDP_PORT, errno);
        close(sock);
        vTaskDelete(NULL);
        return;
    }

    /* Добавляем membership в мультикаст группу */
    struct ip_mreq mreq;
    mreq.imr_multiaddr.s_addr = inet_addr(SSDP_MULTICAST_ADDR);
    mreq.imr_interface.s_addr = htonl(INADDR_ANY);
    setsockopt(sock, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq));

    /* Таймаут на приём */
    struct timeval tv;
    tv.tv_sec = 1;
    tv.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    ESP_LOGI(TAG, "SSDP задача запущена на порту %d", SSDP_PORT);

    /* Отправляем первичный NOTIFY alive */
    size_t len = ssdp_build_notify_alive(tx_buffer, sizeof(tx_buffer), location_url);
    struct sockaddr_in multicast_addr;
    multicast_addr.sin_family = AF_INET;
    multicast_addr.sin_port = htons(SSDP_PORT);
    multicast_addr.sin_addr.s_addr = inet_addr(SSDP_MULTICAST_ADDR);
    sendto(sock, tx_buffer, len, 0, (struct sockaddr *)&multicast_addr, sizeof(multicast_addr));

    while (1) {
        /* Проверяем остановку */
        EventBits_t bits = xEventGroupWaitBits(s_ssdp_event_group,
                                               SSDP_BIT_STOPPED,
                                               pdFALSE, pdFALSE, 0);
        if (bits & SSDP_BIT_STOPPED) {
            break;
        }

        /* Ожидаем входящие пакеты */
        struct sockaddr_in source_addr;
        socklen_t socklen = sizeof(source_addr);
        int len = recvfrom(sock, rx_buffer, sizeof(rx_buffer) - 1, 0,
                           (struct sockaddr *)&source_addr, &socklen);

        if (len < 0) {
            continue;
        }

        rx_buffer[len] = '\0';

        /* Проверяем на M-SEARCH */
        if (strstr(rx_buffer, "M-SEARCH") != NULL &&
            strstr(rx_buffer, SSDP_SEARCH_TARGET) != NULL) {
            ESP_LOGD(TAG, "Получен M-SEARCH");

            /* Формируем ответ */
            size_t resp_len = ssdp_build_search_response(tx_buffer, sizeof(tx_buffer), location_url);

            /* Отправляем ответ отправителю */
            sendto(sock, tx_buffer, resp_len, 0,
                   (struct sockaddr *)&source_addr, socklen);
        }
    }

    /* Отправляем NOTIFY byebye перед остановкой */
    len = ssdp_build_notify_alive(tx_buffer, sizeof(tx_buffer), location_url);
    /* Меняем NTS на byebye (простая замена) */
    char *nts_pos = strstr(tx_buffer, "NTS: ssdp:alive");
    if (nts_pos) {
        memcpy(nts_pos, "NTS: ssdp:byebye", 16);
    }
    sendto(sock, tx_buffer, len, 0,
           (struct sockaddr *)&multicast_addr, sizeof(multicast_addr));

    close(sock);
    vTaskDelete(NULL);
}

/* ============================================================================
 * Публичный API
 * ============================================================================ */

esp_err_t dlna_renderer_init(void)
{
    if (s_renderer_running) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Создаём группу событий */
    s_ssdp_event_group = xEventGroupCreate();
    if (s_ssdp_event_group == NULL) {
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "DLNA MediaRenderer инициализирован");
    return ESP_OK;
}

esp_err_t dlna_renderer_start(void)
{
    if (s_renderer_running) {
        return ESP_ERR_INVALID_STATE;
    }

    s_renderer_running = true;

    /* Инициализируем систему GENA подписок */
    esp_err_t ret = dlna_subscriptions_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать GENA подписки: %s", esp_err_to_name(ret));
        s_renderer_running = false;
        return ret;
    }

    /* Запускаем HTTP сервер DLNA */
    ret = dlna_http_server_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось запустить HTTP сервер: %s", esp_err_to_name(ret));
        dlna_subscriptions_deinit();
        s_renderer_running = false;
        return ret;
    }

    /* Запускаем задачу SSDP */
    if (xTaskCreate(ssdp_task, "ssdp_task", 8192, NULL, 5, &s_ssdp_task) != pdPASS) {
        dlna_http_server_stop();
        dlna_subscriptions_deinit();
        s_renderer_running = false;
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "DLNA MediaRenderer запущен");
    return ESP_OK;
}

esp_err_t dlna_renderer_stop(void)
{
    if (!s_renderer_running) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Останавливаем HTTP сервер DLNA */
    dlna_http_server_stop();

    /* Сигнализируем задаче остановиться */
    xEventGroupSetBits(s_ssdp_event_group, SSDP_BIT_STOPPED);

    /* Ждем завершения задачи */
    if (s_ssdp_task) {
        vTaskDelete(s_ssdp_task);
        s_ssdp_task = NULL;
    }

    /* Освобождаем систему подписок */
    dlna_subscriptions_deinit();

    s_renderer_running = false;
    ESP_LOGI(TAG, "DLNA MediaRenderer остановлен");
    return ESP_OK;
}

esp_err_t dlna_renderer_destroy(void)
{
    if (s_renderer_running) {
        return ESP_ERR_INVALID_STATE;
    }

    if (s_ssdp_event_group) {
        vEventGroupDelete(s_ssdp_event_group);
        s_ssdp_event_group = NULL;
    }

    ESP_LOGI(TAG, "DLNA MediaRenderer уничтожен");
    return ESP_OK;
}

esp_err_t dlna_renderer_get_status(bool *running)
{
    if (running == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *running = s_renderer_running;
    return ESP_OK;
}

esp_err_t dlna_renderer_set_track(const char *url, const char *title)
{
    if (url == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    strncpy(s_current_url, url, sizeof(s_current_url) - 1);
    s_current_url[sizeof(s_current_url) - 1] = '\0';
    if (title) {
        strncpy(s_current_title, title, sizeof(s_current_title) - 1);
        s_current_title[sizeof(s_current_title) - 1] = '\0';
    }
    ESP_LOGI(TAG, "Set track: %s (%s)", s_current_url, s_current_title);

    if (s_audio_pipeline != NULL) {
        esp_err_t ret = audio_pipeline_set_track(s_audio_pipeline, url);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "audio_pipeline_set_track failed: %s", esp_err_to_name(ret));
            return ret;
        }
    }
    dlna_renderer_notify_lastchange_avtransport();
    return ESP_OK;
}

esp_err_t dlna_renderer_play(void)
{
    s_playback_state = 1;
    ESP_LOGI(TAG, "Play");

    if (s_audio_pipeline != NULL) {
        esp_err_t ret = audio_pipeline_play(s_audio_pipeline);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "audio_pipeline_play failed: %s", esp_err_to_name(ret));
            s_playback_state = 0;
            return ret;
        }
    }
    dlna_renderer_notify_lastchange_avtransport();
    return ESP_OK;
}

esp_err_t dlna_renderer_pause(void)
{
    s_playback_state = 2;
    ESP_LOGI(TAG, "Pause");

    if (s_audio_pipeline != NULL) {
        esp_err_t ret = audio_pipeline_pause(s_audio_pipeline);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "audio_pipeline_pause failed: %s", esp_err_to_name(ret));
            s_playback_state = 1;
            return ret;
        }
    }
    dlna_renderer_notify_lastchange_avtransport();
    return ESP_OK;
}

esp_err_t dlna_renderer_stop_playback(void)
{
    s_playback_state = 0;
    ESP_LOGI(TAG, "Stop playback");

    if (s_audio_pipeline != NULL) {
        esp_err_t ret = audio_pipeline_stop(s_audio_pipeline);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "audio_pipeline_stop failed: %s", esp_err_to_name(ret));
            return ret;
        }
    }
    dlna_renderer_notify_lastchange_avtransport();
    return ESP_OK;
}

esp_err_t dlna_renderer_seek(const char *unit, const char *target)
{
    if (unit == NULL || target == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_LOGI(TAG, "Seek: unit=%s, target=%s", unit, target);
    /* audio_pipeline не поддерживает seek — фиксируем запрос, но не перематываем поток */
    return ESP_OK;
}

esp_err_t dlna_renderer_set_volume(int volume)
{
    if (volume < 0 || volume > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    s_volume = volume;
    ESP_LOGI(TAG, "Set volume: %d", s_volume);

    if (s_audio_pipeline != NULL) {
        esp_err_t ret = audio_pipeline_set_volume(s_audio_pipeline, volume);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "audio_pipeline_set_volume failed: %s", esp_err_to_name(ret));
            return ret;
        }
    }
    dlna_renderer_notify_lastchange_renderingcontrol();
    return ESP_OK;
}

esp_err_t dlna_renderer_set_mute(bool mute)
{
    s_mute = mute;
    ESP_LOGI(TAG, "Set mute: %s", mute ? "true" : "false");

    if (s_audio_pipeline != NULL) {
        if (mute) {
            /* Запомнить текущую громкость и установить 0 */
            int current_vol;
            esp_err_t ret = audio_pipeline_get_volume(s_audio_pipeline, &current_vol);
            if (ret == ESP_OK) {
                s_volume_before_mute = current_vol;
            }
            ret = audio_pipeline_set_volume(s_audio_pipeline, 0);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "audio_pipeline_set_volume(0) failed: %s", esp_err_to_name(ret));
                return ret;
            }
        } else {
            /* Восстановить громкость до mute */
            esp_err_t ret = audio_pipeline_set_volume(s_audio_pipeline, s_volume_before_mute);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "audio_pipeline_set_volume(restore) failed: %s", esp_err_to_name(ret));
                return ret;
            }
        }
    }
    dlna_renderer_notify_lastchange_renderingcontrol();
    return ESP_OK;
}

esp_err_t dlna_renderer_get_mute(bool *mute)
{
    if (mute == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *mute = s_mute;
    return ESP_OK;
}

esp_err_t dlna_renderer_get_volume(int *volume)
{
    if (volume == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_audio_pipeline != NULL) {
        esp_err_t ret = audio_pipeline_get_volume(s_audio_pipeline, volume);
        if (ret == ESP_OK) {
            s_volume = *volume;
            return ESP_OK;
        }
        ESP_LOGW(TAG, "audio_pipeline_get_volume failed, using cached: %s", esp_err_to_name(ret));
    }

    *volume = s_volume;
    return ESP_OK;
}

esp_err_t dlna_renderer_get_state(int *state)
{
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_audio_pipeline != NULL) {
        audio_state_t audio_state;
        esp_err_t ret = audio_pipeline_get_state(s_audio_pipeline, &audio_state);
        if (ret == ESP_OK) {
            switch (audio_state) {
                case AUDIO_STATE_PLAYING:
                    s_playback_state = 1;
                    break;
                case AUDIO_STATE_PAUSED:
                    s_playback_state = 2;
                    break;
                case AUDIO_STATE_STOPPED:
                case AUDIO_STATE_IDLE:
                case AUDIO_STATE_BUFFERING:
                case AUDIO_STATE_ERROR:
                default:
                    s_playback_state = 0;
                    break;
            }
        } else {
            ESP_LOGW(TAG, "audio_pipeline_get_state failed, using cached: %s", esp_err_to_name(ret));
        }
    }

    *state = s_playback_state;
    return ESP_OK;
}

esp_err_t dlna_renderer_set_pipeline(void *pipeline)
{
    if (pipeline == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    s_audio_pipeline = pipeline;
    ESP_LOGI(TAG, "Audio pipeline handle set");
    return ESP_OK;
}
