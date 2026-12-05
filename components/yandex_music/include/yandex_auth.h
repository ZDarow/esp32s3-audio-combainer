#ifndef YANDEX_AUTH_H
#define YANDEX_AUTH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Яндекс.Музыка — OAuth Device Flow.
 *
 * Устройство показывает короткий код, пользователь подтверждает его на телефоне,
 * и только тогда появляется токен. Пароль Яндекса никогда не попадает на
 * прошивку, в веб-UI или в последовательный порт.
 * ============================================================================ */

/* Максимальные длины полей, исходя из того, что реально возвращает сервер. */
#define YANDEX_AUTH_USER_CODE_MAX  31
#define YANDEX_AUTH_URL_MAX        95
#define YANDEX_AUTH_DEVICE_CODE_MAX 127
#define YANDEX_AUTH_TOKEN_MAX      255
#define YANDEX_AUTH_DEVICE_ID_MAX  15

typedef enum {
    YANDEX_AUTH_IDLE = 0,      /* нет токена, ничего не в прогрессе */
    YANDEX_AUTH_REQUESTING,    /* запрашиваем у сервера код для показа */
    YANDEX_AUTH_WAITING,       /* код на экране, ожидаем подтверждения */
    YANDEX_AUTH_AUTHORIZED,    /* токен сохранён */
    YANDEX_AUTH_FAILED,        /* последняя попытка закончилась ошибкой */
} yandex_auth_state_t;

typedef enum {
    YANDEX_AUTH_ERROR_NONE = 0,
    YANDEX_AUTH_ERROR_NETWORK,   /* сервер недоступен */
    YANDEX_AUTH_ERROR_TIMEOUT,   /* код истёк до подтверждения */
    YANDEX_AUTH_ERROR_DENIED,    /* пользователь отказал, или сервер сказал нет */
    YANDEX_AUTH_ERROR_SERVER,    /* неразборчивый ответ сервера */
    YANDEX_AUTH_ERROR_STORAGE,   /* токен не удалось записать во флеш */
} yandex_auth_error_t;

typedef struct {
    yandex_auth_state_t state;
    yandex_auth_error_t error;
    /* Смысл только в состоянии WAITING; экран и веб-UI показывают эти два
       поля вместе, потому что сам по себе код не говорит, куда его вводить. */
    char user_code[YANDEX_AUTH_USER_CODE_MAX + 1];
    char verification_url[YANDEX_AUTH_URL_MAX + 1];
    uint32_t seconds_left;
} yandex_auth_status_t;

/* Границы для значений, предлагаемых сервером. */
#define YANDEX_AUTH_INTERVAL_DEFAULT_S 5U
#define YANDEX_AUTH_INTERVAL_MIN_S     1U
#define YANDEX_AUTH_INTERVAL_MAX_S    30U
#define YANDEX_AUTH_LIFETIME_DEFAULT_S 300U
#define YANDEX_AUTH_LIFETIME_MIN_S     30U
#define YANDEX_AUTH_LIFETIME_MAX_S   3600U
#define YANDEX_AUTH_BACKOFF_STEP_MS  5000U

/* ----------------------------------------------------------------
 * Чистая логика потока (yandex_auth_flow.c) — без ESP-IDF,
 * полностью тестируема на хосте.
 * ---------------------------------------------------------------- */

typedef enum {
    YANDEX_AUTH_ACTION_WAIT = 0,        /* пока нечего делать */
    YANDEX_AUTH_ACTION_POLL_TOKEN,      /* спросить, подтвердил ли пользователь */
    YANDEX_AUTH_ACTION_EXPIRE,          /* код мёртв, прекратить опрос */
} yandex_auth_action_t;

typedef struct {
    yandex_auth_state_t state;
    yandex_auth_error_t error;       /* последняя ошибка потока */
    char device_code[YANDEX_AUTH_DEVICE_CODE_MAX + 1]; /* код для опроса токена */
    char user_code[YANDEX_AUTH_USER_CODE_MAX + 1];     /* код для пользователя */
    char verification_url[YANDEX_AUTH_URL_MAX + 1];    /* URL для подтверждения */
    uint32_t issued_ms;    /* когда сервер выдал код */
    uint32_t last_poll_ms; /* когда Started последний опрос */
    uint32_t interval_ms;  /* сервером рекомендуемая пауза между опросами */
    uint32_t lifetime_ms;  /* сколько коду ещё жить */
    bool poll_in_flight;   /* опрос уже летит по сети */
} yandex_auth_flow_t;

/* Все времена — миллисекунды от монотонных часов, сравнение wrap-safe,
   чтобы устройство, проработавшее 49 дней, продолжало работать. */
yandex_auth_action_t yandex_auth_flow_next(const yandex_auth_flow_t *flow, uint32_t now_ms);
uint32_t yandex_auth_flow_seconds_left(const yandex_auth_flow_t *flow, uint32_t now_ms);

/* Сервер может ответить на опрос "slow_down"; OAuth требует расширить паузу
   вместо того, чтобы продолжать долбить в старом темпе. */
uint32_t yandex_auth_flow_backoff(uint32_t interval_ms);

/* Обрезаем whatever сервер предложил до разумного: нулевой интервал заставит
   крутиться, нелепый — заставит код истечьunused. */
uint32_t yandex_auth_flow_clamp_interval(uint32_t interval_s);
uint32_t yandex_auth_flow_clamp_lifetime(uint32_t lifetime_s);

/* ----------------------------------------------------------------
 * Чистый парсинг ответов (yandex_auth_json.c) — без ESP-IDF.
 * ---------------------------------------------------------------- */

typedef struct {
    char device_code[YANDEX_AUTH_DEVICE_CODE_MAX + 1];
    char user_code[YANDEX_AUTH_USER_CODE_MAX + 1];
    char verification_url[YANDEX_AUTH_URL_MAX + 1];
    uint32_t expires_in_s;
    uint32_t interval_s;
} yandex_auth_device_code_t;

bool yandex_auth_parse_device_code(const char *json, yandex_auth_device_code_t *code);

typedef enum {
    YANDEX_AUTH_TOKEN_OK = 0,
    YANDEX_AUTH_TOKEN_PENDING,   /* пользователь ещё не подтвердил */
    YANDEX_AUTH_TOKEN_SLOW_DOWN, /* опрашиваем слишком часто */
    YANDEX_AUTH_TOKEN_DENIED,
    YANDEX_AUTH_TOKEN_EXPIRED,
    YANDEX_AUTH_TOKEN_INVALID,   /* не ответ, который понимает этот клиент */
} yandex_auth_token_result_t;

/* На всём, кроме OK, `token` остаётся пустым — вызывающий, игнорирующий
   результат, не должен сохранить обрывок сообщения об ошибке как учётные
   данные. */
yandex_auth_token_result_t yandex_auth_parse_token(const char *json, char *token,
                                                   size_t token_size);

/* ----------------------------------------------------------------
 * Точки входа на устройстве (yandex_auth.c) — с ESP-IDF.
 * ---------------------------------------------------------------- */

#ifdef ESP_PLATFORM
#include "esp_err.h"

esp_err_t yandex_auth_init(void);

/* Начать попытку устройственного потока; возвращается сразу, прогресс виден
   через yandex_auth_get_status(). Действия ничего не делают, если одна уже
   идёт — экран и веб-UI могут ambas спрашивать. */
esp_err_t yandex_auth_begin(void);
esp_err_t yandex_auth_cancel(void);

/* Забыть сохранённый токен. Аккаунт оставит запись "jRadio" в списке
   устройств до тех пор, пока пользователь не удалит её там — отозвать из
   прошивки мы не можем. */
esp_err_t yandex_auth_forget(void);

yandex_auth_status_t yandex_auth_get_status(void);
bool yandex_auth_is_authorized(void);

/* Скопировать токен для API запроса. Вынесено из структуры статуса, чтобы
   учётные данные не носились через каждый опрос UI и каждый веб-фрейм. */
bool yandex_auth_copy_token(char *token, size_t token_size);

/* Запустить фоновую задачу опроса токена (вызывается после получения device_code). */
esp_err_t yandex_auth_start_poll_task(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* YANDEX_AUTH_H */