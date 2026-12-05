/*
 * SPDX-FileCopyrightText: 2026 Kilo Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Яндекс.Музыка — ротор сессий.
 * Реализация session/new, session/tracks, session/feedback.
 */

#include "yandex_session.h"
#include "yandex_auth.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

static const char *TAG = "yandex_session";

/* Конечные точки API Яндекс.Музыки. */
#define YANDEX_API_SESSION_NEW   "https://api.music.yandex.net/handlers/main.jsx"
#define YANDEX_API_SESSION_TRACKS "https://api.music.yandex.net/handlers/track.jsx"
#define YANDEX_API_SESSION_FEEDBACK "https://api.music.yandex.net/handlers/track.jsx"

static yandex_session_state_t s_state = YANDEX_SESSION_IDLE;
static yandex_session_error_t s_error = YANDEX_SESSION_ERROR_NONE;
static int s_tracks_remaining = -1;
static char s_session_id[64] = {0};

/* ----------------------------------------------------------------
 * Внутренние HTTP helpers
 * ---------------------------------------------------------------- */

static esp_err_t http_post_json(const char *url, const char *json_body,
                                char *response_buf, size_t response_size,
                                int *out_status_code)
{
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");

    char token[YANDEX_AUTH_TOKEN_MAX + 1];
    if (yandex_auth_copy_token(token, sizeof(token))) {
        char auth_header[YANDEX_AUTH_TOKEN_MAX + 32];
        snprintf(auth_header, sizeof(auth_header), "OAuth %s", token);
        esp_http_client_set_header(client, "Authorization", auth_header);
    } else {
        esp_http_client_cleanup(client);
        return ESP_ERR_INVALID_STATE;
    }

    esp_http_client_set_post_field(client, json_body, strlen(json_body));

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
 * Упрощённый парсинг JSON ответов сессии
 * ---------------------------------------------------------------- */

/* Найти строку по ключу в JSON объекте (упрощённый вариант). */
static bool json_find_string(const char *json, const char *key,
                             char *out, size_t out_size)
{
    if (json == NULL || key == NULL || out == NULL || out_size == 0) return false;

    size_t key_len = strlen(key);
    const char *p = json;

    while (*p) {
        if (*p == '"' && strncmp(p + 1, key, key_len) == 0 && p[key_len + 1] == '"') {
            p += key_len + 3; /* пропускаем "key": */
            while (*p && (*p == ' ' || *p == ':')) p++;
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

/* Наvenir число по ключу в JSON. */
static bool json_find_uint(const char *json, const char *key, uint32_t *out)
{
    if (json == NULL || key == NULL || out == NULL) return false;

    size_t key_len = strlen(key);
    const char *p = json;

    while (*p) {
        if (*p == '"' && strncmp(p + 1, key, key_len) == 0 && p[key_len + 1] == '"') {
            p += key_len + 3;
            while (*p && (*p == ' ' || *p == ':')) p++;
            if (*p >= '0' && *p <= '9') {
                uint32_t val = 0;
                while (*p >= '0' && *p <= '9') {
                    val = val * 10U + (uint32_t)(*p - '0');
                    p++;
                }
                *out = val;
                return true;
            }
        }
        p++;
    }
    return false;
}

/* ----------------------------------------------------------------
 * session/new — создание сессии ротора
 * ---------------------------------------------------------------- */

bool yandex_session_create(void)
{
    if (!yandex_auth_is_authorized()) {
        s_state = YANDEX_SESSION_FAILED;
        s_error = YANDEX_SESSION_ERROR_AUTH;
        return false;
    }

    s_state = YANDEX_SESSION_CREATING;

    /* Тело запроса для создания сессии ротора */
    char json_body[256];
    snprintf(json_body, sizeof(json_body),
             "{\"type\":\"radio\",\"station\":\"default\",\"lang\":\"ru\"}");

    char response[2048];
    int status_code;
    esp_err_t ret = http_post_json(YANDEX_API_SESSION_NEW, json_body,
                                   response, sizeof(response), &status_code);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось создать сессию: %s", esp_err_to_name(ret));
        s_state = YANDEX_SESSION_FAILED;
        s_error = YANDEX_SESSION_ERROR_NETWORK;
        return false;
    }

    if (status_code == 401 || status_code == 403) {
        ESP_LOGE(TAG, "Токен недействителен (HTTP %d)", status_code);
        s_state = YANDEX_SESSION_FAILED;
        s_error = YANDEX_SESSION_ERROR_AUTH;
        return false;
    }

    /* Парсим session_id из ответа */
    char session_id[64] = {0};
    if (json_find_string(response, "id", session_id, sizeof(session_id))) {
        strncpy(s_session_id, session_id, sizeof(s_session_id) - 1);
        s_session_id[sizeof(s_session_id) - 1] = '\0';
        ESP_LOGI(TAG, "Сессия создана: %s", s_session_id);
    } else {
        /* Fallback: генерируем локальный ID */
        snprintf(s_session_id, sizeof(s_session_id), "session-%lu",
                 (unsigned long)esp_log_timestamp());
        ESP_LOGW(TAG, "Не удалось распарсить session_id, используем локальный: %s", s_session_id);
    }

    /* Парсим tracks_remaining */
    uint32_t remaining = 0;
    if (json_find_uint(response, "tracks_remaining", &remaining)) {
        s_tracks_remaining = (int)remaining;
    } else {
        s_tracks_remaining = -1;
    }

    s_state = YANDEX_SESSION_READY;
    ESP_LOGI(TAG, "Сессия готова, треков осталось: %d", s_tracks_remaining);
    return true;
}

/* ----------------------------------------------------------------
 * session/tracks — получение следующего трека
 * ---------------------------------------------------------------- */

bool yandex_session_next_track(yandex_session_track_t *track)
{
    if (track == NULL) return false;
    if (s_state != YANDEX_SESSION_READY) return false;

    char json_body[256];
    snprintf(json_body, sizeof(json_body),
             "{\"session_id\":\"%s\",\"type\":\"radio\"}", s_session_id);

    char response[2048];
    int status_code;
    esp_err_t ret = http_post_json(YANDEX_API_SESSION_TRACKS, json_body,
                                   response, sizeof(response), &status_code);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось получить трек: %s", esp_err_to_name(ret));
        s_state = YANDEX_SESSION_FAILED;
        s_error = YANDEX_SESSION_ERROR_NETWORK;
        return false;
    }

    if (status_code == 401 || status_code == 403) {
        s_state = YANDEX_SESSION_FAILED;
        s_error = YANDEX_SESSION_ERROR_AUTH;
        return false;
    }

    /* Парсим URL трека */
    char track_url[YANDEX_SESSION_TRACK_URL_MAX + 1] = {0};
    if (!json_find_string(response, "url", track_url, sizeof(track_url))) {
        /* Пробуем downloadInfoUrl как альтернативу */
        if (!json_find_string(response, "downloadInfoUrl", track_url, sizeof(track_url))) {
            ESP_LOGW(TAG, "Не найден URL трека в ответе");
            s_state = YANDEX_SESSION_EXHAUSTED;
            return false;
        }
    }

    /* Парсим метаданные трека */
    char title[YANDEX_SESSION_TRACK_TITLE_MAX + 1] = {0};
    char artist[YANDEX_SESSION_TRACK_ARTIST_MAX + 1] = {0};
    char album[YANDEX_SESSION_TRACK_ALBUM_MAX + 1] = {0};
    char track_id[YANDEX_SESSION_TRACK_ID_MAX + 1] = {0};

    json_find_string(response, "title", title, sizeof(title));
    json_find_string(response, "artist", artist, sizeof(artist));
    json_find_string(response, "album", album, sizeof(album));
    json_find_string(response, "id", track_id, sizeof(track_id));

    /* Заполняем структуру трека */
    strncpy(track->url, track_url, sizeof(track->url) - 1);
    track->url[sizeof(track->url) - 1] = '\0';

    strncpy(track->title, title, sizeof(track->title) - 1);
    track->title[sizeof(track->title) - 1] = '\0';

    strncpy(track->artist, artist, sizeof(track->artist) - 1);
    track->artist[sizeof(track->artist) - 1] = '\0';

    strncpy(track->album, album, sizeof(track->album) - 1);
    track->album[sizeof(track->album) - 1] = '\0';

    strncpy(track->track_id, track_id, sizeof(track->track_id) - 1);
    track->track_id[sizeof(track->track_id) - 1] = '\0';

    /* Уменьшаем счётчик треков */
    if (s_tracks_remaining > 0) {
        s_tracks_remaining--;
    }

    ESP_LOGI(TAG, "Трек получен: %s - %s (URL: %.64s...)",
             track->artist, track->title, track->url);

    return true;
}

/* ----------------------------------------------------------------
 * session/feedback — оценка трека
 * ---------------------------------------------------------------- */

bool yandex_session_feedback(const char *track_id, bool liked)
{
    if (track_id == NULL) return false;
    if (s_state != YANDEX_SESSION_READY && s_state != YANDEX_SESSION_EXHAUSTED) {
        return false;
    }

    char json_body[256];
    snprintf(json_body, sizeof(json_body),
             "{\"track_id\":\"%s\",\"action\":\"%s\"}",
             track_id, liked ? "like" : "dislike");

    char response[256];
    int status_code;
    esp_err_t ret = http_post_json(YANDEX_API_SESSION_FEEDBACK, json_body,
                                   response, sizeof(response), &status_code);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось отправить feedback: %s", esp_err_to_name(ret));
        return false;
    }

    return status_code == 200;
}

/* ----------------------------------------------------------------
 * Статус и управление
 * ---------------------------------------------------------------- */

yandex_session_status_t yandex_session_get_status(void)
{
    yandex_session_status_t status;
    status.state = s_state;
    status.error = s_error;
    status.tracks_remaining = s_tracks_remaining;
    return status;
}

bool yandex_session_is_active(void)
{
    return s_state == YANDEX_SESSION_READY || s_state == YANDEX_SESSION_CREATING;
}

void yandex_session_stop(void)
{
    s_state = YANDEX_SESSION_IDLE;
    s_error = YANDEX_SESSION_ERROR_NONE;
    s_tracks_remaining = -1;
    s_session_id[0] = '\0';
}
