#ifndef AUDIO_PLAYER_H
#define AUDIO_PLAYER_H

#ifdef __cplusplus
extern "C" {
#endif

/* I2S контакты (ESP32-S3 DevKitC → PCM5102A) */
#define AUDIO_I2S_WS_GPIO   GPIO_NUM_4   /* LCK / Word Select */
#define AUDIO_I2S_BCLK_GPIO GPIO_NUM_5   /* BCK / Bit Clock   */
#define AUDIO_I2S_DOUT_GPIO GPIO_NUM_6   /* DIN   / Data Out  */
#define AUDIO_I2S_MCLK_GPIO GPIO_NUM_NC  /* SCK не подключён — внутренний генератор PCM5102A */

/* Параметры аудиопотока */
#define AUDIO_I2S_SAMPLE_RATE   44100
#define AUDIO_I2S_BIT_WIDTH     I2S_DATA_BIT_WIDTH_16BIT
#define AUDIO_I2S_SLOT_MODE     I2S_SLOT_MODE_STEREO

/* Параметры тестового тона */
#define AUDIO_TEST_TONE_FREQ    440.0f   /* La (A4) */
#define AUDIO_TEST_TONE_AMPL    0.5f     /* 50% амплитуды, защита от клиппинга */

/* Размеры буфера */
#define AUDIO_FRAMES_PER_WRITE  64
#define AUDIO_BYTES_PER_FRAME   4      /* 2 байта L + 2 байта R */

/**
 * @brief Инициализирует I2S драйвер и запускает воспроизведение тестового тона.
 *
 * Функция не возвращает управление (бесконечный цикл генерации тона).
 */
void audio_player_start(void);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_PLAYER_H */
