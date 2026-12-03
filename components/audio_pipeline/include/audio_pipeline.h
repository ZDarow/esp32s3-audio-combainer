#ifndef AUDIO_PIPELINE_H
#define AUDIO_PIPELINE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/* ============================================================================
 * Конфигурация аудиопотока
 * ============================================================================ */

/* Форматы аудио, поддерживаемые декодером */
typedef enum {
    AUDIO_FORMAT_UNKNOWN = 0,
    AUDIO_FORMAT_MP3,      /**< MPEG-1 Audio Layer III */
    AUDIO_FORMAT_AAC,      /**< Advanced Audio Coding */
    AUDIO_FORMAT_FLAC,     /**< Free Lossless Audio Codec */
    AUDIO_FORMAT_OGG,      /**< Ogg Vorbis */
    AUDIO_FORMAT_WAV,      /**< Waveform Audio File Format (PCM) */
} audio_format_t;

/* Состояния проигрывателя */
typedef enum {
    AUDIO_STATE_IDLE = 0,      /**< Проигрыватель не инициализирован */
    AUDIO_STATE_STOPPED,       /**< Остановлен, готов к воспроизведению */
    AUDIO_STATE_PLAYING,       /**< Идёт воспроизведение */
    AUDIO_STATE_PAUSED,        /**< На паузе */
    AUDIO_STATE_BUFFERING,     /**< Буферизация данных */
    AUDIO_STATE_ERROR,         /**< Ошибка, требуется сброс */
} audio_state_t;

/* События проигрывателя */
typedef enum {
    AUDIO_EVENT_STATE_CHANGED = 0,   /**< Состояние изменилось */
    AUDIO_EVENT_TRACK_CHANGED,       /**< Сменён трек */
    AUDIO_EVENT_BUFFER_UNDERRUN,     /**< Буфер опустел (underrun) */
    AUDIO_EVENT_STREAM_ERROR,        /**< Ошибка потока */
    AUDIO_EVENT_STREAM_RECONNECTING, /**< Переподключение к потоку */
    AUDIO_EVENT_METADATA,            /**< Новые метаданные трека */
} audio_event_t;

/* Конфигурация аудиопайплайна */
typedef struct {
    const char *url;             /**< URL аудиопотока (HTTP/HTTPS) */
    int         sample_rate;     /**< Частота дискретизации (Гц) */
    int         channels;        /**< Количество каналов (1=моно, 2=стерео) */
    int         bits_per_sample; /**< Битность сэмпла (16, 24, 32) */
    int         buffer_size_ms;  /**< Размер буфера в миллисекундах */
    int         volume;          /**< Громкость 0..100 */
    bool        auto_reconnect;  /**< Автоматическое переподключение */
} audio_pipeline_cfg_t;

/* Дефолтная конфигурация */
#define AUDIO_PIPELINE_CFG_DEFAULT() {                                  \
    .url             = NULL,                                            \
    .sample_rate     = 44100,                                           \
    .channels        = 2,                                               \
    .bits_per_sample = 16,                                              \
    .buffer_size_ms  = 500,                                             \
    .volume          = 80,                                              \
    .auto_reconnect  = true,                                            \
}

/* ============================================================================
 * Типы callback-функций
 * ============================================================================ */

/**
 * @brief Callback на события проигрывателя
 *
 * @param event   Тип события
 * @param data    Данные события (зависит от типа)
 * @param data_size Размер данных в байтах
 * @param ctx     Пользовательский контекст
 */
typedef void (*audio_event_cb_t)(audio_event_t event, const void *data,
                                 size_t data_size, void *ctx);

/* ============================================================================
 * Публичный API
 * ============================================================================ */

/**
 * @brief Создать аудиопайплайн
 *
 * Инициализирует HTTP stream, декодер, буфер и I2S выход.
 * После создания проигрыватель находится в состоянии IDLE.
 *
 * @param cfg     Конфигурация пайплайна
 * @param cb      Callback на события (может быть NULL)
 * @param ctx     Пользовательский контекст для callback
 * @param out     Указатель на дескриптор пайплайна
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t audio_pipeline_create(const audio_pipeline_cfg_t *cfg,
                                audio_event_cb_t cb, void *ctx,
                                void **out);

/**
 * @brief Уничтожить аудиопайплайн
 *
 * Останавливает воспроизведение, освобождает все ресурсы.
 *
 * @param pipeline Дескриптор пайплайна
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_destroy(void *pipeline);

/**
 * @brief Начать воспроизведение
 *
 * Переводит проигрыватель из STOPPED/PAUSED в PLAYING.
 * Если URL не установлен, возвращает ESP_ERR_INVALID_STATE.
 *
 * @param pipeline Дескриптор пайплайна
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_play(void *pipeline);

/**
 * @brief Поставить на паузу
 *
 * Переводит проигрыватель из PLAYING в PAUSED.
 *
 * @param pipeline Дескриптор пайплайна
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_pause(void *pipeline);

/**
 * @brief Остановить воспроизведение
 *
 * Переводит проигрыватель в STOPPED, очищает буфер.
 *
 * @param pipeline Дескриптор пайплайна
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_stop(void *pipeline);

/**
 * @brief Сменить трек (URL)
 *
 * Останавливает текущее воспроизведение и начинает новый поток.
 *
 * @param pipeline Дескриптор пайплайна
 * @param url      Новый URL аудиопотока
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_set_track(void *pipeline, const char *url);

/**
 * @brief Установить громкость
 *
 * @param pipeline Дескриптор пайплайна
 * @param volume   Громкость 0..100
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_set_volume(void *pipeline, int volume);

/**
 * @brief Получить текущую громкость
 *
 * @param pipeline Дескриптор пайплайна
 * @param volume   Указатель для возврата значения 0..100
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_get_volume(void *pipeline, int *volume);

/**
 * @brief Получить текущее состояние проигрывателя
 *
 * @param pipeline Дескриптор пайплайна
 * @param state    Указатель для возврата состояния
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_get_state(void *pipeline, audio_state_t *state);

/**
 * @brief Получить текущую позицию воспроизведения
 *
 * @param pipeline Дескриптор пайплайна
 * @param position_ms Указатель для возврата позиции в миллисекундах
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_get_position(void *pipeline, uint32_t *position_ms);

/**
 * @brief Получить информацию о текущем треке
 *
 * @param pipeline Дескриптор пайплайна
 * @param format   Указатель для возврата формата
 * @param sample_rate Указатель для возврата частоты дискретизации
 * @param channels Указатель для возврата количества каналов
 * @param bitrate  Указатель для возврата битрейта (кбит/с, 0 если неизвестно)
 *
 * @return ESP_OK на успех
 */
esp_err_t audio_pipeline_get_track_info(void *pipeline, audio_format_t *format,
                                         int *sample_rate, int *channels,
                                         int *bitrate);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_PIPELINE_H */
