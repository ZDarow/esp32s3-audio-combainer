#include "radio_prebuffer.h"

#include <stdint.h>

/* ============================================================================
 * Вспомогательные константы
 * ============================================================================ */

/* Переход от начального целевого уровня к LIVE_TARGET происходит за это время. */
#define RADIO_PREBUFFER_LIVE_RAMP_MS 10000U

/* Порог критической ситуации: доля от target, ниже которой читаем дольше. */
#define RADIO_PREBUFFER_CRITICAL_RATIO 3U  /* 1/3 от target */

/* Бюджет чтения в нормальном режиме (мс). */
#define RADIO_PREBUFFER_NORMAL_BUDGET_MS 50U

/* Бюджет чтения в критическом режиме (мс) — читаем дольше, когда буфер почти пуст. */
#define RADIO_PREBUFFER_URGENT_BUDGET_MS 200U

/* ============================================================================
 * Инициализация конфигурации
 * ============================================================================ */

void radio_prebuffer_config_init(radio_prebuffer_config_t *config,
                                 size_t capacity, size_t chunk)
{
    if (config == NULL || capacity == 0U) {
        return;
    }

    config->capacity = capacity;

    /* Целевой объём — не больше четверти буфера и не больше RADIO_PREBUFFER_TARGET_MAX. */
    size_t quarter = capacity / 4U;
    size_t target = quarter < RADIO_PREBUFFER_TARGET_MAX ? quarter : RADIO_PREBUFFER_TARGET_MAX;
    if (target == 0U) {
        target = RADIO_PREBUFFER_TARGET_MAX;
    }
    config->target = target;

    /* Критический порог — треть от target. */
    config->critical = target / RADIO_PREBUFFER_CRITICAL_RATIO;
    if (config->critical == 0U) {
        config->critical = 1U;
    }

    /* Бюджеты по времени. */
    config->normal_budget_ms = RADIO_PREBUFFER_NORMAL_BUDGET_MS;
    config->urgent_budget_ms = RADIO_PREBUFFER_URGENT_BUDGET_MS;
}

/* ============================================================================
 * Целевые объёмы backlog
 * ============================================================================ */

size_t radio_prebuffer_live_target(const radio_prebuffer_config_t *config,
                                   bool lossless)
{
    if (config == NULL) {
        return RADIO_PREBUFFER_TARGET_MAX;
    }
    /* Для lossless сервер обычно диктует темп, поэтому держим меньше. */
    if (lossless) {
        size_t half_target = config->target / 2U;
        return half_target > 0U ? half_target : config->target;
    }
    return config->target;
}

size_t radio_prebuffer_live_target_after(const radio_prebuffer_config_t *config,
                                         bool lossless, uint32_t played_ms)
{
    if (config == NULL || played_ms == 0U) {
        return radio_prebuffer_live_target(config, lossless);
    }

    /* Начальный целевой объём — target (уже 적용л start_bytes отдельно). */
    size_t start_target = radio_prebuffer_live_target(config, lossless);
    size_t live_target = start_target;

    /* Если играем дольше TRACK_AFTER_MS, цель возрастает до TRACK_TARGET. */
    if (played_ms >= RADIO_PREBUFFER_TRACK_AFTER_MS) {
        size_t track_target = RADIO_PREBUFFER_TRACK_TARGET;
        if (track_target > config->capacity * 3U / 4U) {
            track_target = config->capacity * 3U / 4U;
        }
        if (track_target == 0U) {
            track_target = config->target;
        }
        live_target = track_target;
    }

    return live_target;
}

size_t radio_prebuffer_track_target(const radio_prebuffer_config_t *config,
                                    uint32_t played_ms)
{
    if (config == NULL) {
        return RADIO_PREBUFFER_TRACK_TARGET;
    }
    return radio_prebuffer_live_target_after(config, false, played_ms);
}

/* ============================================================================
 * Начальный объём для запуска звука
 * ============================================================================ */

size_t radio_prebuffer_start_bytes(uint32_t bitrate_kbps, size_t target)
{
    size_t bytes;

    if (bitrate_kbps == 0U) {
        /* Битрейт desconoc — используем консервативное значение. */
        bytes = RADIO_PREBUFFER_START_UNKNOWN;
    } else {
        /* 1 секунда аудио при заданном битрейте: bitrate_kbps * 1000 / 8 бит в байт. */
        uint64_t bps = (uint64_t)bitrate_kbps * 1000ULL / 8ULL;
        bytes = (size_t)bps;
    }

    /* Не больше целевого объёма. */
    if (bytes > target) {
        bytes = target;
    }

    return bytes;
}

/* ============================================================================
 * Планирование чтения
 * ============================================================================ */

radio_prebuffer_plan_t radio_prebuffer_plan(const radio_prebuffer_config_t *config,
                                            size_t available, bool need_input)
{
    radio_prebuffer_plan_t plan = {
        .should_read = false,
        .budget_ms = 0U,
        .max_bytes = 0U,
    };

    if (config == NULL) {
        return plan;
    }

    /* Критическая ситуация: буфер почти пуст, читаем с большим бюджетом. */
    bool urgent = available < config->critical;

    if (urgent) {
        plan.should_read = true;
        plan.budget_ms = config->urgent_budget_ms;
        plan.max_bytes = config->capacity - available;
        return plan;
    }

    /* Нормальный режим: читаем если backlog ниже целевого. */
    if (available < config->target || need_input) {
        plan.should_read = true;
        plan.budget_ms = config->normal_budget_ms;
        /* Не читаем больше чем нужно чтобы достичь target, и не больше места в буфере. */
        size_t needed = config->target - available;
        size_t space = config->capacity - available;
        size_t max_bytes = needed < space ? needed : space;
        if (max_bytes == 0U) {
            max_bytes = space;
        }
        plan.max_bytes = max_bytes;
        return plan;
    }

    /* Backlog в норме — не читаем, не блокируем декодер. */
    plan.should_read = false;
    plan.budget_ms = 0U;
    plan.max_bytes = 0U;
    return plan;
}

/* ============================================================================
 * Вспомогательные функции для отображения
 * ============================================================================ */

uint32_t radio_prebuffer_millis(size_t available, uint32_t bitrate_kbps)
{
    if (bitrate_kbps == 0U || available == 0U) {
        return 0U;
    }
    /* bits = bytes * 8; ms = bits * 1000 / (bitrate_kbps * 1000) = bytes * 8 / bitrate_kbps */
    uint64_t ms = ((uint64_t)available * 8ULL * 1000ULL) /
                  ((uint64_t)bitrate_kbps * 1000ULL);
    return (uint32_t)ms;
}

uint8_t radio_prebuffer_percent(size_t available, size_t capacity)
{
    if (capacity == 0U) {
        return RADIO_PREBUFFER_PERCENT_NONE;
    }
    if (available == 0U) {
        return 0U;
    }
    uint64_t percent = ((uint64_t)available * 100ULL) / (uint64_t)capacity;
    if (percent > 100ULL) {
        percent = 100ULL;
    }
    return (uint8_t)percent;
}

uint8_t radio_prebuffer_smooth(uint8_t shown, uint8_t sample)
{
    if (shown == sample) {
        return shown;
    }
    if (shown == RADIO_PREBUFFER_PERCENT_NONE) {
        return sample;
    }
    if (sample == RADIO_PREBUFFER_PERCENT_NONE) {
        return shown;
    }

    /* Двигаемся как минимум на 1 в сторону sample. */
    if (sample > shown) {
        uint8_t step = (sample - shown + RADIO_PREBUFFER_SMOOTH_WEIGHT - 1U) /
                       RADIO_PREBUFFER_SMOOTH_WEIGHT;
        if (step == 0U) {
            step = 1U;
        }
        return (uint8_t)(shown + step);
    } else {
        uint8_t step = (shown - sample + RADIO_PREBUFFER_SMOOTH_WEIGHT - 1U) /
                       RADIO_PREBUFFER_SMOOTH_WEIGHT;
        if (step == 0U) {
            step = 1U;
        }
        return (uint8_t)(shown - step);
    }
}