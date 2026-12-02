#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include "esp_log.h"

#include "audio_player.h"

static const char *TAG = "audio_player";

static i2s_chan_handle_t tx_chan;

/**
 * @brief Генерирует синусоидальный тестовый тон в буфер int16_t (стерео).
 *
 * @param buf      Выходной буфер (LRLRLR...)
 * @param frames   Количество фреймов (кадров) для генерации
 * @param phase    Указатель на текущую фазу синуса (обновляется внутри)
 */
static void generate_test_tone(int16_t *buf, size_t frames, float *phase)
{
    const float two_pi = 2.0f * M_PI;
    const float step = two_pi * AUDIO_TEST_TONE_FREQ / AUDIO_I2S_SAMPLE_RATE;

    for (size_t i = 0; i < frames; i++) {
        int16_t sample = (int16_t)(AUDIO_TEST_TONE_AMPL * 32767.0f * sinf(*phase));
        buf[i * 2 + 0] = sample;  /* Left  канал */
        buf[i * 2 + 1] = sample;  /* Right канал */
        *phase += step;
        if (*phase >= two_pi) {
            *phase -= two_pi;
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Аудиокомбайн на ESP32-S3 — P1: I2S + PCM5102A");
    ESP_LOGI(TAG, "GPIO: WS=%d, BCLK=%d, DOUT=%d, MCLK=NC",
             AUDIO_I2S_WS_GPIO, AUDIO_I2S_BCLK_GPIO, AUDIO_I2S_DOUT_GPIO);

    /* 1. Создаём I2S канал (TX, мастер) */
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_chan, NULL));

    /* 2. Инициализируем стандартный режим I2S */
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_I2S_SAMPLE_RATE),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(AUDIO_I2S_BIT_WIDTH, AUDIO_I2S_SLOT_MODE),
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
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_chan, &std_cfg));

    /* 3. Включаем канал */
    ESP_ERROR_CHECK(i2s_channel_enable(tx_chan));
    ESP_LOGI(TAG, "I2S канал включён, частота %d Гц, стерео 16 бит", AUDIO_I2S_SAMPLE_RATE);

    /* 4. Выделяем буфер под сэмплы */
    int16_t *samples = malloc(AUDIO_FRAMES_PER_WRITE * AUDIO_BYTES_PER_FRAME);
    if (samples == NULL) {
        ESP_LOGE(TAG, "Не удалось выделить память для буфера сэмплов");
        return;
    }

    float phase = 0.0f;
    size_t bytes_written;

    ESP_LOGI(TAG, "Начало воспроизведения тестового тона %.0f Гц...", AUDIO_TEST_TONE_FREQ);

    /* Бесконечный цикл генерации и отправки тона */
    while (1) {
        generate_test_tone(samples, AUDIO_FRAMES_PER_WRITE, &phase);

        esp_err_t ret = i2s_channel_write(tx_chan, samples,
                                          AUDIO_FRAMES_PER_WRITE * AUDIO_BYTES_PER_FRAME,
                                          &bytes_written, portMAX_DELAY);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Ошибка записи в I2S: %s", esp_err_to_name(ret));
        }
    }

    /* Код ниже недостижим (бесконечный цикл выше), оставлен для формальности */
    free(samples);
    i2s_channel_disable(tx_chan);
    i2s_del_channel(tx_chan);
}
