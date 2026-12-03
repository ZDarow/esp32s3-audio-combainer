#include "yandex_auth.h"

static uint32_t yandex_auth_elapsed(uint32_t now_ms, uint32_t since_ms)
{
    /* Вычитание беззнаковых чисел, поэтому uptime, обернувшийся через 49 дней,
       всё равно даёт真正ный интервал вместо огромного, который немедленно
       истек бы код. */
    return now_ms - since_ms;
}

yandex_auth_action_t yandex_auth_flow_next(const yandex_auth_flow_t *flow, uint32_t now_ms)
{
    if (flow == NULL || flow->state != YANDEX_AUTH_WAITING) {
        return YANDEX_AUTH_ACTION_WAIT;
    }
    if (yandex_auth_elapsed(now_ms, flow->issued_ms) >= flow->lifetime_ms) {
        return YANDEX_AUTH_ACTION_EXPIRE;
    }
    /* Опрос уже летит по сети — должен закончиться первым: два параллельных
       опроса могли бы задать один и тот же вопрос дважды и потребить
       подтверждение дважды. */
    if (flow->poll_in_flight) {
        return YANDEX_AUTH_ACTION_WAIT;
    }
    if (yandex_auth_elapsed(now_ms, flow->last_poll_ms) >= flow->interval_ms) {
        return YANDEX_AUTH_ACTION_POLL_TOKEN;
    }
    return YANDEX_AUTH_ACTION_WAIT;
}

uint32_t yandex_auth_flow_seconds_left(const yandex_auth_flow_t *flow, uint32_t now_ms)
{
    if (flow == NULL || flow->state != YANDEX_AUTH_WAITING) {
        return 0U;
    }
    const uint32_t elapsed = yandex_auth_elapsed(now_ms, flow->issued_ms);
    if (elapsed >= flow->lifetime_ms) {
        return 0U;
    }
    /* Округление вверх: показ "0 секунд осталось", пока код ещё работает,
       читается как мёртвый код и заставляет пользователя начинать заново
       зря. */
    return (flow->lifetime_ms - elapsed + 999U) / 1000U;
}

uint32_t yandex_auth_flow_backoff(uint32_t interval_ms)
{
    const uint32_t widened = interval_ms + YANDEX_AUTH_BACKOFF_STEP_MS;
    const uint32_t limit = YANDEX_AUTH_INTERVAL_MAX_S * 1000U;
    /* Сложение не может переполниться для любого интервала, который производит
       этот модуль, но значение вызывающего не обязательно такое. */
    if (widened < interval_ms || widened > limit) {
        return limit;
    }
    return widened;
}

uint32_t yandex_auth_flow_clamp_interval(uint32_t interval_s)
{
    uint32_t seconds = interval_s == 0U ? YANDEX_AUTH_INTERVAL_DEFAULT_S : interval_s;
    if (seconds < YANDEX_AUTH_INTERVAL_MIN_S) seconds = YANDEX_AUTH_INTERVAL_MIN_S;
    if (seconds > YANDEX_AUTH_INTERVAL_MAX_S) seconds = YANDEX_AUTH_INTERVAL_MAX_S;
    /* Сжать в секундах перед умножением, чтобы абсурдное значение от сервера
       не переполнилось в маленькое количество миллисекунд. */
    return seconds * 1000U;
}

uint32_t yandex_auth_flow_clamp_lifetime(uint32_t lifetime_s)
{
    uint32_t seconds = lifetime_s == 0U ? YANDEX_AUTH_LIFETIME_DEFAULT_S : lifetime_s;
    if (seconds < YANDEX_AUTH_LIFETIME_MIN_S) seconds = YANDEX_AUTH_LIFETIME_MIN_S;
    if (seconds > YANDEX_AUTH_LIFETIME_MAX_S) seconds = YANDEX_AUTH_LIFETIME_MAX_S;
    return seconds * 1000U;
}