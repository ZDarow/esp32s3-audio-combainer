#include "ota_update.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"

static const char *TAG = "ota_update";

static ota_info_t s_ota_info;
static esp_ota_handle_t s_ota_handle = 0;
static bool s_ota_initialized = false;

/* ============================================================================
 * Внутренние хелперы
 * ============================================================================ */

/* Получить активный слот из otadata. */
static int ota_get_active_slot(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (running == NULL) return -1;

    /* factory эквивалентен ota_0 для начальной прошивки */
    if (strcmp(running->label, "ota_0") == 0 || strcmp(running->label, "factory") == 0) return 0;
    if (strcmp(running->label, "ota_1") == 0) return 1;
    return -1;
}

/* Получить неактивный слот для записи. */
static int ota_get_target_slot(int active_slot)
{
    return (active_slot == 0) ? 1 : 0;
}

/* Получить partition по номеру слота. */
static const esp_partition_t *ota_get_partition(int slot)
{
    if (slot == 0) {
        /* Сначала пробуем ota_0, потом factory (начальная прошивка) */
        const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
        if (p != NULL) return p;
        return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    }
    if (slot == 1) return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL);
    return NULL;
}

/* ============================================================================
 * Публичный API
 * ============================================================================ */

esp_err_t ota_update_init(void)
{
    if (s_ota_initialized) return ESP_OK;

    memset(&s_ota_info, 0, sizeof(s_ota_info));
    s_ota_info.state = OTA_STATE_IDLE;
    s_ota_info.active_slot = ota_get_active_slot();
    s_ota_info.target_slot = -1;
    s_ota_info.bytes_received = 0;
    s_ota_info.image_size = 0;
    s_ota_info.last_error = OTA_OK;

    if (s_ota_info.active_slot < 0) {
        ESP_LOGE(TAG, "Не удалось определить активный слот OTA");
        return ESP_ERR_INVALID_STATE;
    }

    s_ota_initialized = true;
    ESP_LOGI(TAG, "OTA инициализирован, активный слот: ota_%d", s_ota_info.active_slot);
    return ESP_OK;
}

esp_err_t ota_update_begin(uint32_t image_size)
{
    if (!s_ota_initialized) return ESP_ERR_INVALID_STATE;
    if (s_ota_info.state != OTA_STATE_IDLE) return ESP_ERR_INVALID_STATE;

    int target = ota_get_target_slot(s_ota_info.active_slot);
    const esp_partition_t *partition = ota_get_partition(target);
    if (partition == NULL) {
        ESP_LOGE(TAG, "Не удалось найти раздел ota_%d", target);
        s_ota_info.state = OTA_STATE_FAILED;
        s_ota_info.last_error = OTA_ERR_FLASH;
        return ESP_ERR_NOT_FOUND;
    }

    esp_err_t ret = esp_ota_begin(partition, OTA_SIZE_UNKNOWN, &s_ota_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось начать OTA запись: %s", esp_err_to_name(ret));
        s_ota_info.state = OTA_STATE_FAILED;
        s_ota_info.last_error = OTA_ERR_FLASH;
        return ret;
    }

    s_ota_info.state = OTA_STATE_RECEIVING;
    s_ota_info.target_slot = target;
    s_ota_info.image_size = image_size;
    s_ota_info.bytes_received = 0;
    s_ota_info.last_error = OTA_OK;

    ESP_LOGI(TAG, "OTA begun, target slot: ota_%d, image size: %u bytes",
             target, image_size);
    return ESP_OK;
}

esp_err_t ota_update_write(uint32_t offset, const void *data, size_t len)
{
    if (!s_ota_initialized) return ESP_ERR_INVALID_STATE;
    if (s_ota_info.state != OTA_STATE_RECEIVING) return ESP_ERR_INVALID_STATE;
    if (data == NULL || len == 0) return ESP_ERR_INVALID_ARG;

    esp_err_t ret = esp_ota_write(s_ota_handle, data, len);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Ошибка записи OTA: %s", esp_err_to_name(ret));
        s_ota_info.state = OTA_STATE_FAILED;
        s_ota_info.last_error = OTA_ERR_FLASH;
        return ret;
    }

    s_ota_info.bytes_received += len;
    ESP_LOGD(TAG, "OTA записано %u из %u байт", s_ota_info.bytes_received, s_ota_info.image_size);
    return ESP_OK;
}

esp_err_t ota_update_finish(void)
{
    if (!s_ota_initialized) return ESP_ERR_INVALID_STATE;
    if (s_ota_info.state != OTA_STATE_RECEIVING) return ESP_ERR_INVALID_STATE;

    esp_err_t ret = esp_ota_end(s_ota_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Ошибка завершения OTA: %s", esp_err_to_name(ret));
        s_ota_info.state = OTA_STATE_FAILED;
        s_ota_info.last_error = OTA_ERR_FLASH;
        return ret;
    }

    ret = esp_ota_set_boot_partition(esp_partition_find_first(
        ESP_PARTITION_TYPE_APP,
        (s_ota_info.target_slot == 0) ? ESP_PARTITION_SUBTYPE_APP_OTA_0 :
                                       ESP_PARTITION_SUBTYPE_APP_OTA_1,
        NULL));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось установить загрузочный раздел: %s", esp_err_to_name(ret));
        s_ota_info.state = OTA_STATE_FAILED;
        s_ota_info.last_error = OTA_ERR_FLASH;
        return ret;
    }

    s_ota_info.state = OTA_STATE_CONFIRM;
    s_ota_info.last_error = OTA_OK;

    ESP_LOGI(TAG, "OTA запись завершена, ожидание подтверждения");
    return ESP_OK;
}

esp_err_t ota_update_confirm_after_boot(void)
{
    if (!s_ota_initialized) return ESP_ERR_INVALID_STATE;

    /* Проверяем, является ли текущая прошивка новой (только что загруженной) */
    if (s_ota_info.state == OTA_STATE_CONFIRM) {
        esp_err_t ret = esp_ota_mark_app_valid_cancel_rollback();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Не удалось подтвердить прошивку: %s", esp_err_to_name(ret));
            return ret;
        }
        s_ota_info.state = OTA_STATE_CONFIRMED;
        s_ota_info.last_error = OTA_OK;
        ESP_LOGI(TAG, "Прошивка подтверждена, откат отменён");
        return ESP_OK;
    }

    /* Если не в состоянии CONFIRM — просто проверяем текущий слот */
    s_ota_info.active_slot = ota_get_active_slot();
    return ESP_OK;
}

esp_err_t ota_update_rollback(void)
{
    if (!s_ota_initialized) return ESP_ERR_INVALID_STATE;

    esp_err_t ret = esp_ota_mark_app_invalid_rollback_and_reboot();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось выполнить откат: %s", esp_err_to_name(ret));
        return ret;
    }

    /* esp_ota_mark_app_invalid_rollback_and_reboot() перезагружает устройство,
       поэтомуここ не erreichten. */
    return ESP_OK;
}

ota_info_t ota_update_get_info(void)
{
    return s_ota_info;
}

bool ota_update_is_in_progress(void)
{
    return s_ota_initialized &&
           (s_ota_info.state == OTA_STATE_RECEIVING ||
            s_ota_info.state == OTA_STATE_CONFIRM);
}