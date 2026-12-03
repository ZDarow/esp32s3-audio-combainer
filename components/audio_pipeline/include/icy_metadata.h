#ifndef ICY_METADATA_H
#define ICY_METADATA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Парсер ICY метаданных (Shoutcast/Icecast потоковое вещание).
 *
 * ICY протокол встраивает метаданные (название трека) в аудиопоток через
 * special metadata blocks. Сервер отправляет заголовок icy-metaint, который
 * указывает интервал в байтах между метаданными.
 *
 * Проблема кодировки: ICY ничего не говорит о наборе символов. Разные серверы
 * отправляют разные кодировки — UTF-8, Windows-1251, Latin-1. Данный парсер
 * автоматически определяет кодировку и конвертирует в UTF-8.
 * ============================================================================ */

#define ICY_METADATA_TITLE_MAX_LEN 192
#define ICY_METADATA_BLOCK_MAX_LEN (255U * 16U)

typedef enum {
    ICY_METADATA_OK = 0,
    ICY_METADATA_INVALID_ARG,
    ICY_METADATA_OUTPUT_TOO_SMALL,
} icy_metadata_result_t;

/* Callback для уведомления о новом названии трека. */
typedef void (*icy_metadata_title_callback_t)(void *context, const char *title);

/* Состояние парсера ICY метаданных. */
typedef struct {
    size_t interval;           /* Байт аудио между блоками метаданных (icy-metaint) */
    size_t audio_remaining;    /* Байт аудио до следующего блока метаданных */
    size_t metadata_remaining; /* Байт метаданных до конца текущего блока */
    size_t metadata_length;    /* Общая длина текущего блока метаданных */
    icy_metadata_title_callback_t title_callback;
    void *title_context;
    char metadata[ICY_METADATA_BLOCK_MAX_LEN + 1U]; /* Буфер для накопления метаданных */
} icy_metadata_t;

/* Инициализировать парсер с заданным интервалом и callback. */
void icy_metadata_init(icy_metadata_t *parser, size_t interval,
                       icy_metadata_title_callback_t title_callback, void *title_context);

/*
 * Подать данные в парсер.
 *
 * input / input_length — сырые данные из потока (смесь аудио и метаданных).
 * audio_output / audio_capacity — куда записать очищенный аудиопоток
 *   (метаданные извлекаются и не копируются сюда).
 * audio_length — сколько байт аудио реально записано.
 *
 * Возвращает ICY_METADATA_OK при успехе, иначе код ошибки.
 */
icy_metadata_result_t icy_metadata_feed(icy_metadata_t *parser,
                                        const uint8_t *input, size_t input_length,
                                        uint8_t *audio_output, size_t audio_capacity,
                                        size_t *audio_length);

/*
 * Конвертировать строку из ICY метаданных в UTF-8.
 *
 * ICY не указывает кодировку. Серверы отправляют что угодно:
 *   - online.olimpfm.ru: titles в UTF-8, icy-name в Windows-1251 на одном соединении
 *   - Другие: Latin-1
 *
 * Валидный UTF-8 сохраняется как есть. Все остальное интерпретируется как
 * Windows-1251 когда выглядит как русский, и как Latin-1 иначе.
 * Обрезка останавливается на границе символа. Всегда завершается нулем
   при ненулевой capacity.
 */
size_t icy_metadata_text_to_utf8(const char *input, char *output, size_t capacity);

#ifdef __cplusplus
}
#endif

#endif /* ICY_METADATA_H */