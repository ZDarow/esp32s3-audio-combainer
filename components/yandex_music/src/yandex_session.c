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
        .timeout_ms = 10000,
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

    char response[1024];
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

    /* TODO: распарсить ответ и извлечь session_id, tracks_remaining */
    /* Для MVP создаём сессию без реального парсинга — ответ содержит
       JSON с данными ротора, который нужно распарсить через yandex_auth_json.c */

    s_state = YANDEX_SESSION_READY;
    s_tracks_remaining = -1; /* неизвестно до первого запроса треков */
    snprintf(s_session_id, sizeof(s_session_id), "session-%lu",
             (unsigned long)esp_log_timestamp());

    ESP_LOGI(TAG, "Сессия создана: %s", s_session_id);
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

    char response[1024];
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

    /* TODO: распарсить JSON ответа, извлечь URL трека, название, исполнителя, альбом */
    /* Для MVP возвращаем заглушку — реальный парсинг требует добавления
       полноценного JSON парсера в yandex_auth_json.c или отдельного модуля */

    s_state = YANDEX_SESSION_EXHAUSTED;
    return false;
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