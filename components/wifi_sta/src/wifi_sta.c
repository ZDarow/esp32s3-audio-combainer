/*
 * SPDX-FileCopyrightText: 2026 Kilo Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Wi-Fi STA (клиент) компонент для подключения к беспроводной сети.
 * Обеспечивает инициализацию, подключение и ожидание IP-адреса.
 *
 * Архитектура событий:
 *   app_wifi_init() → esp_wifi_start() → WIFI_EVENT_STA_START → esp_wifi_connect()
 *                                 → WIFI_EVENT_STA_CONNECTED
 *                                 → IP_EVENT_STA_GOT_IP → ready for audio pipeline
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "nvs.h"

#include "wifi_sta.h"

static const char *TAG = "wifi_sta";

/* Биты группы событий Wi-Fi */
#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAIL_BIT       BIT1
#define WIFI_GOT_IP_BIT     BIT2

/* Максимальное количество попыток повторного подключения */
#define MAXIMUM_RETRY       5

/* Сетевой интерфейс STA */
static esp_netif_t *s_sta_netif = NULL;

/* Группа событий для синхронизации */
static EventGroupHandle_t s_wifi_event_group = NULL;

/* Счётчик попыток подключения */
static int s_retry_num = 0;

/* Флаг первичного подключения */
static bool s_is_connected = false;

/* SSID и пароль для применения при старте */
static char s_sta_ssid[32] = {0};
static char s_sta_password[64] = {0};
static bool s_config_pending = false;

/* ============================================================================
 * Обработчики событий Wi-Fi
 * ============================================================================ */

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                                int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_STA_START:
                ESP_LOGI(TAG, "Wi-Fi STA запущен");
                /* Применяем конфигурацию, если она была установлена до start */
                if (s_config_pending) {
                    ESP_LOGI(TAG, "Применение конфигурации Wi-Fi для сети: %s", s_sta_ssid);
                    wifi_config_t wifi_config = {0};
                    strncpy((char *)wifi_config.sta.ssid, s_sta_ssid,
                            sizeof(wifi_config.sta.ssid) - 1);
                    if (s_sta_password[0] != '\0') {
                        strncpy((char *)wifi_config.sta.password, s_sta_password,
                                sizeof(wifi_config.sta.password) - 1);
                        wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
                    } else {
                        wifi_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
                    }
                    wifi_config.sta.pmf_cfg.capable = true;
                    wifi_config.sta.pmf_cfg.required = false;
                    esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
                    s_config_pending = false;
                }
                ESP_LOGI(TAG, "Wi-Fi STA запущен, подключение...");
                esp_wifi_connect();
                break;

            case WIFI_EVENT_STA_CONNECTED:
                ESP_LOGI(TAG, "Wi-Fi подключён к точке доступа");
                s_retry_num = 0;
                break;

            case WIFI_EVENT_STA_DISCONNECTED:
                ESP_LOGW(TAG, "Wi-Fi отключён от точки доступа");
                if (s_retry_num < MAXIMUM_RETRY) {
                    esp_wifi_connect();
                    s_retry_num++;
                    ESP_LOGI(TAG, "Попытка повторного подключения %d/%d",
                             s_retry_num, MAXIMUM_RETRY);
                } else {
                    xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
                }
                s_is_connected = false;
                xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
                break;

            default:
                break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "Получен IP-адрес: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        s_is_connected = true;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT | WIFI_GOT_IP_BIT);
    }
}

/* ============================================================================
 * Публичный API
 * ============================================================================ */

esp_err_t app_wifi_init(const char *ssid, const char *password)
{
    esp_err_t ret;

    if (ssid == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Сохраняем SSID и пароль для применения при WIFI_EVENT_STA_START */
    strncpy(s_sta_ssid, ssid, sizeof(s_sta_ssid) - 1);
    if (password != NULL) {
        strncpy(s_sta_password, password, sizeof(s_sta_password) - 1);
    }
    s_config_pending = true;

    /* Инициализировать NVS (требуется для Wi-Fi) */
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS требует форматирования, переформатирование...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать NVS: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Инициализировать сетевой стек (если ещё не инициализирован) */
    ret = esp_netif_init();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Не удалось инициализировать esp_netif: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Создать цикл событий по умолчанию */
    ret = esp_event_loop_create_default();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Не удалось создать цикл событий: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Создать STA сетевой интерфейс */
    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (s_sta_netif == NULL) {
        ESP_LOGE(TAG, "Не удалось создать STA интерфейс");
        return ESP_ERR_NO_MEM;
    }

    /* Инициализировать Wi-Fi с конфигурацией по умолчанию */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ret = esp_wifi_init(&cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать Wi-Fi: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Создать группу событий */
    s_wifi_event_group = xEventGroupCreate();
    if (s_wifi_event_group == NULL) {
        ESP_LOGE(TAG, "Не удалось создать группу событий");
        return ESP_ERR_NO_MEM;
    }

    /* Регистрировать обработчики событий */
    ret = esp_event_handler_instance_register(WIFI_EVENT,
                                              ESP_EVENT_ANY_ID,
                                              &wifi_event_handler,
                                              NULL, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не зарегистрировать обработчик WIFI_EVENT: %s",
                 esp_err_to_name(ret));
        return ret;
    }

    ret = esp_event_handler_instance_register(IP_EVENT,
                                              IP_EVENT_STA_GOT_IP,
                                              &wifi_event_handler,
                                              NULL, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не зарегистрировать обработчик IP_EVENT: %s",
                 esp_err_to_name(ret));
        return ret;
    }

    /* Настроить режим Wi-Fi STA */
    ret = esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось установить режим STA: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Запустить Wi-Fi — connect произойдёт в обработчике WIFI_EVENT_STA_START */
    ret = esp_wifi_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось запустить Wi-Fi: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Wi-Fi STA инициализирован, ожидание подключения...");
    return ESP_OK;
}

esp_err_t app_wifi_disconnect(void)
{
    esp_err_t ret = esp_wifi_disconnect();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось отключиться: %s", esp_err_to_name(ret));
        return ret;
    }
    s_is_connected = false;
    xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT | WIFI_GOT_IP_BIT);
    return ESP_OK;
}

esp_err_t app_wifi_wait_for_ip(uint32_t timeout_ms, esp_ip4_addr_t *ip_out)
{
    if (s_wifi_event_group == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                           WIFI_GOT_IP_BIT | WIFI_FAIL_BIT,
                                           pdFALSE,   /* не очищать биты при выходе */
                                           pdFALSE,   /* ждать любой бит */
                                           pdMS_TO_TICKS(timeout_ms));

    if (bits & WIFI_GOT_IP_BIT) {
        if (ip_out != NULL && s_sta_netif != NULL) {
            esp_netif_ip_info_t ip_info;
            if (esp_netif_get_ip_info(s_sta_netif, &ip_info) == ESP_OK) {
                *ip_out = ip_info.ip;
            }
        }
        return ESP_OK;
    }

    if (bits & WIFI_FAIL_BIT) {
        ESP_LOGE(TAG, "Не удалось подключиться к Wi-Fi после %d попыток", MAXIMUM_RETRY);
        return ESP_FAIL;
    }

    ESP_LOGW(TAG, "Таймаут ожидания IP-адреса (%d мс)", timeout_ms);
    return ESP_ERR_TIMEOUT;
}

esp_err_t app_wifi_get_ip(esp_ip4_addr_t *ip_out)
{
    if (ip_out == NULL || s_sta_netif == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_netif_ip_info_t ip_info;
    if (esp_netif_get_ip_info(s_sta_netif, &ip_info) != ESP_OK) {
        return ESP_ERR_INVALID_STATE;
    }

    if (ip_info.ip.addr == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    *ip_out = ip_info.ip;
    return ESP_OK;
}

bool app_wifi_is_connected(void)
{
    return s_is_connected;
}

bool app_wifi_load_saved_config(char *ssid, size_t ssid_size,
                                 char *password, size_t password_size)
{
    if (ssid == NULL || ssid_size == 0 || password == NULL || password_size == 0) {
        return false;
    }

    nvs_handle handle;
    esp_err_t ret = nvs_open("wifi_settings", NVS_READONLY, &handle);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Не удалось открыть NVS для чтения Wi-Fi настроек: %s",
                 esp_err_to_name(ret));
        return false;
    }

    size_t ssid_len = ssid_size;
    ret = nvs_get_str(handle, "ssid", ssid, &ssid_len);
    if (ret != ESP_OK) {
        nvs_close(handle);
        return false;
    }

    size_t pass_len = password_size;
    ret = nvs_get_str(handle, "password", password, &pass_len);
    if (ret != ESP_OK) {
        /* Пароль может быть отсутствующим (открытая сеть) */
        password[0] = '\0';
    }

    nvs_close(handle);
    ESP_LOGI(TAG, "Загружены сохранённые настройки Wi-Fi: SSID=%s", ssid);
    return true;
}

esp_err_t app_wifi_switch_to_sta_only(void)
{
    esp_err_t ret = esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось переключиться в режим STA: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "Переключён в режим STA");
    return ESP_OK;
}
