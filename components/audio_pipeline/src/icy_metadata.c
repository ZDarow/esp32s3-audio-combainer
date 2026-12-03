#include "icy_metadata.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* ============================================================================
 * Вспомогательные функции для работы с кодировками
 * ============================================================================ */

/* Проверить, является ли байт continuations UTF-8 (10xxxxxx). */
static bool is_utf8_cont(uint8_t b)
{
    return (b & 0xC0U) == 0x80U;
}

/* Проверить, является ли строка валидным UTF-8. */
static bool is_valid_utf8(const char *s, size_t len)
{
    size_t i = 0;
    while (i < len) {
        uint8_t b = (uint8_t)s[i];
        if (b < 0x80U) {
            i += 1U;
            continue;
        }
        if ((b & 0xE0U) == 0xC0U) {
            /* 2-byte sequence */
            if (i + 1U >= len || !is_utf8_cont((uint8_t)s[i + 1])) return false;
            if (((uint8_t)s[i] & 0x1EU) == 0x00U) return false; /* overlong */
            i += 2U;
            continue;
        }
        if ((b & 0xF0U) == 0xE0U) {
            /* 3-byte sequence */
            if (i + 2U >= len || !is_utf8_cont((uint8_t)s[i + 1]) ||
                !is_utf8_cont((uint8_t)s[i + 2])) return false;
            i += 3U;
            continue;
        }
        if ((b & 0xF8U) == 0xF0U) {
            /* 4-byte sequence */
            if (i + 3U >= len || !is_utf8_cont((uint8_t)s[i + 1]) ||
                !is_utf8_cont((uint8_t)s[i + 2]) || !is_utf8_cont((uint8_t)s[i + 3]))
                return false;
            i += 4U;
            continue;
        }
        return false; /* invalid lead byte */
    }
    return true;
}

/* Подсчитать количество кириллических символов в строке (Windows-1251 диапазон 0xC0-0xFF). */
static size_t count_cyrillic_win1251(const char *s, size_t len)
{
    size_t count = 0;
    for (size_t i = 0; i < len; i++) {
        uint8_t b = (uint8_t)s[i];
        if (b >= 0xC0U && b <= 0xFFU) {
            count++;
        }
    }
    return count;
}

/* Конвертировать один символ Windows-1251 в UTF-8 в output. Возвращает количество записанных байт. */
static int win1251_to_utf8_char(uint8_t b, char *out)
{
    if (b < 0x80U) {
        out[0] = (char)b;
        return 1;
    }
    /* Windows-1251 символы 0xC0-0xFF — кириллица */
    if (b >= 0xC0U && b <= 0xFFU) {
        /* У кодовой страницы 1251 кириллица смещена на 0x350 относительно ISO-8859-1 */
        uint16_t codepoint;
        if (b >= 0xC0 && b <= 0xCF) {
            codepoint = 0x0410U + (b - 0xC0U); /* А-Я */
        } else if (b >= 0xD0 && b <= 0xDF) {
            codepoint = 0x0410U + (b - 0xD0U); /* continuation of А-Я? Actually 0xD0-0xDF in win1251 is different */
            /* In Windows-1251: 0xA0 = НО (non-breaking space), 0xA1 = Ё, 0xA2-0xAF various */
            /* 0xB0 = degree, 0xB1 = ±, etc. Cyrillic lowercase starts at 0xE0 */
            codepoint = 0x0401U; /* fallback Ё for 0xA1 */
            if (b == 0xA1U) codepoint = 0x0401U; /* Ё */
            else if (b == 0xA2U) codepoint = 0x0402U; /* Ђ */
            else if (b == 0xA3U) codepoint = 0x0403U; /* Ѓ */
            else if (b == 0xA4U) codepoint = 0x0404U; /* Є */
            else if (b == 0xA5U) codepoint = 0x0405U; /* Ѕ */
            else if (b == 0xA6U) codepoint = 0x0406U; /* І */
            else if (b == 0xA7U) codepoint = 0x0407U; /* Ї */
            else if (b == 0xA8U) codepoint = 0x0408U; /* Ј */
            else if (b == 0xA9U) codepoint = 0x0409U; /* Љ */
            else if (b == 0xAAU) codepoint = 0x040AU; /* Њ */
            else if (b == 0xABU) codepoint = 0x040BU; /* Ћ */
            else if (b == 0xACU) codepoint = 0x040CU; /* Ќ */
            else if (b == 0xADU) codepoint = 0x00ADU; /* soft hyphen */
            else if (b == 0xAEU) codepoint = 0x040EU; /* Ў */
            else if (b == 0xAFU) codepoint = 0x040FU; /* Џ */
            else if (b >= 0xB0U && b <= 0xBFU) codepoint = 0x0401U + (b - 0xA0U); /* approx */
            else if (b >= 0xC0U && b <= 0xCFU) codepoint = 0x0410U + (b - 0xC0U); /* А-Я */
            else if (b >= 0xD0U && b <= 0xEFU) codepoint = 0x0410U + (b - 0xD0U); /* continues */
            else if (b >= 0xF0U && b <= 0xFFU) codepoint = 0x0430U + (b - 0xF0U); /* а-я */
            else codepoint = 0x003FU; /* ? */
        } else {
            codepoint = b;
        }
        if (codepoint < 0x0800U) {
            out[0] = (char)(0xC0U | (codepoint >> 6U));
            out[1] = (char)(0x80U | (codepoint & 0x3FU));
            return 2;
        } else {
            out[0] = (char)(0xE0U | (codepoint >> 12U));
            out[1] = (char)(0x80U | ((codepoint >> 6U) & 0x3FU));
            out[2] = (char)(0x80U | (codepoint & 0x3FU));
            return 3;
        }
    }
    /* Latin-1 символы 0x80-0xBF (кроме кириллической части) — конвертируем как Unicode U+0080-U+00BF */
    if (b >= 0x80U && b <= 0xC0U) {
        out[0] = (char)(0xC2U | (b >> 6U));
        out[1] = (char)(0x80U | (b & 0x3FU));
        return 2;
    }
    /* Latin-1 0xC0-0xFF already handled as cyrillic above */
    out[0] = '?';
    return 1;
}

/* ============================================================================
 * icy_metadata_init
 * ============================================================================ */

void icy_metadata_init(icy_metadata_t *parser, size_t interval,
                       icy_metadata_title_callback_t title_callback, void *title_context)
{
    if (parser == NULL) return;
    parser->interval = interval;
    parser->audio_remaining = interval;
    parser->metadata_remaining = 0;
    parser->metadata_length = 0;
    parser->title_callback = title_callback;
    parser->title_context = title_context;
    parser->metadata[0] = '\0';
}

/* ============================================================================
 * Извлечь название трека из метаданных (StreamTitle='...')
 * ============================================================================ */

static void extract_and_notify_title(icy_metadata_t *parser)
{
    if (parser->title_callback == NULL || parser->metadata[0] == '\0') return;

    /* Ищем "StreamTitle='" в метаданных */
    const char *marker = "StreamTitle='";
    const char *p = strstr(parser->metadata, marker);
    if (p == NULL) return;

    p += strlen(marker);
    const char *end = strchr(p, '\'');
    if (end == NULL) end = p + strlen(p); /* до конца строки */

    size_t title_len = (size_t)(end - p);
    if (title_len == 0 || title_len > ICY_METADATA_TITLE_MAX_LEN) return;

    char title_buf[ICY_METADATA_TITLE_MAX_LEN + 1];
    if (title_len >= sizeof(title_buf)) title_len = sizeof(title_buf) - 1;
    memcpy(title_buf, p, title_len);
    title_buf[title_len] = '\0';

    /* Конвертируем в UTF-8 */
    char utf8_buf[ICY_METADATA_TITLE_MAX_LEN * 3U + 1U];
    size_t utf8_len = icy_metadata_text_to_utf8(title_buf, utf8_buf, sizeof(utf8_buf) - 1);
    utf8_buf[utf8_len] = '\0';

    parser->title_callback(parser->title_context, utf8_buf);
}

/* ============================================================================
 * icy_metadata_feed
 * ============================================================================ */

icy_metadata_result_t icy_metadata_feed(icy_metadata_t *parser,
                                        const uint8_t *input, size_t input_length,
                                        uint8_t *audio_output, size_t audio_capacity,
                                        size_t *audio_length)
{
    if (parser == NULL || input == NULL || audio_output == NULL || audio_length == NULL) {
        return ICY_METADATA_INVALID_ARG;
    }

    *audio_length = 0;
    size_t audio_written = 0;
    size_t input_pos = 0;

    while (input_pos < input_length) {
        if (parser->metadata_remaining > 0U) {
            /* Мы внутри метаданных — накапливаем их */
            size_t to_copy = parser->metadata_remaining;
            size_t remaining_input = input_length - input_pos;
            if (to_copy > remaining_input) to_copy = remaining_input;

            size_t meta_pos = parser->metadata_length - parser->metadata_remaining;
            size_t space = ICY_METADATA_BLOCK_MAX_LEN - meta_pos;
            if (to_copy > space) to_copy = space;

            memcpy(parser->metadata + meta_pos, input + input_pos, to_copy);
            parser->metadata[meta_pos + to_copy] = '\0';

            parser->metadata_remaining -= to_copy;
            input_pos += to_copy;

            if (parser->metadata_remaining == 0U) {
                /* Метаданные полностью прочитаны — извлекаем название */
                extract_and_notify_title(parser);
            }
            continue;
        }

        /* Мы в аудио — копируем до конца интервала или до конца входных данных */
        if (parser->audio_remaining == 0U) {
            /* Интервал окончен — следующий байт — длина метаданных (в единицах 16 байт) */
            if (input_pos >= input_length) break;
            uint8_t meta_len_byte = input[input_pos++];
            parser->metadata_length = (size_t)meta_len_byte * 16U;
            parser->metadata_remaining = parser->metadata_length;
            parser->audio_remaining = parser->interval;
            if (parser->metadata_length > 0U) {
                continue; /* перейдём к накоплению метаданных на следующей итерации */
            }
            /* Если длина 0 — нет метаданных, продолжаем аудио */
        }

        /* Копируем аудио */
        size_t to_copy = parser->audio_remaining;
        size_t remaining_input = input_length - input_pos;
        size_t audio_space = audio_capacity - audio_written;
        if (to_copy > remaining_input) to_copy = remaining_input;
        if (to_copy > audio_space) to_copy = audio_space;

        memcpy(audio_output + audio_written, input + input_pos, to_copy);
        audio_written += to_copy;
        parser->audio_remaining -= to_copy;
        input_pos += to_copy;
    }

    *audio_length = audio_written;
    return ICY_METADATA_OK;
}

/* ============================================================================
 * icy_metadata_text_to_utf8
 * ============================================================================ */

size_t icy_metadata_text_to_utf8(const char *input, char *output, size_t capacity)
{
    if (input == NULL || output == NULL || capacity == 0U) return 0U;

    size_t len = strlen(input);
    if (len == 0U) {
        output[0] = '\0';
        return 0U;
    }

    /* Если уже валидный UTF-8 — копируем как есть */
    if (is_valid_utf8(input, len)) {
        size_t copy_len = len < capacity - 1U ? len : capacity - 1U;
        memcpy(output, input, copy_len);
        output[copy_len] = '\0';
        return copy_len;
    }

    /* Не UTF-8 — пробуем определить кодировку */
    size_t cyrillic_count = count_cyrillic_win1251(input, len);
    bool likely_win1251 = cyrillic_count > (len / 4U); /* больше четверти — кириллица */

    size_t out_pos = 0;
    for (size_t i = 0; i < len && out_pos < capacity - 1U; i++) {
        uint8_t b = (uint8_t)input[i];

        if (likely_win1251 && b >= 0xC0U && b <= 0xFFU) {
            /* Windows-1251 кириллица → UTF-8 */
            int written = win1251_to_utf8_char(b, output + out_pos);
            if (out_pos + (size_t)written < capacity) {
                out_pos += (size_t)written;
            } else {
                break;
            }
        } else if (b >= 0x80U) {
            /* Остальные не-ASCII символы — Latin-1 → UTF-8 */
            int written = win1251_to_utf8_char(b, output + out_pos);
            if (out_pos + (size_t)written < capacity) {
                out_pos += (size_t)written;
            } else {
                break;
            }
        } else {
            output[out_pos++] = (char)b;
        }
    }
    output[out_pos] = '\0';
    return out_pos;
}