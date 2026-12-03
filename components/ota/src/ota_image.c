#include "ota_image.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_chip_info.h"
#include "esp_efuse.h"
#include "esp_log.h"

static const char *TAG = "ota_image";

/* ============================================================================
 * CRC32
 * ============================================================================ */

/* Таблица CRC32 для быстрого вычисления. */
static uint32_t crc32_table[256];

static bool crc32_table_initialized = false;

static void crc32_init_table(void)
{
    if (crc32_table_initialized) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t crc = i;
        for (uint32_t j = 0; j < 8; j++) {
            if (crc & 1u)
                crc = (crc >> 1u) ^ 0xEDB88320u;
            else
                crc >>= 1u;
        }
        crc32_table[i] = crc;
    }
    crc32_table_initialized = true;
}

static uint32_t crc32_compute(const void *data, size_t len, uint32_t crc)
{
    crc32_init_table();
    crc = crc ^ 0xFFFFFFFFu;
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; i++) {
        crc = crc32_table[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8u);
    }
    return crc ^ 0xFFFFFFFFu;
}

/* ============================================================================
 * ota_image_validate_header
 * ============================================================================ */

ota_image_err_t ota_image_validate_header(const void *data, size_t size)
{
    if (data == NULL) return OTA_IMAGE_ERR_NULL_POINTER;
    if (size < sizeof(ota_image_header_t)) return OTA_IMAGE_ERR_INVALID_SIZE;

    const ota_image_header_t *hdr = (const ota_image_header_t *)data;

    /* Проверка магической метки */
    if (hdr->magic != OTA_IMAGE_MAGIC) {
        ESP_LOGE(TAG, "Неверная магическая метка: 0x%08X (ожидается 0x%08X)",
                 hdr->magic, OTA_IMAGE_MAGIC);
        return OTA_IMAGE_ERR_INVALID_MAGIC;
    }

    /* Проверка версии формата */
    if (hdr->format_version != OTA_IMAGE_FORMAT_VERSION) {
        ESP_LOGE(TAG, "Неподдерживаемая версия формата: %u (ожидается %u)",
                 hdr->format_version, OTA_IMAGE_FORMAT_VERSION);
        return OTA_IMAGE_ERR_INVALID_VERSION;
    }

    /* Проверка размера образа */
    if (hdr->image_size == 0 || hdr->image_size > size) {
        ESP_LOGE(TAG, "Неверный размер образа: %u (буфер: %u)",
                 hdr->image_size, (uint32_t)size);
        return OTA_IMAGE_ERR_INVALID_SIZE;
    }

    return OTA_IMAGE_OK;
}

/* ============================================================================
 * ota_image_check_chip_compatibility
 * ============================================================================ */

ota_image_err_t ota_image_check_chip_compatibility(const void *data, size_t size)
{
    if (data == NULL) return OTA_IMAGE_ERR_NULL_POINTER;
    if (size < sizeof(ota_image_header_t)) return OTA_IMAGE_ERR_INVALID_SIZE;

    const ota_image_header_t *hdr = (const ota_image_header_t *)data;

    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);

    /* Проверка модели чипа */
    if (chip_info.model != CHIP_ESP32S3) {
        ESP_LOGE(TAG, "Образ предназначен для чипа %u, текущий: ESP32-S3",
                 chip_info.model);
        return OTA_IMAGE_ERR_UNSUPPORTED_CHIP;
    }

    /* Проверка ревизии чипа */
    if (chip_info.revision < hdr->min_chip_rev ||
        chip_info.revision > hdr->max_chip_rev) {
        ESP_LOGE(TAG, "Ревизия чипа %u не в диапазоне [%u, %u]",
                 chip_info.revision, hdr->min_chip_rev, hdr->max_chip_rev);
        return OTA_IMAGE_ERR_UNSUPPORTED_REV;
    }

    ESP_LOGI(TAG, "Чип совместим: ESP32-S3 ревизия %u", chip_info.revision);
    return OTA_IMAGE_OK;
}

/* ============================================================================
 * ota_image_validate_full
 * ============================================================================ */

ota_image_err_t ota_image_validate_full(const void *data, size_t size,
                                         size_t partition_size)
{
    if (data == NULL) return OTA_IMAGE_ERR_NULL_POINTER;

    /* 1. Проверка заголовка */
    ota_image_err_t err = ota_image_validate_header(data, size);
    if (err != OTA_IMAGE_OK) return err;

    const ota_image_header_t *hdr = (const ota_image_header_t *)data;

    /* 2. Проверка что образ помещается в раздел */
    if (hdr->image_size > partition_size) {
        ESP_LOGE(TAG, "Образ %u байт не помещается в раздел %u байт",
                 hdr->image_size, (uint32_t)partition_size);
        return OTA_IMAGE_ERR_TOO_LARGE;
    }

    /* 3. Проверка CRC32 всего образа */
    uint32_t computed_crc = crc32_compute(data, hdr->image_size, 0);
    if (computed_crc != hdr->image_crc32) {
        ESP_LOGE(TAG, "CRC32 не совпадает: вычислен 0x%08X, в образе 0x%08X",
                 computed_crc, hdr->image_crc32);
        return OTA_IMAGE_ERR_INVALID_CRC;
    }

    /* 4. Проверка совместимости с чипом */
    err = ota_image_check_chip_compatibility(data, size);
    if (err != OTA_IMAGE_OK) return err;

    ESP_LOGI(TAG, "Образ прошивки прошел полную валидацию: %u байт, CRC32 0x%08X",
             hdr->image_size, hdr->image_crc32);
    return OTA_IMAGE_OK;
}