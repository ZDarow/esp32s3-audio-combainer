/*
 * SPDX-FileCopyrightText: 2026 Kilo Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Точка входа приложения: аудиокомбайн на ESP32-S3
 * Этап P2: Аудиопайплайн + Wi-Fi подключение
 *
 * Архитектура:
 *   app_main → Wi-Fi STA → audio_pipeline → HTTP stream → Декодер → Буфер → I2S → DAC/Кодек
 */

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/i2s_std.h"
#include "audio_pipeline.h"
#include "audio_source_manager.h"
#include "wifi_sta.h"
#include "wifi_config.h"
#include "dlna_renderer.h"
#include "yandex_session.h"
#include "yandex_catalog.h"
#include "ota_update.h"
#include "web_socket.h"
#include "settings.h"
#include "captive_portal.h"
#include "audio_player.h"

static const char *TAG = "audio_player";

/* Задача запуска веб-сервера с задержкой для инициализации сети */
static void web_server_task(void *pvParameters);

/* Запустить некритический компонент. При ошибке только предупреждение в логе,
   без прерывания загрузки — устройство продолжает работать без этой функции. */
static void start_optional(const char *what, esp_err_t result)
{
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "%s недоступен: %s", what, esp_err_to_name(result));
    }
}

/* Задача запуска веб-сервера с задержкой для инициализации сети */
static void web_server_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Задача веб-сервера запущена, свободная куча: %d байт",
             esp_get_free_heap_size());
    vTaskDelay(pdMS_TO_TICKS(5000));  /* Подождать инициализации сети */
    esp_err_t ret = ws_server_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Веб-сервер не запущен: %s, свободная куча: %d байт",
                 esp_err_to_name(ret), esp_get_free_heap_size());
    } else {
        ESP_LOGI(TAG, "Веб-сервер успешно запущен, свободная куча: %d байт",
                 esp_get_free_heap_size());
    }
    vTaskDelete(NULL);
}

/* Тестовые URL аудиопотоков (публичные потоки для проверки, из Radio Browser / 72FM) */
static const char *TEST_STREAM_URLS[] = {
    "https://kexp-mp3-128.streamguys1.com/kexp128.mp3",                   /* KEXP Seattle (HTTPS) */
    "http://kexp-mp3-128.streamguys1.com/kexp128.mp3",                   /* KEXP Seattle (HTTP) */
    "http://st01.sslstream.dlf.de/dlf/01/128/mp3/stream.mp3",           /* Deutschlandfunk */
    "http://stream.antenne.de/antenne",                                  /* Antenne Bayern */
    "http://icecast.ndr.de/ndr/njoy/live/mp3/128/stream.mp3",           /* N-JOY */
    "http://byte.fm/stream/bytefm.m3u",                                  /* Byte.fm */
    "http://icecast.radiofrance.fr/fip-midfi.mp3",          /* Radio France FIP (MP3) */
    "http://dl.espressif.com/dl/audio/gs-16b-2c-44100hz.wav",     /* Тестовый WAV от Espressif */
};
#define TEST_STREAM_COUNT (sizeof(TEST_STREAM_URLS) / sizeof(TEST_STREAM_URLS[0]))

/* Текущий индекс потока для автоперебора при сбое */
static size_t g_current_stream_index = 1;

/* Дескриптор пайплайна */
static void *g_pipeline = NULL;

/* Менеджер активного аудиоисточника */
static audio_source_manager_t g_source_manager;

/* ============================================================================
 * Интеграция Яндекс.Музыки с аудиопайплайном и менеджером источников
 * ============================================================================ */

/* Начать воспроизведение станции Яндекс.Музыки через аудиопайплайн.
   Переключает активный источник на YANDEX через менеджер источников. */
static esp_err_t yandex_play_station(const char *stream_url)
{
    if (stream_url == NULL || g_pipeline == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Переключаем источник на Яндекс.Музыку */
    audio_source_result_t src_ret = audio_source_manager_start(&g_source_manager,
                                                               AUDIO_SOURCE_YANDEX);
    if (src_ret == AUDIO_SOURCE_BUSY) {
        /* Otro источник активен — останавливаем его */
        audio_source_t active = audio_source_manager_active(&g_source_manager);
        audio_source_manager_stop(&g_source_manager, active);
        src_ret = audio_source_manager_start(&g_source_manager, AUDIO_SOURCE_YANDEX);
    }
    if (src_ret != AUDIO_SOURCE_OK) {
        ESP_LOGE(TAG, "Не удалось переключить источник на Яндекс.Музыку");
        return ESP_FAIL;
    }

    /* Устанавливаем трек и начинаем воспроизведение */
    esp_err_t ret = audio_pipeline_set_track(g_pipeline, stream_url);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось установить трек Яндекс.Музыки: %s", esp_err_to_name(ret));
        audio_source_manager_stop(&g_source_manager, AUDIO_SOURCE_YANDEX);
        return ret;
    }

    ret = audio_pipeline_play(g_pipeline);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось начать воспроизведение Яндекс.Музыки: %s",
                 esp_err_to_name(ret));
        audio_source_manager_stop(&g_source_manager, AUDIO_SOURCE_YANDEX);
        return ret;
    }

    ESP_LOGI(TAG, "Яндекс.Музыка играет: %s", stream_url);
    return ESP_OK;
}

/* Остановить воспроизведение Яндекс.Музыки. */
static esp_err_t yandex_stop_playback(void)
{
    if (g_pipeline == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret = audio_pipeline_stop(g_pipeline);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось остановить Яндекс.Музыку: %s", esp_err_to_name(ret));
        return ret;
    }

    audio_source_manager_stop(&g_source_manager, AUDIO_SOURCE_YANDEX);
    ESP_LOGI(TAG, "Яндекс.Музыка остановлена");
    return ESP_OK;
}

/* Задача ротации треков Яндекс.Музыки.
 * Получает треки из сессии и передаёт их в аудиопайплайн. */
static void yandex_music_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Задача Яндекс.Музыки запущена");

    /* Создаём сессию */
    if (!yandex_session_create()) {
        ESP_LOGE(TAG, "Не удалось создать сессию Яндекс.Музыки");
        vTaskDelete(NULL);
        return;
    }

    while (1) {
        yandex_session_track_t track;
        if (!yandex_session_next_track(&track)) {
            ESP_LOGW(TAG, "Не удалось получить трек, сессия исчерпана или ошибка");
            vTaskDelay(pdMS_TO_TICKS(5000));
            /* Пробуем создать новую сессию */
            yandex_session_stop();
            vTaskDelay(pdMS_TO_TICKS(2000));
            if (!yandex_session_create()) {
                ESP_LOGE(TAG, "Не удалось создать новую сессию Яндекс.Музыки");
                vTaskDelay(pdMS_TO_TICKS(10000));
                continue;
            }
            continue;
        }

        /* Переключаем источник на Яндекс.Музыку */
        audio_source_result_t src_ret = audio_source_manager_start(&g_source_manager,
                                                                    AUDIO_SOURCE_YANDEX);
        if (src_ret == AUDIO_SOURCE_BUSY) {
            audio_source_t active = audio_source_manager_active(&g_source_manager);
            audio_source_manager_stop(&g_source_manager, active);
            src_ret = audio_source_manager_start(&g_source_manager, AUDIO_SOURCE_YANDEX);
        }
        if (src_ret != AUDIO_SOURCE_OK) {
            ESP_LOGE(TAG, "Не удалось переключить источник на Яндекс.Музыку");
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        /* Устанавливаем трек и начинаем воспроизведение */
        esp_err_t ret = audio_pipeline_set_track(g_pipeline, track.url);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Не удалось установить трек: %s", esp_err_to_name(ret));
            audio_source_manager_stop(&g_source_manager, AUDIO_SOURCE_YANDEX);
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        ret = audio_pipeline_play(g_pipeline);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Не удалось начать воспроизведение: %s", esp_err_to_name(ret));
            audio_source_manager_stop(&g_source_manager, AUDIO_SOURCE_YANDEX);
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        ESP_LOGI(TAG, "Яндекс.Музыка играет: %s - %s", track.artist, track.title);

        /* Ждём пока трек играет (пока состояние PLAYING) */
        while (1) {
            audio_state_t state;
            audio_pipeline_get_state(g_pipeline, &state);
            if (state != AUDIO_STATE_PLAYING) {
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(2000));
        }

        /* Трек закончился или остановлен — отправляем feedback и получаем следующий */
        yandex_session_feedback(track.track_id, true);
    }
}

/* ============================================================================
 * Тестовый тон 440 Гц (для проверки железа без сети)
 * ============================================================================ */

/* Флаг активности тестового тона (управляется через веб-API) */
static bool g_test_tone_active = false;

/* Задача генерации тестового тона 440 Гц. */
static void test_tone_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Запуск задачи тестового тона 440 Гц");

    /* Инициализировать I2S канал TX */
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    i2s_chan_handle_t tx_chan;
    esp_err_t ret = i2s_new_channel(&chan_cfg, &tx_chan, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось создать I2S канал: %s", esp_err_to_name(ret));
        vTaskDelete(NULL);
        return;
    }

    /* Настроить стандартный I2S режим */
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = AUDIO_I2S_MCLK_GPIO,
            .bclk = AUDIO_I2S_BCLK_GPIO,
            .ws   = AUDIO_I2S_WS_GPIO,
            .dout = AUDIO_I2S_DOUT_GPIO,
            .din  = GPIO_NUM_NC,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };

    ret = i2s_channel_init_std_mode(tx_chan, &std_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать I2S стандартный режим: %s", esp_err_to_name(ret));
        vTaskDelete(NULL);
        return;
    }

    ret = i2s_channel_enable(tx_chan);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось включить I2S канал: %s", esp_err_to_name(ret));
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "I2S инициализирован: WS=%d, BCLK=%d, DOUT=%d, 44100 Гц, 16 бит, стерео",
             AUDIO_I2S_WS_GPIO, AUDIO_I2S_BCLK_GPIO, AUDIO_I2S_DOUT_GPIO);

    /* Буфер для записи сэмплов (64 фрейма × 4 байта = 256 байт) */
    int16_t samples[AUDIO_FRAMES_PER_WRITE * 2];  /* L + R */
    size_t bytes_written;
    double phase = 0.0;
    double phase_step = 2.0 * 3.14159265358979 * AUDIO_TEST_TONE_FREQ / AUDIO_I2S_SAMPLE_RATE;

    ESP_LOGI(TAG, "Тестовый тон 440 Гц запущен (частота=%0.1f Гц, амплитуда=%0.1f)",
             AUDIO_TEST_TONE_FREQ, AUDIO_TEST_TONE_AMPL);

    while (1) {
        /* Ждать пока тон активен */
        if (!g_test_tone_active) {
            /* Тишина — заполнить нулями */
            memset(samples, 0, sizeof(samples));
            i2s_channel_write(tx_chan, samples, sizeof(samples), &bytes_written, portMAX_DELAY);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        /* Генерировать синус 440 Гц */
        for (int i = 0; i < AUDIO_FRAMES_PER_WRITE; i++) {
            int16_t sample = (int16_t)(32767.0 * AUDIO_TEST_TONE_AMPL * sin(phase));
            samples[i * 2]     = sample;  /* Левая часть */
            samples[i * 2 + 1] = sample;  /* Правая часть */
            phase += phase_step;
            if (phase > 2.0 * 3.14159265358979) phase -= 2.0 * 3.14159265358979;
        }

        i2s_channel_write(tx_chan, samples, sizeof(samples), &bytes_written, portMAX_DELAY);
    }

    /* Код ниже недостижим */
    i2s_channel_disable(tx_chan);
    i2s_del_channel(tx_chan);
    vTaskDelete(NULL);
}

/* Запустить тестовый тон 440 Гц */
esp_err_t audio_player_start_test_tone(void)
{
    if (g_test_tone_active) {
        ESP_LOGW(TAG, "Тестовый тон уже запущен");
        return ESP_OK;
    }

    g_test_tone_active = true;

    TaskHandle_t task = NULL;
    if (xTaskCreate(test_tone_task, "test_tone", 4096, NULL, 5, &task) != pdPASS) {
        g_test_tone_active = false;
        ESP_LOGE(TAG, "Не удалось запустить задачу тестового тона: нет памяти");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Тестовый тон 440 Гц запущен");
    return ESP_OK;
}

/* Остановить тестовый тон 440 Гц */
esp_err_t audio_player_stop_test_tone(void)
{
    if (!g_test_tone_active) {
        ESP_LOGW(TAG, "Тестовый тон не запущен");
        return ESP_OK;
    }

    g_test_tone_active = false;
    ESP_LOGI(TAG, "Тестовый тон 440 Гц остановлен");
    return ESP_OK;
}

/* Проверить, запущен ли тестовый тон */
bool audio_player_is_test_tone_active(void)
{
    return g_test_tone_active;
}

/* ============================================================================
 * audio_player_start() — точка входа для проверки железа (P1)
 *
 * Инициализирует I2S и запускает воспроизведение тестового тона 440 Гц.
 * Не требует сети — полностью автономная проверка аудиоконтура.
 * ============================================================================ */
void audio_player_start(void)
{
    ESP_LOGI(TAG, "audio_player_start(): инициализация I2S и тестовый тон 440 Гц");

    /* Инициализировать I2S канал TX */
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    i2s_chan_handle_t tx_chan;
    esp_err_t ret = i2s_new_channel(&chan_cfg, &tx_chan, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось создать I2S канал: %s", esp_err_to_name(ret));
        return;
    }

    /* Настроить стандартный I2S режим */
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = AUDIO_I2S_MCLK_GPIO,
            .bclk = AUDIO_I2S_BCLK_GPIO,
            .ws   = AUDIO_I2S_WS_GPIO,
            .dout = AUDIO_I2S_DOUT_GPIO,
            .din  = GPIO_NUM_NC,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };

    ret = i2s_channel_init_std_mode(tx_chan, &std_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать I2S стандартный режим: %s", esp_err_to_name(ret));
        return;
    }

    ret = i2s_channel_enable(tx_chan);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось включить I2S канал: %s", esp_err_to_name(ret));
        return;
    }

    ESP_LOGI(TAG, "I2S инициализирован: WS=%d, BCLK=%d, DOUT=%d, 44100 Гц, 16 бит, стерео",
             AUDIO_I2S_WS_GPIO, AUDIO_I2S_BCLK_GPIO, AUDIO_I2S_DOUT_GPIO);

    /* Буфер для записи сэмплов */
    int16_t samples[AUDIO_FRAMES_PER_WRITE * 2];  /* L + R */
    size_t bytes_written;
    double phase = 0.0;
    double phase_step = 2.0 * 3.14159265358979 * AUDIO_TEST_TONE_FREQ / AUDIO_I2S_SAMPLE_RATE;

    ESP_LOGI(TAG, "Тестовый тон 440 Гц запущен (частота=%0.1f Гц, амплитуда=%0.1f)",
             AUDIO_TEST_TONE_FREQ, AUDIO_TEST_TONE_AMPL);

    while (1) {
        /* Генерировать синус 440 Гц */
        for (int i = 0; i < AUDIO_FRAMES_PER_WRITE; i++) {
            int16_t sample = (int16_t)(32767.0 * AUDIO_TEST_TONE_AMPL * sin(phase));
            samples[i * 2]     = sample;  /* Левая часть */
            samples[i * 2 + 1] = sample;  /* Правая часть */
            phase += phase_step;
            if (phase > 2.0 * 3.14159265358979) phase -= 2.0 * 3.14159265358979;
        }

        i2s_channel_write(tx_chan, samples, sizeof(samples), &bytes_written, portMAX_DELAY);
    }

    /* Код ниже недостижим (бесконечный цикл выше) */
    i2s_channel_disable(tx_chan);
    i2s_del_channel(tx_chan);
}

/* Callback на события пайплайна */
static void audio_event_handler(audio_event_t event, const void *data,
                                 size_t data_size, void *ctx)
{
    switch (event) {
        case AUDIO_EVENT_STATE_CHANGED: {
            audio_state_t state = *(const audio_state_t *)data;
            ESP_LOGI(TAG, "Событие: состояние изменено на %d", state);
            break;
        }
        case AUDIO_EVENT_TRACK_CHANGED: {
            audio_format_t fmt = *(const audio_format_t *)data;
            ESP_LOGI(TAG, "Событие: сменён трек, формат=%d", fmt);
            break;
        }
        case AUDIO_EVENT_BUFFER_UNDERRUN:
            ESP_LOGW(TAG, "Событие: опустошение буфера (underrun)");
            break;
        case AUDIO_EVENT_STREAM_ERROR:
            ESP_LOGE(TAG, "Событие: ошибка потока, пробуем следующую станцию...");
            /* При ошибке потока переключаемся на следующий URL */
            g_current_stream_index = (g_current_stream_index + 1) % TEST_STREAM_COUNT;
            ESP_LOGI(TAG, "Переключение на станцию %zu/%d: %s",
                     g_current_stream_index + 1, TEST_STREAM_COUNT,
                     TEST_STREAM_URLS[g_current_stream_index]);
            audio_pipeline_set_track(g_pipeline, TEST_STREAM_URLS[g_current_stream_index]);
            audio_pipeline_play(g_pipeline);
            break;
        case AUDIO_EVENT_STREAM_RECONNECTING:
            ESP_LOGI(TAG, "Событие: переподключение к потоку");
            break;
        case AUDIO_EVENT_METADATA:
            ESP_LOGI(TAG, "Событие: новые метаданные");
            break;
        default:
            break;
    }
}

/* Подключиться к Wi-Fi и дождаться IP-адреса.
 * Если нет сохранённых настроек или подключение не удалось — запускает
 * captive portal для первичной настройки. */
static esp_err_t wifi_connect_and_wait(void)
{
    esp_err_t ret;

    /* Пытаемся загрузить сохранённые настройки Wi-Fi из NVS */
    char ssid[32] = {0};
    char password[64] = {0};
    bool have_saved = app_wifi_load_saved_config(ssid, sizeof(ssid),
                                                  password, sizeof(password));

    if (have_saved && ssid[0] != '\0') {
        ESP_LOGI(TAG, "Найдены сохранённые настройки Wi-Fi: SSID=%s", ssid);
        ret = app_wifi_init(ssid, password[0] != '\0' ? password : NULL);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Не удалось инициализировать Wi-Fi: %s", esp_err_to_name(ret));
            return ret;
        }

        esp_ip4_addr_t ip;
        ret = app_wifi_wait_for_ip(30000, &ip);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "Wi-Fi подключён, IP: " IPSTR, IP2STR(&ip));
            return ESP_OK;
        }

        ESP_LOGW(TAG, "Не удалось подключиться к сохранённой сети, запускаем captive portal");
    } else {
        ESP_LOGI(TAG, "Нет сохранённых настроек Wi-Fi, запускаем captive portal");
    }

    /* Запускаем captive portal для первичной настройки */
    ret = captive_portal_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось запустить captive portal: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Captive portal работает в фоновом режиме, ждём пока пользователь
       не настроит Wi-Fi через веб-интерфейс. После сохранения настроек
       устройство перезагрузится samo. */
    ESP_LOGI(TAG, "Captive portal запущен, ожидание настройки Wi-Fi...");

    /* Ждём бесконечно — captive portal перезагрузит устройство после настройки */
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(5000));
    }

    return ESP_OK; /* Не достигается */
}

void app_main(void)
{
    ESP_LOGI(TAG, "Аудиокомбайн на ESP32-S3 — P2: Аудиопайплайн + Wi-Fi");
    ESP_LOGI(TAG, "GPIO: WS=4, BCLK=5, DOUT=6, MCLK=NC");

    /* 1. Подключиться к Wi-Fi и дождаться IP-адреса */
    esp_ip4_addr_t ip = {0};
    esp_err_t ret = wifi_connect_and_wait();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi подключение не удалось, продолжаем без сети");
        /* Продолжаем работу — пайплайн попробует подключиться позже через автопереподключение */
    } else {
        ESP_LOGI(TAG, "Wi-Fi готов, IP: " IPSTR, IP2STR(&ip));

        /* 2. Запустить веб-сервер ПЕРЕД DLNA и аудиопайплайном,
           чтобы он получил память первым */
        ESP_LOGI(TAG, "Свободная куча перед веб-сервером: %d байт", esp_get_free_heap_size());

        /* Инициализировать настройки (NVS) перед запуском веб-сервера */
        ret = settings_init();
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Не удалось инициализировать настройки: %s", esp_err_to_name(ret));
        }

        esp_err_t ws_ret = ws_server_start();
        if (ws_ret != ESP_OK) {
            ESP_LOGW(TAG, "Веб-сервер не запущен: %s", esp_err_to_name(ws_ret));
        } else {
            ESP_LOGI(TAG, "Веб-сервер запущен на порту %d", 80);
        }

        ESP_LOGI(TAG, "Свободная куча после веб-сервера: %d байт", esp_get_free_heap_size());

        /* DLNA MediaRenderer (некритичный компонент) */
        esp_err_t dlna_ret = dlna_renderer_init();
        start_optional("DLNA MediaRenderer init", dlna_ret);
        if (dlna_ret == ESP_OK) {
            dlna_ret = dlna_renderer_start();
            if (dlna_ret == ESP_OK) {
                ESP_LOGI(TAG, "DLNA MediaRenderer запущен");
            } else {
                start_optional("DLNA MediaRenderer start", dlna_ret);
            }
        }
    }

    /* 2. Настроить конфигурацию пайплайна */
    audio_pipeline_cfg_t cfg = AUDIO_PIPELINE_CFG_DEFAULT();
    cfg.url = TEST_STREAM_URLS[g_current_stream_index];  /* Первый тестовый поток */
    cfg.sample_rate = 44100;
    cfg.channels = 2;
    cfg.bits_per_sample = 16;
    cfg.buffer_size_ms = 500;
    cfg.volume = 80;
    cfg.auto_reconnect = true;

    /* 3. Создать аудиопайплайн */
    ret = audio_pipeline_create(&cfg, audio_event_handler, NULL, &g_pipeline);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось создать аудиопайплайн: %s", esp_err_to_name(ret));
        return;
    }

    /* Передать дескриптор пайплайна в DLNA рендерер для управления через SOAP */
    ret = dlna_renderer_set_pipeline(g_pipeline);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Не удалось установить пайплайн в DLNA: %s", esp_err_to_name(ret));
    }

    /* Передать дескриптор пайплайна в веб-сервер для управления через REST API и WebSocket */
    ret = ws_server_set_pipeline(g_pipeline);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Не удалось установить пайплайн в веб-сервер: %s", esp_err_to_name(ret));
    }

    /* Инициализировать менеджер аудиоисточников */
    audio_source_manager_init(&g_source_manager);
    /* Запуск первого потока считается активным источником INTERNET_RADIO */
    ret = audio_source_manager_start(&g_source_manager, AUDIO_SOURCE_INTERNET_RADIO);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Не удалось пометить источник как активный: %s", esp_err_to_name(ret));
    }

    /* Запустить задачу Яндекс.Музыки (требует авторизации через OAuth) */
    if (yandex_auth_is_authorized()) {
        TaskHandle_t yandex_task = NULL;
        if (xTaskCreate(yandex_music_task, "yandex_music", 4096, NULL, 4, &yandex_task) == pdPASS) {
            ESP_LOGI(TAG, "Задача Яндекс.Музыки запущена");
        } else {
            ESP_LOGW(TAG, "Не удалось запустить задачу Яндекс.Музыки: нет памяти");
        }
    } else {
        ESP_LOGI(TAG, "Яндекс.Музыка не авторизована, задача не запущена");
    }

    ESP_LOGI(TAG, "Аудиопайплайн создан, начинаем воспроизведение...");

    /* 4. Начать воспроизведение */
    ret = audio_pipeline_play(g_pipeline);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось начать воспроизведение: %s", esp_err_to_name(ret));
        audio_pipeline_destroy(g_pipeline);
        g_pipeline = NULL;
        return;
    }

    /* 5. Мониторинг состояния в фоновом режиме */
    while (1) {
        audio_state_t state;
        audio_pipeline_get_state(g_pipeline, &state);

        int volume;
        audio_pipeline_get_volume(g_pipeline, &volume);

        uint32_t position_ms;
        audio_pipeline_get_position(g_pipeline, &position_ms);

        bool wifi_connected = app_wifi_is_connected();
        ESP_LOGI(TAG, "Состояние=%d, громкость=%d%%, позиция=%d мс, Wi-Fi=%s",
                 state, volume, position_ms, wifi_connected ? "подключён" : "отключён");

        vTaskDelay(pdMS_TO_TICKS(5000));
    }

    /* Код ниже недостижим (бесконечный цикл выше), оставлен для формальности */
    audio_pipeline_destroy(g_pipeline);
    g_pipeline = NULL;
}
