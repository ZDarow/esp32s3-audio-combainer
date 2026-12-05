/*
 * SPDX-FileCopyrightText: 2026 Kilo Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Модуль настроек — хранение пользовательских параметров в NVS.
 * Сохраняет: яркость, язык, таймер выключения, громкость.
 * Данные сохраняются между перезагрузками.
 */

#include <string.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "settings.h"

static const char *TAG = "settings";

/* Ключ NVS пространства имён */
#define SETTINGS_NVS_NAMESPACE "audio_settings"

/* Ключи отдельных параметров */
#define SETTINGS_KEY_BRIGHTNESS   "brightness"
#define SETTINGS_KEY_LANGUAGE     "language"
#define SETTINGS_KEY_SLEEP_TIMER  "sleep_timer"
#define SETTINGS_KEY_SLEEP_MINS   "sleep_minutes"
#define SETTINGS_KEY_VOLUME       "volume"

/* Текущие настройки в памяти */
static settings_t s_settings = {
    .brightness   = SETTINGS_DEFAULT_BRIGHTNESS,
    .language     = SETTINGS_DEFAULT_LANGUAGE,
    .sleep_timer  = SETTINGS_DEFAULT_SLEEP_TIMER,
    .sleep_minutes = SETTINGS_DEFAULT_SLEEP_MINS,
    .volume       = SETTINGS_DEFAULT_VOLUME,
};

static bool s_initialized = false;

/* ============================================================================
 * Внутренние функции
 * ============================================================================ */

/* Загрузить одно целое значение из NVS */
static esp_err_t settings_nvs_get_i32(nvs_handle handle, const char *key, int32_t *out)
{
    return nvs_get_i32(handle, key, out);
}

/* Сохранить одно целое значение в NVS */
static esp_err_t settings_nvs_set_i32(nvs_handle handle, const char *key, int32_t val)
{
    return nvs_set_i32(handle, key, val);
}

/* Загрузить булево значение из NVS (хранится как int32_t 0/1) */
static esp_err_t settings_nvs_get_bool(nvs_handle handle, const char *key, bool *out)
{
    int32_t val = 0;
    esp_err_t ret = settings_nvs_get_i32(handle, key, &val);
    if (ret == ESP_OK) {
        *out = (val != 0);
    }
    return ret;
}

/* Сохранить булево значение в NVS */
static esp_err_t settings_nvs_set_bool(nvs_handle handle, const char *key, bool val)
{
    return settings_nvs_set_i32(handle, key, val ? 1 : 0);
}

/* ============================================================================
 * Публичный API
 * ============================================================================ */

esp_err_t settings_init(void)
{
    esp_err_t ret;

    if (s_initialized) {
        return ESP_OK;
    }

    /* Инициализировать NVS */
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS требует форматирования, переформатирование...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать NVS: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Загрузить настройки */
    ret = settings_load(&s_settings);
    if (ret != ESP_OK) {
        /* Если не удалось загрузить — использовать значения по умолчанию */
        ESP_LOGW(TAG, "Не удалось загрузить настройки из NVS, используются значения по умолчанию");
        s_settings.brightness   = SETTINGS_DEFAULT_BRIGHTNESS;
        s_settings.language     = SETTINGS_DEFAULT_LANGUAGE;
        s_settings.sleep_timer  = SETTINGS_DEFAULT_SLEEP_TIMER;
        s_settings.sleep_minutes = SETTINGS_DEFAULT_SLEEP_MINS;
        s_settings.volume       = SETTINGS_DEFAULT_VOLUME;
        /* Попробуем сохранить значения по умолчанию */
        settings_save(&s_settings);
    }

    s_initialized = true;
    ESP_LOGI(TAG, "Настройки загружены: яркость=%d, язык=%d, сон=%s(%dмин), громкость=%d",
             s_settings.brightness, s_settings.language,
             s_settings.sleep_timer ? "вкл" : "выкл", s_settings.sleep_minutes,
             s_settings.volume);

    return ESP_OK;
}

esp_err_t settings_load(settings_t *settings)
{
    if (settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle handle;
    esp_err_t ret = nvs_open(SETTINGS_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Не удалось открыть NVS для чтения: %s", esp_err_to_name(ret));
        return ret;
    }

    int32_t val32;
    bool val_bool;

    ret = settings_nvs_get_i32(handle, SETTINGS_KEY_BRIGHTNESS, &val32);
    settings->brightness = (ret == ESP_OK) ? (int)val32 : SETTINGS_DEFAULT_BRIGHTNESS;

    ret = settings_nvs_get_i32(handle, SETTINGS_KEY_LANGUAGE, &val32);
    settings->language = (ret == ESP_OK) ? (int)val32 : SETTINGS_DEFAULT_LANGUAGE;

    ret = settings_nvs_get_bool(handle, SETTINGS_KEY_SLEEP_TIMER, &val_bool);
    settings->sleep_timer = (ret == ESP_OK) ? val_bool : SETTINGS_DEFAULT_SLEEP_TIMER;

    ret = settings_nvs_get_i32(handle, SETTINGS_KEY_SLEEP_MINS, &val32);
    settings->sleep_minutes = (ret == ESP_OK) ? (uint32_t)val32 : SETTINGS_DEFAULT_SLEEP_MINS;

    ret = settings_nvs_get_i32(handle, SETTINGS_KEY_VOLUME, &val32);
    settings->volume = (ret == ESP_OK) ? (int)val32 : SETTINGS_DEFAULT_VOLUME;

    nvs_close(handle);
    return ESP_OK;
}

esp_err_t settings_save(const settings_t *settings)
{
    if (settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle handle;
    esp_err_t ret = nvs_open(SETTINGS_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось открыть NVS для записи: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = settings_nvs_set_i32(handle, SETTINGS_KEY_BRIGHTNESS, settings->brightness);
    if (ret != ESP_OK) goto fail;

    ret = settings_nvs_set_i32(handle, SETTINGS_KEY_LANGUAGE, settings->language);
    if (ret != ESP_OK) goto fail;

    ret = settings_nvs_set_bool(handle, SETTINGS_KEY_SLEEP_TIMER, settings->sleep_timer);
    if (ret != ESP_OK) goto fail;

    ret = settings_nvs_set_i32(handle, SETTINGS_KEY_SLEEP_MINS, (int32_t)settings->sleep_minutes);
    if (ret != ESP_OK) goto fail;

    ret = settings_nvs_set_i32(handle, SETTINGS_KEY_VOLUME, settings->volume);
    if (ret != ESP_OK) goto fail;

    ret = nvs_commit(handle);
    if (ret != ESP_OK) goto fail;

    nvs_close(handle);
    ESP_LOGI(TAG, "Настройки сохранены: яркость=%d, язык=%d, сон=%s(%dмин), громкость=%d",
             settings->brightness, settings->language,
             settings->sleep_timer ? "вкл" : "выкл", settings->sleep_minutes,
             settings->volume);
    return ESP_OK;

fail:
    nvs_close(handle);
    ESP_LOGE(TAG, "Ошибка сохранения настроек: %s", esp_err_to_name(ret));
    return ret;
}

esp_err_t settings_get(settings_t *settings)
{
    if (settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    memcpy(settings, &s_settings, sizeof(settings_t));
    return ESP_OK;
}

esp_err_t settings_set(const settings_t *settings)
{
    if (settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Валидация */
    if (settings->brightness < 0 || settings->brightness > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    if (settings->volume < 0 || settings->volume > 100) {
        return ESP_ERR_INVALID_ARG;
    }

    memcpy(&s_settings, settings, sizeof(settings_t));
    return settings_save(settings);
}

esp_err_t settings_reset_to_defaults(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    s_settings.brightness   = SETTINGS_DEFAULT_BRIGHTNESS;
    s_settings.language     = SETTINGS_DEFAULT_LANGUAGE;
    s_settings.sleep_timer  = SETTINGS_DEFAULT_SLEEP_TIMER;
    s_settings.sleep_minutes = SETTINGS_DEFAULT_SLEEP_MINS;
    s_settings.volume       = SETTINGS_DEFAULT_VOLUME;

    return settings_save(&s_settings);
}
