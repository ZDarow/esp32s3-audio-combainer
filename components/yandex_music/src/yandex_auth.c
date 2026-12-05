#include "yandex_auth.h"
#include "yandex_token_store.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "yandex_auth";

/* Конечные точки OAuth Яндекса. */
#define YANDEX_AUTH_DEVICE_CODE_URL "https://oauth.yandex.ru/device/code"
#define YANDEX_AUTH_TOKEN_URL       "https://oauth.yandex.ru/token"

/* Идентификатор клиента для jRadio (публичный, используется официальными клиентами). */
#define YANDEX_AUTH_CLIENT_ID "jradio_device"

static yandex_auth_flow_t s_flow;
static yandex_token_t s_token;
static bool s_initialized = false;

/* ----------------------------------------------------------------
 * Внутренние вспомогательные функции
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

static void flow_reset(yandex_auth_flow_t *flow)
{
    if (flow == NULL) return;
    flow->state = YANDEX_AUTH_IDLE;
    flow->issued_ms = 0;
    flow->last_poll_ms = 0;
    flow->interval_ms = YANDEX_AUTH_INTERVAL_DEFAULT_S * 1000U;
    flow->lifetime_ms = YANDEX_AUTH_LIFETIME_DEFAULT_S * 1000U;
    flow->poll_in_flight = false;
    flow->device_code[0] = '\0';
    flow->user_code[0] = '\0';
    flow->verification_url[0] = '\0';
}

/* ----------------------------------------------------------------
 * Публичный API
 * ---------------------------------------------------------------- */

esp_err_t yandex_auth_init(void)
{
    if (s_initialized) return ESP_OK;

    esp_err_t ret = yandex_token_store_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать хранилище токенов: %s",
                 esp_err_to_name(ret));
        return ret;
    }

    ret = yandex_token_store_load(&s_token);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Не удалось загрузить токен, начинаем без авторизации");
        s_token.token[0] = '\0';
        s_token.device_id[0] = '\0';
    }

    flow_reset(&s_flow);
    s_initialized = true;

    ESP_LOGI(TAG, "Yandex Auth инициализирован, авторизован: %s",
             yandex_auth_is_authorized() ? "да" : "нет");
    return ESP_OK;
}

esp_err_t yandex_auth_begin(void)
{
    if (!s_initialized) return ESP_ERR_INVALID_STATE;
    if (yandex_auth_is_authorized()) return ESP_OK; /* уже авторизованы */
    if (s_flow.state == YANDEX_AUTH_REQUESTING || s_flow.state == YANDEX_AUTH_WAITING) {
        return ESP_OK; /* уже идёт попытка */
    }

    flow_reset(&s_flow);

    /* Шаг 1: Запрашиваем device_code у сервера. */
    char json_body[128];
    snprintf(json_body, sizeof(json_body),
             "{\"client_id\":\"%s\"}", YANDEX_AUTH_CLIENT_ID);

    char response[512];
    int status_code;
    esp_err_t ret = http_post_json(YANDEX_AUTH_DEVICE_CODE_URL, json_body,
                                   response, sizeof(response), &status_code);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось запросить device_code: %s", esp_err_to_name(ret));
        s_flow.state = YANDEX_AUTH_FAILED;
        s_flow.error = YANDEX_AUTH_ERROR_NETWORK;
        return ret;
    }

    yandex_auth_device_code_t device_code;
    if (!yandex_auth_parse_device_code(response, &device_code)) {
        ESP_LOGE(TAG, "Не удалось распарсить ответ device_code");
        s_flow.state = YANDEX_AUTH_FAILED;
        s_flow.error = YANDEX_AUTH_ERROR_SERVER;
        return ESP_FAIL;
    }

    /* Заполняем состояние потока. */
    strncpy(s_flow.device_code, device_code.device_code, sizeof(s_flow.device_code) - 1);
    strncpy(s_flow.user_code, device_code.user_code, sizeof(s_flow.user_code) - 1);
    strncpy(s_flow.verification_url, device_code.verification_url,
            sizeof(s_flow.verification_url) - 1);
    s_flow.issued_ms = esp_log_timestamp(); /* упрощённо, в реальности нужно монотонное время */
    s_flow.last_poll_ms = s_flow.issued_ms;
    s_flow.interval_ms = yandex_auth_flow_clamp_interval(device_code.interval_s);
    s_flow.lifetime_ms = yandex_auth_flow_clamp_lifetime(device_code.expires_in_s);
    s_flow.state = YANDEX_AUTH_REQUESTING;
    s_flow.poll_in_flight = false;

    ESP_LOGI(TAG, "Device code получен: user_code=%s, url=%s, interval=%dс, lifetime=%dс",
             s_flow.user_code, s_flow.verification_url,
             s_flow.interval_ms / 1000, s_flow.lifetime_ms / 1000);

    return ESP_OK;
}

esp_err_t yandex_auth_cancel(void)
{
    if (!s_initialized) return ESP_ERR_INVALID_STATE;
    flow_reset(&s_flow);
    ESP_LOGI(TAG, "Авторизация отменена пользователем");
    return ESP_OK;
}

esp_err_t yandex_auth_forget(void)
{
    if (!s_initialized) return ESP_ERR_INVALID_STATE;
    esp_err_t ret = yandex_token_store_clear();
    if (ret == ESP_OK) {
        s_token.token[0] = '\0';
        s_token.device_id[0] = '\0';
        ESP_LOGI(TAG, "Токен очищен");
    }
    return ret;
}

yandex_auth_status_t yandex_auth_get_status(void)
{
    yandex_auth_status_t status;
    status.state = s_flow.state;
    status.error = s_flow.error;
    status.seconds_left = yandex_auth_flow_seconds_left(&s_flow, esp_log_timestamp());
    strncpy(status.user_code, s_flow.user_code, sizeof(status.user_code) - 1);
    status.user_code[sizeof(status.user_code) - 1] = '\0';
    strncpy(status.verification_url, s_flow.verification_url,
            sizeof(status.verification_url) - 1);
    status.verification_url[sizeof(status.verification_url) - 1] = '\0';
    return status;
}

bool yandex_auth_is_authorized(void)
{
    return s_initialized && s_token.token[0] != '\0';
}

bool yandex_auth_copy_token(char *token, size_t token_size)
{
    if (!s_initialized || !token || token_size == 0) return false;
    if (s_token.token[0] == '\0') return false;
    strncpy(token, s_token.token, token_size - 1);
    token[token_size - 1] = '\0';
    return true;
}

/* ----------------------------------------------------------------
 * Фоновая задача опроса токена
 * ---------------------------------------------------------------- */

static void auth_poll_task(void *pvParameters)
{
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));

        if (!s_initialized) continue;
        if (s_flow.state != YANDEX_AUTH_WAITING) continue;
        if (s_flow.poll_in_flight) continue;

        uint32_t now_ms = esp_log_timestamp();
        yandex_auth_action_t action = yandex_auth_flow_next(&s_flow, now_ms);

        if (action == YANDEX_AUTH_ACTION_WAIT) continue;
        if (action == YANDEX_AUTH_ACTION_EXPIRE) {
            ESP_LOGW(TAG, "Код авторизации истёк");
            s_flow.state = YANDEX_AUTH_FAILED;
            s_flow.error = YANDEX_AUTH_ERROR_TIMEOUT;
            continue;
        }
        if (action != YANDEX_AUTH_ACTION_POLL_TOKEN) continue;

        /* Шаг 3: Опрашиваем токен. */
        char json_body[256];
        snprintf(json_body, sizeof(json_body),
                 "{\"client_id\":\"%s\",\"device_code\":\"%s\"}",
                 YANDEX_AUTH_CLIENT_ID, s_flow.device_code);

        char response[512];
        int status_code;
        s_flow.poll_in_flight = true;
        esp_err_t ret = http_post_json(YANDEX_AUTH_TOKEN_URL, json_body,
                                       response, sizeof(response), &status_code);

        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Ошибка опроса токена: %s", esp_err_to_name(ret));
            s_flow.poll_in_flight = false;
            s_flow.last_poll_ms = now_ms;
            continue;
        }

        char token[YANDEX_AUTH_TOKEN_MAX + 1];
        yandex_auth_token_result_t result = yandex_auth_parse_token(response, token,
                                                                    sizeof(token));

        switch (result) {
            case YANDEX_AUTH_TOKEN_OK:
                ESP_LOGI(TAG, "Токен получен успешно");
                strncpy(s_token.token, token, sizeof(s_token.token) - 1);
                s_token.token[sizeof(s_token.token) - 1] = '\0';
                /* Генерируем стабильный device_id, если ещё нет. */
                if (s_token.device_id[0] == '\0') {
                    yandex_token_generate_device_id(s_token.device_id,
                                                    sizeof(s_token.device_id),
                                                    esp_random);
                }
                yandex_token_store_save(&s_token);
                s_flow.state = YANDEX_AUTH_AUTHORIZED;
                s_flow.poll_in_flight = false;
                break;

            case YANDEX_AUTH_TOKEN_PENDING:
                /* Пользователь ещё не подтвердил — продолжаем опрашивать. */
                s_flow.poll_in_flight = false;
                s_flow.last_poll_ms = now_ms;
                s_flow.interval_ms = yandex_auth_flow_backoff(s_flow.interval_ms);
                break;

            case YANDEX_AUTH_TOKEN_SLOW_DOWN:
                ESP_LOGW(TAG, "Сервер просит замедлить опрос");
                s_flow.poll_in_flight = false;
                s_flow.last_poll_ms = now_ms;
                s_flow.interval_ms = yandex_auth_flow_backoff(s_flow.interval_ms);
                break;

            case YANDEX_AUTH_TOKEN_DENIED:
                ESP_LOGW(TAG, "Пользователь отказал в авторизации");
                s_flow.state = YANDEX_AUTH_FAILED;
                s_flow.error = YANDEX_AUTH_ERROR_DENIED;
                s_flow.poll_in_flight = false;
                break;

            case YANDEX_AUTH_TOKEN_EXPIRED:
                ESP_LOGW(TAG, "Код истёк");
                s_flow.state = YANDEX_AUTH_FAILED;
                s_flow.error = YANDEX_AUTH_ERROR_TIMEOUT;
                s_flow.poll_in_flight = false;
                break;

            default:
                ESP_LOGE(TAG, "Неизвестный результат опроса токена: %d", (int)result);
                s_flow.poll_in_flight = false;
                s_flow.last_poll_ms = now_ms;
                break;
        }
    }
}

/* Запускать фоновую задачу опроса после успешного получения device_code. */
esp_err_t yandex_auth_start_poll_task(void)
{
    static TaskHandle_t s_poll_task = NULL;
    if (s_poll_task != NULL) return ESP_OK;

    if (xTaskCreate(auth_poll_task, "yandex_auth_poll", 4096, NULL, 5, &s_poll_task) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}