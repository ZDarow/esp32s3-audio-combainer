/*
 * SPDX-FileCopyrightText: 2026 Kilo Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Аудиопайплайн: HTTP stream → Декодер → Буфер → I2S выход
 *
 * Архитектура:
 *   [HTTP Stream] → [Декодер] → [Ring Buffer] → [I2S Stream] → [DAC/Кодек]
 *
 * Поддерживаемые форматы: WAV (PCM), MP3, AAC, FLAC, Ogg
 * Буферизация: кольцевой буфер с настраиваемым размером
 * Управление: play/pause/stop, громкость, смена трека
 * Надёжность: автоматическое переподключение при обрыве потока
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <inttypes.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <freertos/event_groups.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_heap_caps.h>
#include <driver/i2s_std.h>
#include "audio_pipeline.h"
#include "radio_prebuffer.h"
#include "minimp3.h"

static const char *TAG = "audio_pipeline";

/* ============================================================================
 * Константы и макросы
 * ============================================================================ */

/* Размер чанка для чтения из HTTP потока */
#define HTTP_READ_CHUNK_SIZE    2048

/* Максимальный размер ICY метаданного блока (байт) */
#define ICY_METADATA_MAX_SIZE   4096

/* Размер кольцевого буфера в байтах (по умолчанию ~500 мс аудио 44.1кГц стерео 16 бит) */
#define DEFAULT_BUFFER_SIZE     88200  /* 44100 * 2 * 2 * 0.5 seconds */

/* Максимальное количество попыток переподключения */
#define MAX_RECONNECT_ATTEMPTS  10

/* Базовая задержка между попытками переподключения (мс) */
#define RECONNECT_BASE_DELAY_MS  2000

/* Максимальная задержка между попытками (мс) */
#define RECONNECT_MAX_DELAY_MS   30000

/* Размер очереди событий */
#define EVENT_QUEUE_SIZE        10

/* Стек задачи декодера — во внутренней RAM (избегаем PSRAM-стек из-за flash-op deadlock) */
#define DECODER_TASK_STACK      (16 * 1024)
#define DECODER_TASK_PRIO       5

/* Стек задачи HTTP stream — может быть в PSRAM (низкий приоритет, кратковременная работа) */
#define HTTP_TASK_STACK         (8 * 1024)
#define HTTP_TASK_PRIO          5

/* ============================================================================
 * Внутренние структуры данных
 * ============================================================================ */

/* Кольцевой буфер для аудиоданных */
typedef struct {
    uint8_t  *data;          /**< Указатель на данные буфера */
    size_t    size;          /**< Размер буфера в байтах */
    size_t    write_pos;     /**< Позиция записи */
    size_t    read_pos;      /**< Позиция чтения */
    SemaphoreHandle_t mutex; /**< Мьютекс для доступа к буферу */
    SemaphoreHandle_t data_sem; /**< Семафор: данные доступны для чтения */
    SemaphoreHandle_t space_sem; /**< Семафор: место доступно для записи */
} ring_buffer_t;

/* Состояние HTTP stream */
typedef struct {
    esp_http_client_handle_t client;   /**< Дескриптор HTTP клиента */
    bool     connected;                /**< Флаг подключения */
    int      status_code;              /**< HTTP статус код */
    int      content_length;           /**< Длина контента (-1 если неизвестно) */
    int      bitrate;                  /**< Битрейт (кбит/с) */

    /* ICY метаданные (интернет-радио) */
    int      icy_metaint;              /**< Интервал метаданных в байтах (0 если нет) */
    int      icy_bytes_until_meta;     /**< Байтов до следующего блока метаданных */
    bool     icy_metadata_enabled;     /**< Запрошены ли ICY метаданные */
    char     icy_title[128];           /**< Текущий заголовок трека */
    char     icy_artist[128];          /**< Текущий исполнитель */
} http_stream_t;

/* Состояние декодера */
typedef struct {
    audio_format_t format;             /**< Формат аудио */
    int            sample_rate;        /**< Частота дискретизации */
    int            channels;           /**< Количество каналов */
    int            bits_per_sample;    /**< Битность сэмпла */
    int            bitrate;            /**< Битрейт (кбит/с) */
    bool           initialized;        /**< Флаг инициализации */

    /* MP3 декодер (minimp3) */
    mp3dec_t       mp3dec;             /**< Декодер minimp3 */
    uint8_t       *mp3_buf;            /**< Буфер для накопления MP3 данных */
    size_t         mp3_buf_len;        /**< Текущая длина данных в буфере */
    size_t         mp3_buf_size;       /**< Размер буфера */
} decoder_state_t;

/* Основная структура пайплайна */
typedef struct {
    audio_pipeline_cfg_t cfg;          /**< Конфигурация */
    audio_state_t        state;        /**< Текущее состояние */
    audio_event_cb_t     event_cb;     /**< Callback на события */
    void                *event_ctx;    /**< Контекст callback */

    /* Компоненты пайплайна */
    ring_buffer_t        *rb;          /**< Кольцевой буфер */
    http_stream_t        *http;        /**< HTTP stream */
    decoder_state_t      *decoder;     /**< Состояние декодера */

    /* I2S */
    i2s_chan_handle_t    i2s_chan;     /**< Дескриптор I2S канала */

    /* Задачи */
    TaskHandle_t         http_task;    /**< Задача HTTP stream */
    TaskHandle_t         decoder_task; /**< Задача декодера */

    /* Синхронизация */
    SemaphoreHandle_t    state_mutex;  /**< Мьютекс для состояния */
    EventGroupHandle_t   event_group;  /**< Группа событий */
    QueueHandle_t        event_queue;  /**< Очередь событий */

    /* Управление воспроизведением */
    bool                 play_requested; /**< Флаг запроса воспроизведения */
    bool                 stop_requested; /**< Флаг запроса остановки */
    bool                 pause_requested;/**< Флаг запроса паузы */
    int                  reconnect_count;/**< Счётчик попыток переподключения */

    /* Предбуфер */
    radio_prebuffer_config_t prebuffer; /**< Конфигурация адаптивного предбуфера */

    /* Статистика */
    uint32_t             bytes_played; /**< Количество воспроизведённых байт */
    uint32_t             position_ms;  /**< Позиция в миллисекундах */
} audio_pipeline_t;

/* ============================================================================
 * Кольцевой буфер
 * ============================================================================ */

/* Создать кольцевой буфер */
static ring_buffer_t *ring_buffer_create(size_t size)
{
    ring_buffer_t *rb = calloc(1, sizeof(ring_buffer_t));
    if (rb == NULL) {
        return NULL;
    }

    rb->data = calloc(1, size);
    if (rb->data == NULL) {
        free(rb);
        return NULL;
    }

    rb->size = size;
    rb->write_pos = 0;
    rb->read_pos = 0;
    rb->mutex = xSemaphoreCreateMutex();
    rb->data_sem = xSemaphoreCreateCounting(0xFFFF, 0);
    rb->space_sem = xSemaphoreCreateCounting(0xFFFF, size / 4);

    if (rb->mutex == NULL || rb->data_sem == NULL || rb->space_sem == NULL) {
        if (rb->mutex) vSemaphoreDelete(rb->mutex);
        if (rb->data_sem) vSemaphoreDelete(rb->data_sem);
        if (rb->space_sem) vSemaphoreDelete(rb->space_sem);
        free(rb->data);
        free(rb);
        return NULL;
    }

    return rb;
}

/* Уничтожить кольцевой буфер */
static void ring_buffer_destroy(ring_buffer_t *rb)
{
    if (rb == NULL) return;
    if (rb->mutex) vSemaphoreDelete(rb->mutex);
    if (rb->data_sem) vSemaphoreDelete(rb->data_sem);
    if (rb->space_sem) vSemaphoreDelete(rb->space_sem);
    if (rb->data) free(rb->data);
    free(rb);
}

/* Записать данные в буфер */
static size_t ring_buffer_write(ring_buffer_t *rb, const uint8_t *data, size_t len)
{
    if (rb == NULL || data == NULL) return 0;

    xSemaphoreTake(rb->mutex, portMAX_DELAY);

    size_t written = 0;
    while (written < len) {
        /* Ждать место в буфере */
        if (xSemaphoreTake(rb->space_sem, pdMS_TO_TICKS(100)) != pdTRUE) {
            break;
        }

        size_t to_write = len - written;
        size_t space = rb->size - rb->write_pos;
        if (to_write > space) to_write = space;

        memcpy(rb->data + rb->write_pos, data + written, to_write);
        rb->write_pos = (rb->write_pos + to_write) % rb->size;
        written += to_write;

        xSemaphoreGive(rb->data_sem);
    }

    xSemaphoreGive(rb->mutex);
    return written;
}

/* Прочитать данные из буфера */
static size_t ring_buffer_read(ring_buffer_t *rb, uint8_t *data, size_t len, uint32_t timeout_ms)
{
    if (rb == NULL || data == NULL) return 0;

    /* Ждать данные */
    if (xSemaphoreTake(rb->data_sem, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        return 0;
    }

    xSemaphoreTake(rb->mutex, portMAX_DELAY);

    size_t read = 0;
    while (read < len) {
        size_t available = (rb->write_pos >= rb->read_pos)
            ? (rb->write_pos - rb->read_pos)
            : (rb->size - rb->read_pos + rb->write_pos);

        if (available == 0) break;

        size_t to_read = len - read;
        size_t contiguous = rb->size - rb->read_pos;
        if (to_read > contiguous) to_read = contiguous;
        if (to_read > available) to_read = available;

        memcpy(data + read, rb->data + rb->read_pos, to_read);
        rb->read_pos = (rb->read_pos + to_read) % rb->size;
        read += to_read;

        xSemaphoreGive(rb->space_sem);
    }

    xSemaphoreGive(rb->mutex);
    return read;
}

/* Получить количество доступных данных в буфере */
static size_t ring_buffer_available(ring_buffer_t *rb)
{
    if (rb == NULL) return 0;
    xSemaphoreTake(rb->mutex, portMAX_DELAY);
    size_t avail = (rb->write_pos >= rb->read_pos)
        ? (rb->write_pos - rb->read_pos)
        : (rb->size - rb->read_pos + rb->write_pos);
    xSemaphoreGive(rb->mutex);
    return avail;
}

/* Очистить буфер */
static void ring_buffer_clear(ring_buffer_t *rb)
{
    if (rb == NULL) return;
    xSemaphoreTake(rb->mutex, portMAX_DELAY);
    rb->write_pos = 0;
    rb->read_pos = 0;
    /* Сбросить семафоры */
    while (xSemaphoreTake(rb->data_sem, 0) == pdTRUE) {}
    xSemaphoreGive(rb->mutex);
}

/* Размер MP3 заголовка */
#define HDR_SIZE 4
/* Максимальное количество каналов в MP3 */
#define MINIMP3_MAX_CHANNELS 2

/* ============================================================================
 * ICY метаданные (интернет-радио)
 * ============================================================================ */

/* Извлечь пару ключ=значение из ICY блока метаданных */
static void icy_extract_field(const char *meta_block, size_t meta_len,
                               const char *field_name, char *out, size_t out_size)
{
    if (meta_block == NULL || field_name == NULL || out == NULL || out_size == 0) return;

    char search[64];
    snprintf(search, sizeof(search), "%s=", field_name);

    const char *start = strstr(meta_block, search);
    if (start == NULL) return;

    start += strlen(search);
    size_t i = 0;
    while (*start && *start != ';' && *start != '\'' && i < out_size - 1) {
        out[i++] = *start++;
    }
    out[i] = '\0';
}

/* Обработать блок ICY метаданных и извлечь 제목/исполнителя */
static void icy_process_metadata(http_stream_t *http, const uint8_t *meta_data, size_t meta_len)
{
    if (http == NULL || meta_data == NULL || meta_len == 0) return;

    /* ICY метаданные в формате: StreamTitle='...';StreamUrl='...'; */
    char meta_text[ICY_METADATA_MAX_SIZE + 1];
    size_t copy_len = meta_len < ICY_METADATA_MAX_SIZE ? meta_len : ICY_METADATA_MAX_SIZE;
    memcpy(meta_text, meta_data, copy_len);
    meta_text[copy_len] = '\0';

    char title[128] = {0};
    char artist[128] = {0};

    icy_extract_field(meta_text, copy_len, "StreamTitle", title, sizeof(title));
    icy_extract_field(meta_text, copy_len, "StreamUrl", artist, sizeof(artist));

    /* Если StreamTitle содержит "Artist - Title", разделяем */
    if (title[0] != '\0') {
        char *dash = strstr(title, " - ");
        if (dash != NULL) {
            size_t artist_len = dash - title;
            if (artist_len > 0 && artist_len < sizeof(artist)) {
                memcpy(artist, title, artist_len);
                artist[artist_len] = '\0';
                /* Пропускать " - " */
                const char *title_start = dash + 3;
                size_t title_len = strlen(title_start);
                if (title_len > 0 && title_len < sizeof(title)) {
                    memmove(title, title_start, title_len + 1);
                }
            }
        }

        /* Обновить только если изменилось */
        if (strcmp(http->icy_title, title) != 0 ||
            strcmp(http->icy_artist, artist) != 0) {
            strncpy(http->icy_title, title, sizeof(http->icy_title) - 1);
            strncpy(http->icy_artist, artist, sizeof(http->icy_artist) - 1);
            ESP_LOGI(TAG, "ICY метаданные: %s - %s", http->icy_artist, http->icy_title);
        }
    }
}

/* Пропустить блок ICY метаданных во входном потоке */
static esp_err_t icy_skip_metadata(http_stream_t *http)
{
    if (http == NULL || !http->icy_metadata_enabled || http->icy_metaint <= 0) {
        return ESP_OK;
    }

    /* Прочитать длину блока метаданных (1 байт = размер блока * 16 байт) */
    uint8_t meta_length_byte = 0;
    int ret = esp_http_client_read(http->client, (char *)&meta_length_byte, 1);
    if (ret <= 0) {
        return ESP_FAIL;
    }

    size_t meta_block_size = meta_length_byte * 16;
    if (meta_block_size == 0) {
        return ESP_OK;
    }

    /* Выделить временный буфер в PSRAM для метаданных */
    uint8_t *meta_buf = heap_caps_malloc(meta_block_size, MALLOC_CAP_SPIRAM);
    if (meta_buf == NULL) {
        /* Если нет PSRAM, попробовать внутреннюю RAM */
        meta_buf = calloc(1, meta_block_size);
        if (meta_buf == NULL) return ESP_ERR_NO_MEM;
    }

    /* Пропустить данные метаданных */
    size_t remaining = meta_block_size;
    while (remaining > 0) {
        size_t to_read = remaining > HTTP_READ_CHUNK_SIZE ? HTTP_READ_CHUNK_SIZE : remaining;
        ret = esp_http_client_read(http->client, (char *)meta_buf, to_read);
        if (ret <= 0) break;
        remaining -= ret;
    }

    /* Обработать метаданные если прочитали полностью */
    if (remaining == 0) {
        icy_process_metadata(http, meta_buf, meta_block_size);
    }

    if (meta_buf != NULL) {
        if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > 0 ||
            heap_caps_get_free_size(MALLOC_CAP_INTERNAL) > 0) {
            /* Определяем каким способом выделили — просто freien */
            free(meta_buf);
        }
    }

    return ESP_OK;
}

/* Прочитать данные из HTTP с учетом ICY метаданных */
static int http_stream_read_icy(http_stream_t *http, uint8_t *buf, size_t len)
{
    if (http == NULL || buf == NULL || !http->connected) return -1;

    int total_read = 0;

    while (total_read < (int)len) {
        /* Если подошло время метаданных */
        if (http->icy_metadata_enabled && http->icy_metaint > 0 &&
            http->icy_bytes_until_meta <= 0) {
            /* Пропустить блок метаданных */
            esp_err_t ret = icy_skip_metadata(http);
            if (ret != ESP_OK) {
                break;
            }
            http->icy_bytes_until_meta = http->icy_metaint;
        }

        /* Вычислить сколько читать до следующего метаблока */
        size_t to_read = len - total_read;
        if (http->icy_metadata_enabled && http->icy_metaint > 0 &&
            http->icy_bytes_until_meta > 0) {
            size_t bytes_to_meta = http->icy_bytes_until_meta;
            if (to_read > bytes_to_meta) to_read = bytes_to_meta;
        }

        if (to_read == 0) continue;

        int ret = esp_http_client_read(http->client, (char *)(buf + total_read), to_read);
        if (ret <= 0) {
            if (total_read == 0) return ret;
            break;
        }

        total_read += ret;
        http->icy_bytes_until_meta -= ret;
    }

    return total_read > 0 ? total_read : -1;
}

/* ============================================================================
 * Декодер аудио
 * ============================================================================ */

/* Определить формат по расширению URL */
static audio_format_t detect_format(const char *url)
{
    if (url == NULL) return AUDIO_FORMAT_UNKNOWN;

    size_t len = strlen(url);
    if (len < 4) return AUDIO_FORMAT_UNKNOWN;

    const char *ext = url + len - 4;
    if (strcasecmp(ext, ".mp3") == 0) return AUDIO_FORMAT_MP3;
    if (strcasecmp(ext, ".aac") == 0) return AUDIO_FORMAT_AAC;
    if (strcasecmp(ext, ".flac") == 0) return AUDIO_FORMAT_FLAC;
    if (strcasecmp(ext, ".ogg") == 0) return AUDIO_FORMAT_OGG;
    if (strcasecmp(ext, ".wav") == 0) return AUDIO_FORMAT_WAV;

    /* Проверить по MIME-типу или содержимому (заглушка) */
    return AUDIO_FORMAT_UNKNOWN;
}

/* Инициализировать декодер */
static esp_err_t decoder_init(decoder_state_t *dec, audio_format_t format,
                               int sample_rate, int channels, int bits_per_sample)
{
    if (dec == NULL) return ESP_ERR_INVALID_ARG;

    dec->format = format;
    dec->sample_rate = sample_rate;
    dec->channels = channels;
    dec->bits_per_sample = bits_per_sample;
    dec->bitrate = 0;
    dec->initialized = true;

    /* Инициализировать minimp3 для MP3 формата */
    if (format == AUDIO_FORMAT_MP3) {
        mp3dec_init(&dec->mp3dec);
        dec->mp3_buf_size = 8192;
        dec->mp3_buf = calloc(1, dec->mp3_buf_size);
        if (dec->mp3_buf == NULL) {
            ESP_LOGE(TAG, "Не удалось выделить буфер для MP3 декодера");
            dec->mp3_buf_size = 0;
            dec->mp3_buf = NULL;
            return ESP_ERR_NO_MEM;
        }
        dec->mp3_buf_len = 0;
        ESP_LOGI(TAG, "MP3 декодер (minimp3) инициализирован: %d Гц, %d каналов",
                 sample_rate, channels);
    } else {
        dec->mp3_buf = NULL;
        dec->mp3_buf_len = 0;
        dec->mp3_buf_size = 0;
    }

    ESP_LOGI(TAG, "Декодер инициализирован: формат=%d, %d Гц, %d каналов, %d бит",
             format, sample_rate, channels, bits_per_sample);
    return ESP_OK;
}

/* Уничтожить декодер и освободить ресурсы */
static void decoder_destroy(decoder_state_t *dec)
{
    if (dec == NULL) return;
    if (dec->mp3_buf != NULL) {
        free(dec->mp3_buf);
        dec->mp3_buf = NULL;
    }
    dec->mp3_buf_len = 0;
    dec->mp3_buf_size = 0;
    dec->initialized = false;
}

/* Декодировать фрейм данных */
static size_t decoder_decode(decoder_state_t *dec, const uint8_t *in_data,
                              size_t in_size, int16_t *out_data, size_t out_capacity)
{
    if (dec == NULL || in_data == NULL || out_data == NULL) return 0;

    /* Для WAV/PCM данные уже в формате int16_t, просто копируем */
    if (dec->format == AUDIO_FORMAT_WAV || dec->format == AUDIO_FORMAT_UNKNOWN) {
        size_t samples = in_size / 2;  /* 2 байта на сэмпл */
        size_t out_samples = out_capacity / sizeof(int16_t);
        if (samples > out_samples) samples = out_samples;
        memcpy(out_data, in_data, samples * sizeof(int16_t));
        return samples * sizeof(int16_t);
    }

    /* Для MP3 используем minimp3 декодер */
    if (dec->format == AUDIO_FORMAT_MP3) {
        if (dec->mp3_buf == NULL || dec->mp3_buf_size == 0) {
            ESP_LOGE(TAG, "MP3 буфер не выделен");
            return 0;
        }

        /* Скопировать входящие данные в буфер накопления */
        size_t free_space = dec->mp3_buf_size - dec->mp3_buf_len;
        size_t copy_size = in_size < free_space ? in_size : free_space;
        if (copy_size > 0) {
            memcpy(dec->mp3_buf + dec->mp3_buf_len, in_data, copy_size);
            dec->mp3_buf_len += copy_size;
        }

        /* Если буфер заполнился полностью, сдвинуть данные в начало */
        if (dec->mp3_buf_len >= dec->mp3_buf_size) {
            memmove(dec->mp3_buf, dec->mp3_buf + dec->mp3_buf_len - dec->mp3_buf_size,
                    dec->mp3_buf_size);
        }

        mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME * MINIMP3_MAX_CHANNELS];
        mp3dec_frame_info_t info;
        size_t total_out = 0;
        size_t consumed = 0;
        int failed_attempts = 0;

        /* Пытаться декодировать фреймы пока есть данные */
        while (consumed < dec->mp3_buf_len &&
               dec->mp3_buf_len - consumed >= HDR_SIZE &&
               failed_attempts < 10) {
            /* Проверка MP3 синхрослова: первые байты должны быть 0xFF 0xFx */
            if ((dec->mp3_buf[consumed] & 0xFF) != 0xFF ||
                (dec->mp3_buf[consumed + 1] & 0xF0) != 0xF0) {
                /* Не валидный MP3 кадр — пропустить байт и искать синхронизацию */
                consumed++;
                failed_attempts++;
                continue;
            }

            int samples = mp3dec_decode_frame(&dec->mp3dec,
                                               dec->mp3_buf + consumed,
                                               dec->mp3_buf_len - consumed,
                                               pcm, &info);
            if (samples <= 0) {
                /* Не удалось декодировать фрейм, возможно неполный */
                if (consumed == 0) {
                    /* Пропустить один байт и попытаться найти синхронизацию */
                    consumed++;
                    failed_attempts++;
                    continue;
                } else {
                    break;
                }
            }
            failed_attempts = 0; /* Успешное декодирование — сбросить счётчик ошибок */

            /* Скопировать декодированные PCM сэмплы в выходной буфер */
            size_t pcm_bytes = (size_t)samples * info.channels * sizeof(int16_t);
            size_t remaining_out = out_capacity - total_out;
            if (pcm_bytes > remaining_out) pcm_bytes = remaining_out;
            if (pcm_bytes > 0) {
                memcpy(out_data + total_out, pcm, pcm_bytes);
            }
            total_out += pcm_bytes;

            consumed += info.frame_bytes;
            dec->sample_rate = info.hz;
            dec->channels = info.channels;
            dec->bitrate = info.bitrate_kbps;

            if (total_out >= out_capacity) break;
        }

        /* Если слишком много неудачных попыток — сбросить буфер */
        if (failed_attempts >= 10) {
            ESP_LOGW(TAG, "Слишком много неудачных попыток декодирования MP3, сброс буфера");
            dec->mp3_buf_len = 0;
            mp3dec_init(&dec->mp3dec);
            return 0;
        }

        /* Сдвинуть неиспользованные данные в начало буфера */
        if (consumed > 0) {
            memmove(dec->mp3_buf, dec->mp3_buf + consumed, dec->mp3_buf_len - consumed);
            dec->mp3_buf_len -= consumed;
        }

        return total_out;
    }

    /* Для сжатых форматов (AAC, FLAC, Ogg) требуется внешний декодер */
    ESP_LOGW(TAG, "Декодер для формата %d ещё не реализован, данные пропускаются", dec->format);
    return 0;
}

/* ============================================================================
 * HTTP Stream
 * ============================================================================ */

/* Обработчик событий HTTP клиента */
static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    http_stream_t *http = (http_stream_t *)evt->user_data;

    switch (evt->event_id) {
        case HTTP_EVENT_ERROR:
            ESP_LOGD(TAG, "HTTP_EVENT_ERROR");
            if (http) http->connected = false;
            break;
        case HTTP_EVENT_ON_CONNECTED:
            ESP_LOGI(TAG, "HTTP_EVENT_ON_CONNECTED");
            if (http) http->connected = true;
            break;
        case HTTP_EVENT_HEADER_SENT:
            ESP_LOGI(TAG, "HTTP_EVENT_HEADER_SENT");
            break;
        case HTTP_EVENT_ON_HEADER:
            ESP_LOGI(TAG, "HTTP_EVENT_ON_HEADER, key=%s, value=%s", evt->header_key, evt->header_value);
            if (http && evt->header_key && strcasecmp(evt->header_key, "Content-Length") == 0) {
                http->content_length = atoi(evt->header_value);
            }
            if (http && evt->header_key && strcasecmp(evt->header_key, "Content-Type") == 0) {
                ESP_LOGI(TAG, "Content-Type: %s", evt->header_value);
            }
            /* Захватить icy-metaint для парсинга метаданных интернет-радио */
            if (http && evt->header_key && strcasecmp(evt->header_key, "icy-metaint") == 0) {
                http->icy_metaint = atoi(evt->header_value);
                ESP_LOGI(TAG, "ICY metaint: %d байт", http->icy_metaint);
            }
            if (http && evt->header_key && strcasecmp(evt->header_key, "icy-br") == 0) {
                http->bitrate = atoi(evt->header_value);
                ESP_LOGI(TAG, "ICY битрейт: %d кбит/с", http->bitrate);
            }
            break;
        case HTTP_EVENT_ON_DATA:
            ESP_LOGD(TAG, "HTTP_EVENT_ON_DATA, len=%d", evt->data_len);
            break;
        case HTTP_EVENT_ON_FINISH:
            ESP_LOGD(TAG, "HTTP_EVENT_ON_FINISH");
            if (http) http->connected = false;
            break;
        case HTTP_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "HTTP_EVENT_DISCONNECTED");
            if (http) http->connected = false;
            break;
        case HTTP_EVENT_REDIRECT:
            ESP_LOGI(TAG, "HTTP_EVENT_REDIRECT");
            break;
        default:
            break;
    }
    return ESP_OK;
}

/* Уничтожить HTTP stream */
static void http_stream_destroy(http_stream_t *http);

/* Создать HTTP stream */
static esp_err_t http_stream_create(http_stream_t **out, const char *url)
{
    if (out == NULL || url == NULL) return ESP_ERR_INVALID_ARG;

    http_stream_t *http = calloc(1, sizeof(http_stream_t));
    if (http == NULL) return ESP_ERR_NO_MEM;

    esp_http_client_config_t config = {
        .url = url,
        .event_handler = http_event_handler,
        .user_data = http,
        .timeout_ms = 30000,
        .buffer_size = HTTP_READ_CHUNK_SIZE,
        .keep_alive_enable = true,
        .skip_cert_common_name_check = true,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    http->client = esp_http_client_init(&config);
    if (http->client == NULL) {
        free(http);
        return ESP_ERR_NO_MEM;
    }

    /* Установить HTTP заголовки для интернет-радио потоков */
    esp_http_client_set_header(http->client, "User-Agent", "VLC/3.0.16 LibVLC/3.0.16");
    esp_http_client_set_header(http->client, "Icy-Metadata", "1");
    esp_http_client_set_header(http->client, "Accept", "audio/mpeg, audio/aacp, audio/flac, audio/wav, */*");
    esp_http_client_set_header(http->client, "Connection", "keep-alive");

    esp_err_t ret = esp_http_client_open(http->client, 0);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Не удалось открыть HTTP соединение: %s", esp_err_to_name(ret));
        esp_http_client_cleanup(http->client);
        free(http);
        return ret;
    }

    /* Получить заголовки ответа (статус, Content-Type, icy-metaint и т.д.) */
    ret = esp_http_client_fetch_headers(http->client);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Не удалось получить заголовки: %s", esp_err_to_name(ret));
        esp_http_client_cleanup(http->client);
        free(http);
        return ret;
    }

    http->status_code = esp_http_client_get_status_code(http->client);
    http->content_length = esp_http_client_get_content_length(http->client);
    http->connected = true;

    /* Инициализировать ICY поля */
    http->icy_metaint = 0;
    http->icy_bytes_until_meta = 0;
    http->icy_metadata_enabled = true;
    http->icy_title[0] = '\0';
    http->icy_artist[0] = '\0';

    /* Логгировать статус — некоторые интернет-радио потоки могут возвращать
     * нестандартные коды или 0 до получения первого чанка данных */
    ESP_LOGI(TAG, "HTTP stream открыт: URL=%s, статус=%d, длина=%d, metaint=%d",
             url, http->status_code, http->content_length, http->icy_metaint);

    /* Не проверять статус жестко — начнем читать данные, если сервер ответит,
     * read вернет данные, иначе переподключимся */
    *out = http;
    return ESP_OK;
}

/* Уничтожить HTTP stream */
static void http_stream_destroy(http_stream_t *http)
{
    if (http == NULL) return;
    if (http->client) {
        esp_http_client_close(http->client);
        esp_http_client_cleanup(http->client);
    }
    free(http);
}

/* Прочитать данные из HTTP stream (с поддержкой ICY метаданных) */
static int http_stream_read(http_stream_t *http, uint8_t *buf, size_t len)
{
    if (http == NULL || buf == NULL || !http->connected) return -1;

    /* Если включены ICY метаданные, использовать ICY-aware чтение */
    if (http->icy_metadata_enabled && http->icy_metaint > 0) {
        return http_stream_read_icy(http, buf, len);
    }

    /* Обычное чтение без метаданных */
    int ret = esp_http_client_read(http->client, (char *)buf, len);
    if (ret < 0) {
        http->connected = false;
        ESP_LOGE(TAG, "Ошибка чтения HTTP stream: %d", ret);
    }
    return ret;
}

/* ============================================================================
 * Управление состоянием
 * ============================================================================ */

static esp_err_t pipeline_set_state(audio_pipeline_t *pl, audio_state_t new_state)
{
    if (pl == NULL) return ESP_ERR_INVALID_ARG;

    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
    audio_state_t old_state = pl->state;
    pl->state = new_state;
    xSemaphoreGive(pl->state_mutex);

    if (old_state != new_state && pl->event_cb) {
        audio_state_t state_data = new_state;
        pl->event_cb(AUDIO_EVENT_STATE_CHANGED, &state_data, sizeof(state_data), pl->event_ctx);
    }

    ESP_LOGI(TAG, "Состояние: %d → %d", old_state, new_state);
    return ESP_OK;
}

/* Отправить событие */
static void pipeline_send_event(audio_pipeline_t *pl, audio_event_t event,
                                 const void *data, size_t data_size)
{
    if (pl == NULL || pl->event_cb == NULL) return;
    pl->event_cb(event, data, data_size, pl->event_ctx);
}

/* ============================================================================
 * Задача HTTP stream (производитель данных)
 * ============================================================================ */

static void http_stream_task(void *pvParameters)
{
    audio_pipeline_t *pl = (audio_pipeline_t *)pvParameters;
    /* Буфер чтения в PSRAM (ESP32-S3 имеет 8 МБ PSRAM) */
    uint8_t *read_buf = heap_caps_malloc(HTTP_READ_CHUNK_SIZE, MALLOC_CAP_SPIRAM);
    if (read_buf == NULL) {
        /* Fallback на внутреннюю RAM если PSRAM недоступна */
        read_buf = malloc(HTTP_READ_CHUNK_SIZE);
        if (read_buf == NULL) {
            ESP_LOGE(TAG, "Не удалось выделить буфер для HTTP чтения");
            vTaskDelete(NULL);
            return;
        }
        ESP_LOGW(TAG, "HTTP буфер выделен во внутренней RAM (PSRAM недоступна)");
    }

    ESP_LOGI(TAG, "HTTP stream задача запущена");

    while (1) {
        /* Ждать запроса на воспроизведение */
        xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
        bool play_req = pl->play_requested;
        bool stop_req = pl->stop_requested;
        const char *url = pl->cfg.url;
        xSemaphoreGive(pl->state_mutex);

        if (stop_req) {
            xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
            pl->stop_requested = false;
            pl->play_requested = false;
            pl->reconnect_count = 0;
            xSemaphoreGive(pl->state_mutex);
            pipeline_set_state(pl, AUDIO_STATE_STOPPED);
            ring_buffer_clear(pl->rb);
            continue;
        }

        if (!play_req || url == NULL) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        /* Подключиться к HTTP потоку */
        pipeline_set_state(pl, AUDIO_STATE_BUFFERING);

        esp_err_t ret = http_stream_create(&pl->http, url);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Не удалось подключиться к HTTP потоку: %s", esp_err_to_name(ret));
            pipeline_set_state(pl, AUDIO_STATE_ERROR);

            if (pl->cfg.auto_reconnect && pl->reconnect_count < MAX_RECONNECT_ATTEMPTS) {
                pl->reconnect_count++;
                /* Экспоненциальная задержка: base * 2^(attempt-1), ограничена max */
                uint32_t delay_ms = RECONNECT_BASE_DELAY_MS * (1u << (pl->reconnect_count - 1));
                if (delay_ms > RECONNECT_MAX_DELAY_MS) {
                    delay_ms = RECONNECT_MAX_DELAY_MS;
                }
                pipeline_send_event(pl, AUDIO_EVENT_STREAM_RECONNECTING, NULL, 0);
                ESP_LOGI(TAG, "Reconnect attempt %" PRIu32 "/%" PRIu32 " in %" PRIu32 " ms",
                         pl->reconnect_count, MAX_RECONNECT_ATTEMPTS, delay_ms);
                vTaskDelay(pdMS_TO_TICKS(delay_ms));
                continue;
            } else {
                pipeline_send_event(pl, AUDIO_EVENT_STREAM_ERROR, NULL, 0);
                xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
                pl->play_requested = false;
                xSemaphoreGive(pl->state_mutex);
                continue;
            }
        }

        /* Инициализировать счётчик байтов до метаданных */
        xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
        if (pl->http) {
            pl->http->icy_bytes_until_meta = pl->http->icy_metaint;
        }
        xSemaphoreGive(pl->state_mutex);

        pipeline_set_state(pl, AUDIO_STATE_PLAYING);
        pl->reconnect_count = 0;

        /* Читать данные и записывать в буфер */
        while (1) {
            xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
            bool should_stop = pl->stop_requested || !pl->play_requested;
            bool should_pause = pl->pause_requested;
            xSemaphoreGive(pl->state_mutex);

            if (should_stop) break;

            if (should_pause) {
                pipeline_set_state(pl, AUDIO_STATE_PAUSED);
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }

            pipeline_set_state(pl, AUDIO_STATE_PLAYING);

            /* Проверить место в буфере через адаптивный предбуфер */
            size_t available = ring_buffer_available(pl->rb);
            radio_prebuffer_plan_t plan = radio_prebuffer_plan(&pl->prebuffer, available, false);

            if (!plan.should_read) {
                /* Буфер достаточно заполнен, подождать */
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }

            /* Ограничить размер чтения планом предбуфера */
            size_t read_size = plan.max_bytes > 0 ? plan.max_bytes : HTTP_READ_CHUNK_SIZE;
            if (read_size > HTTP_READ_CHUNK_SIZE) {
                read_size = HTTP_READ_CHUNK_SIZE;
            }

            /* Прочитать из HTTP (с поддержкой ICY метаданных) */
            int ret = http_stream_read(pl->http, read_buf, read_size);
            if (ret <= 0) {
                /* Поток закончился или ошибка */
                ESP_LOGW(TAG, "HTTP поток закончен или ошибка: ret=%d", ret);
                http_stream_destroy(pl->http);
                pl->http = NULL;

                if (pl->cfg.auto_reconnect && pl->reconnect_count < MAX_RECONNECT_ATTEMPTS) {
                    pl->reconnect_count++;
                    uint32_t delay_ms = RECONNECT_BASE_DELAY_MS * (1u << (pl->reconnect_count - 1));
                    if (delay_ms > RECONNECT_MAX_DELAY_MS) {
                        delay_ms = RECONNECT_MAX_DELAY_MS;
                    }
                    pipeline_set_state(pl, AUDIO_STATE_BUFFERING);
                    pipeline_send_event(pl, AUDIO_EVENT_STREAM_RECONNECTING, NULL, 0);
                    vTaskDelay(pdMS_TO_TICKS(delay_ms));
                    break; /* Выйти из внутреннего цикла, переподключиться */
                } else {
                    pipeline_set_state(pl, AUDIO_STATE_ERROR);
                    pipeline_send_event(pl, AUDIO_EVENT_STREAM_ERROR, NULL, 0);
                    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
                    pl->play_requested = false;
                    xSemaphoreGive(pl->state_mutex);
                    break;
                }
            }

            /* Записать в буфер */
            ring_buffer_write(pl->rb, read_buf, ret);
            pl->bytes_played += ret;
        }
    }

    free(read_buf);
    vTaskDelete(NULL);
}

/* ============================================================================
 * Задача декодера (потребитель данных)
 * ============================================================================ */

static void decoder_task(void *pvParameters)
{
    audio_pipeline_t *pl = (audio_pipeline_t *)pvParameters;
    /* Размер одного фрейма (все каналы одного сэмпла), а не секунда аудио */
    size_t frame_size = pl->cfg.channels * (pl->cfg.bits_per_sample / 8);
    size_t frames_per_write = 64;
    size_t write_size = frames_per_write * frame_size;

    int16_t *samples = malloc(write_size);
    if (samples == NULL) {
        ESP_LOGE(TAG, "Не удалось выделить буфер сэмплов");
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "Декодер задача запущена, размер кадра=%d байт", write_size);

    while (1) {
        xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
        bool should_stop = pl->stop_requested;
        bool should_pause = pl->pause_requested;
        bool play_req = pl->play_requested;
        int current_volume = pl->cfg.volume;
        xSemaphoreGive(pl->state_mutex);

        if (should_stop) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        if (!play_req || should_pause) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        /* Пересчитывать gain при каждой итерации — громкость может меняться через веб-UI */
        float volume_gain = (float)current_volume / 100.0f;

        /* Прочитать данные из буфера */
        size_t read = ring_buffer_read(pl->rb, (uint8_t *)samples, write_size, 1000);
        if (read == 0) {
            /* Буфер пуст - possible underrun */
            pipeline_send_event(pl, AUDIO_EVENT_BUFFER_UNDERRUN, NULL, 0);
            /* Генерируем цифровую тишину, чтобы защитить динамик от треска */
            memset(samples, 0, write_size);
            size_t bytes_written = 0;
            i2s_channel_write(pl->i2s_chan, samples, write_size,
                              &bytes_written, portMAX_DELAY);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        /* Декодировать (для WAV/PCM - просто копирование) */
        size_t decoded = decoder_decode(pl->decoder, (const uint8_t *)samples,
                                         read, samples, write_size);
        if (decoded == 0) continue;

        /* Применить громкость (цифровой gain) */
        for (size_t i = 0; i < decoded / sizeof(int16_t); i++) {
            int32_t sample = (int32_t)samples[i] * volume_gain;
            if (sample > 32767) sample = 32767;
            if (sample < -32768) sample = -32768;
            samples[i] = (int16_t)sample;
        }

        /* Записать в I2S */
        size_t bytes_written = 0;
        esp_err_t ret = i2s_channel_write(pl->i2s_chan, samples, decoded,
                                          &bytes_written, portMAX_DELAY);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Ошибка записи в I2S: %s", esp_err_to_name(ret));
        }

        /* Обновить позицию */
        pl->position_ms += (uint32_t)((bytes_written * 1000) /
                                      (pl->cfg.sample_rate * pl->cfg.channels *
                                       (pl->cfg.bits_per_sample / 8)));
    }

    free(samples);
    vTaskDelete(NULL);
}

/* ============================================================================
 * Публичный API
 * ============================================================================ */

esp_err_t audio_pipeline_create(const audio_pipeline_cfg_t *cfg,
                                audio_event_cb_t cb, void *ctx,
                                void **out)
{
    if (cfg == NULL || out == NULL) return ESP_ERR_INVALID_ARG;

    /* Инициализировать TCP/IP стек (требуется для esp_http_client/DNS) */
    esp_err_t ret = esp_netif_init();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Не удалось инициализировать esp_netif: %s", esp_err_to_name(ret));
        return ret;
    }

    audio_pipeline_t *pl = calloc(1, sizeof(audio_pipeline_t));
    if (pl == NULL) return ESP_ERR_NO_MEM;

    pl->cfg = *cfg;
    pl->state = AUDIO_STATE_IDLE;
    pl->event_cb = cb;
    pl->event_ctx = ctx;
    pl->play_requested = false;
    pl->stop_requested = false;
    pl->pause_requested = false;
    pl->reconnect_count = 0;
    pl->bytes_played = 0;
    pl->position_ms = 0;

    /* Создать мьютекс состояния */
    pl->state_mutex = xSemaphoreCreateMutex();
    if (pl->state_mutex == NULL) {
        free(pl);
        return ESP_ERR_NO_MEM;
    }

    /* Создать группу событий */
    pl->event_group = xEventGroupCreate();
    if (pl->event_group == NULL) {
        vSemaphoreDelete(pl->state_mutex);
        free(pl);
        return ESP_ERR_NO_MEM;
    }

    /* Создать очередь событий */
    pl->event_queue = xQueueCreate(EVENT_QUEUE_SIZE, sizeof(audio_event_t));
    if (pl->event_queue == NULL) {
        vSemaphoreDelete(pl->state_mutex);
        vEventGroupDelete(pl->event_group);
        free(pl);
        return ESP_ERR_NO_MEM;
    }

    /* Создать кольцевой буфер */
    size_t buffer_size = cfg->buffer_size_ms > 0
        ? (cfg->sample_rate * cfg->channels * (cfg->bits_per_sample / 8) * cfg->buffer_size_ms) / 1000
        : DEFAULT_BUFFER_SIZE;
    pl->rb = ring_buffer_create(buffer_size);
    if (pl->rb == NULL) {
        vSemaphoreDelete(pl->state_mutex);
        vEventGroupDelete(pl->event_group);
        vQueueDelete(pl->event_queue);
        free(pl);
        return ESP_ERR_NO_MEM;
    }

    /* Инициализировать адаптивный предбуфер */
    radio_prebuffer_config_init(&pl->prebuffer, buffer_size, HTTP_READ_CHUNK_SIZE);

    /* Инициализировать декодер */
    pl->decoder = calloc(1, sizeof(decoder_state_t));
    if (pl->decoder == NULL) {
        ring_buffer_destroy(pl->rb);
        vSemaphoreDelete(pl->state_mutex);
        vEventGroupDelete(pl->event_group);
        vQueueDelete(pl->event_queue);
        free(pl);
        return ESP_ERR_NO_MEM;
    }

    audio_format_t format = detect_format(cfg->url ? cfg->url : "");
    esp_err_t dec_ret = decoder_init(pl->decoder, format, cfg->sample_rate,
                                  cfg->channels, cfg->bits_per_sample);
    if (dec_ret != ESP_OK) {
        decoder_destroy(pl->decoder);
        free(pl->decoder);
        ring_buffer_destroy(pl->rb);
        vSemaphoreDelete(pl->state_mutex);
        vEventGroupDelete(pl->event_group);
        vQueueDelete(pl->event_queue);
        free(pl);
        return ret;
    }

    /* Инициализировать I2S канал */
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    ret = i2s_new_channel(&chan_cfg, &pl->i2s_chan, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось создать I2S канал: %s", esp_err_to_name(ret));
        decoder_destroy(pl->decoder);
        free(pl->decoder);
        ring_buffer_destroy(pl->rb);
        vSemaphoreDelete(pl->state_mutex);
        vEventGroupDelete(pl->event_group);
        vQueueDelete(pl->event_queue);
        free(pl);
        return ret;
    }

    /* Определить битность для I2S конфигурации */
    i2s_data_bit_width_t i2s_bit_width;
    if (cfg->bits_per_sample == 16) {
        i2s_bit_width = I2S_DATA_BIT_WIDTH_16BIT;
    } else if (cfg->bits_per_sample == 24) {
        i2s_bit_width = I2S_DATA_BIT_WIDTH_24BIT;
    } else {
        i2s_bit_width = I2S_DATA_BIT_WIDTH_32BIT;
    }

    i2s_slot_mode_t i2s_slot_mode = (cfg->channels == 1) ? I2S_SLOT_MODE_MONO : I2S_SLOT_MODE_STEREO;

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(cfg->sample_rate),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(i2s_bit_width, i2s_slot_mode),
        .gpio_cfg = {
            .mclk = GPIO_NUM_NC,
            .bclk = GPIO_NUM_5,
            .ws   = GPIO_NUM_4,
            .dout = GPIO_NUM_6,
            .din  = GPIO_NUM_NC,
            .invert_flags = { .mclk_inv = false, .bclk_inv = false, .ws_inv = false },
        },
    };
    ret = i2s_channel_init_std_mode(pl->i2s_chan, &std_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать I2S: %s", esp_err_to_name(ret));
        i2s_del_channel(pl->i2s_chan);
        decoder_destroy(pl->decoder);
        free(pl->decoder);
        ring_buffer_destroy(pl->rb);
        vSemaphoreDelete(pl->state_mutex);
        vEventGroupDelete(pl->event_group);
        vQueueDelete(pl->event_queue);
        free(pl);
        return ret;
    }

    ret = i2s_channel_enable(pl->i2s_chan);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось включить I2S канал: %s", esp_err_to_name(ret));
        i2s_del_channel(pl->i2s_chan);
        decoder_destroy(pl->decoder);
        free(pl->decoder);
        ring_buffer_destroy(pl->rb);
        vSemaphoreDelete(pl->state_mutex);
        vEventGroupDelete(pl->event_group);
        vQueueDelete(pl->event_queue);
        free(pl);
        return ret;
    }

    /* Создать задачи */
    xTaskCreate(http_stream_task, "http_stream", HTTP_TASK_STACK, pl,
                HTTP_TASK_PRIO, &pl->http_task);
    xTaskCreate(decoder_task, "audio_decoder", DECODER_TASK_STACK, pl,
                DECODER_TASK_PRIO, &pl->decoder_task);

    pipeline_set_state(pl, AUDIO_STATE_STOPPED);

    *out = pl;
    ESP_LOGI(TAG, "Аудиопайплайн создан");
    return ESP_OK;
}

esp_err_t audio_pipeline_destroy(void *pipeline)
{
    if (pipeline == NULL) return ESP_ERR_INVALID_ARG;

    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;

    /* Остановить воспроизведение */
    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
    pl->stop_requested = true;
    pl->play_requested = false;
    xSemaphoreGive(pl->state_mutex);

    vTaskDelay(pdMS_TO_TICKS(500));

    /* Удалить задачи */
    if (pl->http_task) vTaskDelete(pl->http_task);
    if (pl->decoder_task) vTaskDelete(pl->decoder_task);

    /* Уничтожить HTTP stream */
    if (pl->http) http_stream_destroy(pl->http);

    /* Отключить и удалить I2S канал */
    if (pl->i2s_chan) {
        i2s_channel_disable(pl->i2s_chan);
        i2s_del_channel(pl->i2s_chan);
    }

    /* Освободить ресурсы */
    if (pl->decoder) decoder_destroy(pl->decoder);
    if (pl->decoder) free(pl->decoder);
    if (pl->rb) ring_buffer_destroy(pl->rb);
    if (pl->state_mutex) vSemaphoreDelete(pl->state_mutex);
    if (pl->event_group) vEventGroupDelete(pl->event_group);
    if (pl->event_queue) vQueueDelete(pl->event_queue);

    free(pl);
    ESP_LOGI(TAG, "Аудиопайплайн уничтожен");
    return ESP_OK;
}

esp_err_t audio_pipeline_play(void *pipeline)
{
    if (pipeline == NULL) return ESP_ERR_INVALID_ARG;
    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;

    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
    if (pl->cfg.url == NULL) {
        xSemaphoreGive(pl->state_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    pl->play_requested = true;
    pl->stop_requested = false;
    pl->pause_requested = false;
    xSemaphoreGive(pl->state_mutex);

    return ESP_OK;
}

esp_err_t audio_pipeline_pause(void *pipeline)
{
    if (pipeline == NULL) return ESP_ERR_INVALID_ARG;
    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;

    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
    pl->pause_requested = true;
    xSemaphoreGive(pl->state_mutex);

    return ESP_OK;
}

esp_err_t audio_pipeline_stop(void *pipeline)
{
    if (pipeline == NULL) return ESP_ERR_INVALID_ARG;
    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;

    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
    pl->stop_requested = true;
    pl->play_requested = false;
    pl->pause_requested = false;
    pl->reconnect_count = 0;
    xSemaphoreGive(pl->state_mutex);

    ring_buffer_clear(pl->rb);
    pipeline_set_state(pl, AUDIO_STATE_STOPPED);

    return ESP_OK;
}

esp_err_t audio_pipeline_set_track(void *pipeline, const char *url)
{
    if (pipeline == NULL || url == NULL) return ESP_ERR_INVALID_ARG;
    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;

    audio_pipeline_stop(pipeline);

    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
    pl->cfg.url = url;
    pl->play_requested = true;
    pl->stop_requested = false;
    xSemaphoreGive(pl->state_mutex);

    audio_format_t format = detect_format(url);
    decoder_init(pl->decoder, format, pl->cfg.sample_rate,
                  pl->cfg.channels, pl->cfg.bits_per_sample);

    audio_format_t fmt_data = format;
    pipeline_send_event(pl, AUDIO_EVENT_TRACK_CHANGED, &fmt_data, sizeof(fmt_data));

    return ESP_OK;
}

esp_err_t audio_pipeline_set_volume(void *pipeline, int volume)
{
    if (pipeline == NULL) return ESP_ERR_INVALID_ARG;
    if (volume < 0 || volume > 100) return ESP_ERR_INVALID_ARG;

    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;
    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
    pl->cfg.volume = volume;
    xSemaphoreGive(pl->state_mutex);

    return ESP_OK;
}

esp_err_t audio_pipeline_get_volume(void *pipeline, int *volume)
{
    if (pipeline == NULL || volume == NULL) return ESP_ERR_INVALID_ARG;
    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;

    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
    *volume = pl->cfg.volume;
    xSemaphoreGive(pl->state_mutex);

    return ESP_OK;
}

esp_err_t audio_pipeline_get_state(void *pipeline, audio_state_t *state)
{
    if (pipeline == NULL || state == NULL) return ESP_ERR_INVALID_ARG;
    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;

    xSemaphoreTake(pl->state_mutex, portMAX_DELAY);
    *state = pl->state;
    xSemaphoreGive(pl->state_mutex);

    return ESP_OK;
}

esp_err_t audio_pipeline_get_position(void *pipeline, uint32_t *position_ms)
{
    if (pipeline == NULL || position_ms == NULL) return ESP_ERR_INVALID_ARG;
    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;

    *position_ms = pl->position_ms;
    return ESP_OK;
}

esp_err_t audio_pipeline_get_track_info(void *pipeline, audio_format_t *format,
                                         int *sample_rate, int *channels,
                                         int *bitrate)
{
    if (pipeline == NULL) return ESP_ERR_INVALID_ARG;
    audio_pipeline_t *pl = (audio_pipeline_t *)pipeline;

    if (format) *format = pl->decoder->format;
    if (sample_rate) *sample_rate = pl->decoder->sample_rate;
    if (channels) *channels = pl->decoder->channels;
    if (bitrate) *bitrate = pl->decoder->bitrate;

    return ESP_OK;
}
