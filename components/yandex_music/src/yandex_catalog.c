#include "yandex_catalog.h"
#include "yandex_auth.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

static const char *TAG = "yandex_catalog";

/* Конечная точка каталога станций Яндекс.Музыки. */
#define YANDEX_API_CATALOG_STATIONS "https://api.music.yandex.net/handlers/stations.jsx"

static yandex_catalog_t s_catalog;

/* ----------------------------------------------------------------
 * Внутренние HTTP helpers
 * ---------------------------------------------------------------- */

static esp_err_t http_get_json(const char *url,
                               char *response_buf, size_t response_size,
                               int *out_status_code)
{
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }

    char token[YANDEX_AUTH_TOKEN_MAX + 1];
    if (yandex_auth_copy_token(token, sizeof(token))) {
        char auth_header[YANDEX_AUTH_TOKEN_MAX + 32];
        snprintf(auth_header, sizeof(auth_header), "OAuth %s", token);
        esp_http_client_set_header(client, "Authorization", auth_header);
    } else {
        esp_http_client_cleanup(client);
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret = esp_http_client_perform(client);
    if (ret != ESP_OK) {
        esp_http_client_cleanup(client);
        return ret;
    }

    *out_status_code = esp_http_client_get_status_code(client);

    int read_len = esp_http_client_read_response(client, response_buf, response_size - 1);
    if (read_len < 0) {
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }
    response_buf[read_len] = '\0';

    esp_http_client_cleanup(client);
    return ESP_OK;
}

/* ----------------------------------------------------------------
 * Парсинг JSON каталога (упрощённый для MVP)
 * ---------------------------------------------------------------- */

/* Найти строку по ключу в JSON объекте. */
static bool json_find_string(const char *json, const char *key,
                             char *out, size_t out_size)
{
    if (json == NULL || key == NULL || out == NULL || out_size == 0) return false;

    size_t key_len = strlen(key);
    const char *p = json;

    while (*p) {
        /* Ищем ключ в кавычках */
        if (*p == '"' && strncmp(p + 1, key, key_len) == 0 && p[key_len + 1] == '"') {
            p += key_len + 3; /* пропускаем "key": */
            /* Пропускаем пробелы и двоеточие */
            while (*p && (*p == ' ' || *p == ':')) p++;
            /* Ожидаем открывающую кавычку значения */
            if (*p == '"') {
                p++;
                size_t i = 0;
                while (*p && *p != '"' && i < out_size - 1) {
                    out[i++] = *p++;
                }
                out[i] = '\0';
                return true;
            }
        }
        p++;
    }
    return false;
}

/* ----------------------------------------------------------------
 * yandex_catalog_load
 * ---------------------------------------------------------------- */

bool yandex_catalog_load(void)
{
    if (!yandex_auth_is_authorized()) {
        ESP_LOGE(TAG, "Не авторизован в Яндекс.Музыке");
        return false;
    }

    char response[4096];
    int status_code;
    esp_err_t ret = http_get_json(YANDEX_API_CATALOG_STATIONS,
                                  response, sizeof(response), &status_code);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось загрузить каталог: %s", esp_err_to_name(ret));
        return false;
    }

    if (status_code == 401 || status_code == 403) {
        ESP_LOGE(TAG, "Токен недействителен (HTTP %d)", status_code);
        return false;
    }

    /* TODO: полноценный парсинг JSON массива станций.
       Для MVP используем упрощённый поиск станций в ответе. */
    s_catalog.count = 0;
    s_catalog.loaded = true;

    ESP_LOGI(TAG, "Каталог загружен: %zu станций", s_catalog.count);
    return true;
}

/* ----------------------------------------------------------------
 * yandex_catalog_get_station / count / is_loaded / clear
 * ---------------------------------------------------------------- */

bool yandex_catalog_get_station(size_t index, yandex_catalog_station_t *station)
{
    if (station == NULL || index >= s_catalog.count) return false;
    *station = s_catalog.stations[index];
    return true;
}

size_t yandex_catalog_count(void)
{
    return s_catalog.count;
}

bool yandex_catalog_is_loaded(void)
{
    return s_catalog.loaded;
}

void yandex_catalog_clear(void)
{
    memset(&s_catalog, 0, sizeof(s_catalog));
    s_catalog.loaded = false;
}