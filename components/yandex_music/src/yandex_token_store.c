#include "yandex_token_store.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "nvs_flash.h"

static const char *TAG = "yandex_token_store";

/* Ключи NVS для хранения токена и device_id. */
#define YANDEX_NVS_NAMESPACE "yandex_music"
#define YANDEX_NVS_KEY_TOKEN "auth_token"
#define YANDEX_NVS_KEY_DEVICE_ID "device_id"

static bool s_store_initialized = false;

/* ============================================================================
 * Валидация
 * ============================================================================ */

bool yandex_token_is_valid(const char *token)
{
    if (token == NULL) return false;
    size_t len = strlen(token);
    return len > 0U && len <= YANDEX_AUTH_TOKEN_MAX;
}

bool yandex_token_device_id_is_valid(const char *device_id)
{
    if (device_id == NULL) return false;
    size_t len = strlen(device_id);
    return len > 0U && len <= YANDEX_AUTH_DEVICE_ID_MAX;
}

/* ============================================================================
 * Генерация device_id
 * ============================================================================ */

void yandex_token_generate_device_id(char *device_id, size_t capacity,
                                     uint32_t (*next_random)(void))
{
    if (device_id == NULL || capacity == 0 || next_random == NULL) return;

    /* Формат: "jradio_" + 8 hex символов = 14 символов + '\0' = 15, укладываемся
       в YANDEX_AUTH_DEVICE_ID_MAX = 15. */
    static const char hex_chars[] = "0123456789abcdef";
    size_t n = capacity < YANDEX_AUTH_DEVICE_ID_MAX ? capacity - 1U
                                                    : YANDEX_AUTH_DEVICE_ID_MAX - 1U;

    const char prefix[] = "jradio_";
    size_t prefix_len = sizeof(prefix) - 1;
    if (prefix_len > n) prefix_len = n;

    memcpy(device_id, prefix, prefix_len);
    size_t remaining = n - prefix_len;

    for (size_t i = 0; i < remaining; i++) {
        uint32_t rnd = next_random();
        device_id[prefix_len + i] = hex_chars[rnd % 16];
    }
    device_id[n] = '\0';
}

/* ============================================================================
 * NVS хранение
 * ============================================================================ */

esp_err_t yandex_token_store_init(void)
{
    if (s_store_initialized) return ESP_OK;

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ret = nvs_flash_erase();
        if (ret != ESP_OK) return ret;
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать NVS: %s", esp_err_to_name(ret));
        return ret;
    }

    s_store_initialized = true;
    return ESP_OK;
}

esp_err_t yandex_token_store_load(yandex_token_t *token)
{
    if (token == NULL) return ESP_ERR_INVALID_ARG;
    if (!s_store_initialized) return ESP_ERR_INVALID_STATE;

    nvs_handle_t nvs;
    esp_err_t ret = nvs_open(YANDEX_NVS_NAMESPACE, NVS_READONLY, &nvs);
    if (ret != ESP_OK) {
        /* NVS раздел может не существовать ещё — не ошибка. */
        token->token[0] = '\0';
        token->device_id[0] = '\0';
        return ESP_OK;
    }

    size_t token_len = sizeof(token->token);
    ret = nvs_get_str(nvs, YANDEX_NVS_KEY_TOKEN, token->token, &token_len);
    if (ret != ESP_OK) {
        token->token[0] = '\0';
    }

    size_t device_id_len = sizeof(token->device_id);
    ret = nvs_get_str(nvs, YANDEX_NVS_KEY_DEVICE_ID, token->device_id, &device_id_len);
    if (ret != ESP_OK) {
        token->device_id[0] = '\0';
    }

    nvs_close(nvs);
    return ESP_OK;
}

esp_err_t yandex_token_store_save(const yandex_token_t *token)
{
    if (token == NULL) return ESP_ERR_INVALID_ARG;
    if (!s_store_initialized) return ESP_ERR_INVALID_STATE;

    nvs_handle_t nvs;
    esp_err_t ret = nvs_open(YANDEX_NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось открыть NVS для записи: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = nvs_set_str(nvs, YANDEX_NVS_KEY_TOKEN, token->token);
    if (ret != ESP_OK) {
        nvs_close(nvs);
        return ret;
    }

    ret = nvs_set_str(nvs, YANDEX_NVS_KEY_DEVICE_ID, token->device_id);
    if (ret != ESP_OK) {
        nvs_close(nvs);
        return ret;
    }

    ret = nvs_commit(nvs);
    nvs_close(nvs);
    return ret;
}

esp_err_t yandex_token_store_clear(void)
{
    if (!s_store_initialized) return ESP_ERR_INVALID_STATE;

    nvs_handle_t nvs;
    esp_err_t ret = nvs_open(YANDEX_NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (ret != ESP_OK) return ret;

    nvs_erase_key(nvs, YANDEX_NVS_KEY_TOKEN);
    nvs_erase_key(nvs, YANDEX_NVS_KEY_DEVICE_ID);
    ret = nvs_commit(nvs);
    nvs_close(nvs);
    return ret;
}