/*
 * SPDX-FileCopyrightText: 2026 Kilo Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Точка входа приложения: аудиокомбайн на ESP32-S3
 * Этап P2: Аудиопайплайн (ESP-ADF / потоковое аудио)
 *
 * Архитектура:
 *   app_main → audio_pipeline → HTTP stream → Декодер → Буфер → I2S → DAC/Кодек
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "audio_pipeline.h"

static const char *TAG = "audio_player";

/* Тестовые URL аудиопотоков (публичные потоки для проверки) */
static const char *TEST_STREAM_URLS[] = {
    "https://dl.espressif.com/dl/audio/gs-16b-2c-44100hz.mp3",
    "https://dl.espressif.com/dl/audio/ff-16b-2c-44100hz.aac",
    "https://dl.espressif.com/dl/audio/gs-16b-2c-44100hz.wav",
};
#define TEST_STREAM_COUNT (sizeof(TEST_STREAM_URLS) / sizeof(TEST_STREAM_URLS[0]))

/* Дескриптор пайплайна */
static void *g_pipeline = NULL;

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
            ESP_LOGE(TAG, "Событие: ошибка потока");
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

void app_main(void)
{
    ESP_LOGI(TAG, "Аудиокомбайн на ESP32-S3 — P2: Аудиопайплайн");
    ESP_LOGI(TAG, "GPIO: WS=4, BCLK=5, DOUT=6, MCLK=NC");

    /* Настроить конфигурацию пайплайна */
    audio_pipeline_cfg_t cfg = AUDIO_PIPELINE_CFG_DEFAULT();
    cfg.url = TEST_STREAM_URLS[0];  /* Первый тестовый поток */
    cfg.sample_rate = 44100;
    cfg.channels = 2;
    cfg.bits_per_sample = 16;
    cfg.buffer_size_ms = 500;
    cfg.volume = 80;
    cfg.auto_reconnect = true;

    /* Создать аудиопайплайн */
    esp_err_t ret = audio_pipeline_create(&cfg, audio_event_handler, NULL, &g_pipeline);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось создать аудиопайплайн: %s", esp_err_to_name(ret));
        return;
    }

    ESP_LOGI(TAG, "Аудиопайплайн создан, начинаем воспроизведение...");

    /* Начать воспроизведение */
    ret = audio_pipeline_play(g_pipeline);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось начать воспроизведение: %s", esp_err_to_name(ret));
        audio_pipeline_destroy(g_pipeline);
        g_pipeline = NULL;
        return;
    }

    /* Мониторинг состояния в фоновом режиме */
    while (1) {
        audio_state_t state;
        audio_pipeline_get_state(g_pipeline, &state);

        int volume;
        audio_pipeline_get_volume(g_pipeline, &volume);

        uint32_t position_ms;
        audio_pipeline_get_position(g_pipeline, &position_ms);

        ESP_LOGI(TAG, "Состояние=%d, громкость=%d%%, позиция=%d мс",
                 state, volume, position_ms);

        vTaskDelay(pdMS_TO_TICKS(5000));
    }

    /* Код ниже недостижим (бесконечный цикл выше), оставлен для формальности */
    audio_pipeline_destroy(g_pipeline);
    g_pipeline = NULL;
}
