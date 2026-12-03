#ifndef OTA_IMAGE_H
#define OTA_IMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * OTA Image Validation.
 *
 * Проверяет целостность и совместимость прошивки перед записью во флеш.
 * Защищает от установки несовместимой или beschädенной прошивки.
 * ============================================================================ */

/* Магическая метка изображения jRadio прошивки. */
#define OTA_IMAGE_MAGIC 0x52444A4Eu  /* "JRD1" в little-endian */

/* Версия формата образа. */
#define OTA_IMAGE_FORMAT_VERSION 1

/* Заголовок образа прошивки (прямо после загрузочного сектора). */
typedef struct {
    uint32_t magic;           /* Магическая метка OTA_IMAGE_MAGIC */
    uint32_t format_version;  /* Версия формата образа */
    uint32_t image_size;      /* Размер всего образа в байтах */
    uint32_t image_crc32;     /* CRC32 всего образа (включая этот заголовок) */
    uint32_t chip_id;         /* Идентификатор чипа (ESP32_S3 = 9) */
    uint32_t min_chip_rev;    /* Минимальная ревизия чипа */
    uint32_t max_chip_rev;    /* Максимальная ревизия чипа */
    uint32_t build_timestamp; /* Время сборки (Unix timestamp) */
    char     build_id[32];    /* Уникальный идентификатор сборки */
} ota_image_header_t;

/* Результаты валидации образа. */
typedef enum {
    OTA_IMAGE_OK = 0,
    OTA_IMAGE_ERR_INVALID_MAGIC,      /* Неверная магическая метка */
    OTA_IMAGE_ERR_INVALID_VERSION,    /* Неподдерживаемая версия формата */
    OTA_IMAGE_ERR_INVALID_CRC,        /* CRC не совпадает */
    OTA_IMAGE_ERR_INVALID_SIZE,       /* Неверный размер образа */
    OTA_IMAGE_ERR_UNSUPPORTED_CHIP,   /* Чип не поддерживается */
    OTA_IMAGE_ERR_UNSUPPORTED_REV,    /* Ревизия чипа не в диапазоне */
    OTA_IMAGE_ERR_TOO_LARGE,          /* Образ больше доступного раздела */
    OTA_IMAGE_ERR_NULL_POINTER,       /* Нулевой указатель */
} ota_image_err_t;

/* Валидировать заголовочную часть образа прошивки.
 * data — указатель на начало образа, size — размер буфера.
 * Возвращает OTA_IMAGE_OK при успехе, иначе код ошибки. */
ota_image_err_t ota_image_validate_header(const void *data, size_t size);

/* Проверить совместимость образа с текущим чипом.
 * Возвращает OTA_IMAGE_OK если чип совместим. */
ota_image_err_t ota_image_check_chip_compatibility(const void *data, size_t size);

/* Выполнить полную валидацию образа (заголовок + CRC + чип). */
ota_image_err_t ota_image_validate_full(const void *data, size_t size,
                                         size_t partition_size);

#ifdef __cplusplus
}
#endif

#endif /* OTA_IMAGE_H */