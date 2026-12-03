#include "ota_tar.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"

static const char *TAG = "ota_tar";

/* ============================================================================
 * ota_tar_parse_size — преобразовать octal-строку из tar-заголовка в число.
 * ============================================================================ */

uint32_t ota_tar_parse_size(const char *size_field)
{
    if (size_field == NULL) return 0;

    uint32_t size = 0;
    for (int i = 0; i < 11 && size_field[i]; i++) {
        if (size_field[i] >= '0' && size_field[i] <= '7') {
            size = size * 8u + (uint32_t)(size_field[i] - '0');
        } else if (size_field[i] == ' ' || size_field[i] == '\0') {
            break;
        } else {
            break;
        }
    }
    return size;
}

/* ============================================================================
 * ota_tar_is_dir — проверить, является ли запись директорией.
 * ============================================================================ */

bool ota_tar_is_dir(char typeflag)
{
    return typeflag == OTA_TAR_TYPE_DIR || typeflag == '\0';
}

/* ============================================================================
 * ota_tar_parse — распарсить tar-архив из буфера.
 * ============================================================================ */

ota_tar_err_t ota_tar_parse(const uint8_t *data, size_t size,
                            ota_tar_file_callback_t callback, void *user_ctx)
{
    if (data == NULL || callback == NULL) return OTA_TAR_ERR_INVALID_ARG;

    size_t offset = 0;
    int empty_records = 0;

    while (offset + OTA_TAR_HEADER_SIZE <= size) {
        const ota_tar_header_t *hdr = (const ota_tar_header_t *)(data + offset);

        /* Проверка на конец архива (две подряд идущие пустые записи) */
        bool is_empty = true;
        for (int i = 0; i < OTA_TAR_HEADER_SIZE; i++) {
            if (data[offset + i] != 0) {
                is_empty = false;
                break;
            }
        }

        if (is_empty) {
            empty_records++;
            if (empty_records >= 2) {
                return OTA_TAR_ERR_END_OF_ARCHIVE;
            }
            offset += OTA_TAR_HEADER_SIZE;
            continue;
        }
        empty_records = 0;

        /* Проверка магической строки "ustar" */
        if (memcmp(hdr->magic, "ustar", 5) != 0 &&
            memcmp(hdr->magic, "ustar\0", 6) != 0) {
            ESP_LOGW(TAG, "Неверная магическая строка tar: %.6s", hdr->magic);
            return OTA_TAR_ERR_INVALID_HEADER;
        }

        char typeflag = hdr->typeflag;
        uint32_t file_size = ota_tar_parse_size(hdr->size);

        /* Пропустить префикс если он есть */
        char full_name[256] = {0};
        if (hdr->prefix[0] != '\0') {
            int len = snprintf(full_name, sizeof(full_name), "%s/%s",
                               hdr->prefix, hdr->name);
            if (len < 0 || (size_t)len >= sizeof(full_name)) {
                return OTA_TAR_ERR_INVALID_HEADER;
            }
        } else {
            strncpy(full_name, hdr->name, sizeof(full_name) - 1);
        }

        /* Пропустить директории */
        if (ota_tar_is_dir(typeflag)) {
            offset += OTA_TAR_HEADER_SIZE;
            continue;
        }

        /* Только обычные файлы */
        if (typeflag != OTA_TAR_TYPE_REGULAR && typeflag != '\0') {
            ESP_LOGD(TAG, "Пропуск записи типа '%c': %s", typeflag, full_name);
            offset += OTA_TAR_HEADER_SIZE;
            /* Пропустить данные файла (выровненные до 512 байт) */
            size_t data_blocks = (file_size + OTA_TAR_BLOCK_SIZE - 1) /
                                 OTA_TAR_BLOCK_SIZE;
            offset += data_blocks * OTA_TAR_BLOCK_SIZE;
            continue;
        }

        /* Проверить, что данные файла помещаются в буфер */
        size_t data_offset = offset + OTA_TAR_HEADER_SIZE;
        if (data_offset + file_size > size) {
            ESP_LOGE(TAG, "Данные файла '%s' выходят за пределы буфера",
                     full_name);
            return OTA_TAR_ERR_READ_ERROR;
        }

        /* Вызвать callback для файла */
        const uint8_t *file_data = data + data_offset;
        bool continue_parsing = callback(full_name, file_size, file_data,
                                         user_ctx);
        if (!continue_parsing) {
            return OTA_TAR_OK; /* Callback запросил остановку */
        }

        /* Перейти к следующей записи (выровненная до 512 байт) */
        size_t data_blocks = (file_size + OTA_TAR_BLOCK_SIZE - 1) /
                             OTA_TAR_BLOCK_SIZE;
        offset = data_offset + data_blocks * OTA_TAR_BLOCK_SIZE;
    }

    return OTA_TAR_OK;
}