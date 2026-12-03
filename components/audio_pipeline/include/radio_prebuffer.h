#ifndef RADIO_PREBUFFER_H
#define RADIO_PREBUFFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Адаптивный предбуфер для аудиопотока.
 *
 * Проблема, которую решает: чтение из сети запускалось только когда буфер
 * опустел (need_input), из-за чего буферnever наполнялся впрок, и реальная
 * устойчивость к сетевым помехам определялась только ~93 мс I2S DMA.
 *
 * Решение: читать сети когда backlog ниже целевого, а не когда пуст; ограничивать
 * каждый проход по времени, а не количеством чанков.
 * ============================================================================ */

/* Максимальный объём backlog, который мы пытаемся удерживать. Это подушка, а не
   хранилище. Рассчитан из измерений: 32 KB достаточно для большинства лайв-станций. */
#define RADIO_PREBUFFER_TARGET_MAX 32768U

/* Целевой объём для живой станции после разогрева (когда станция уже играет).
   Станции, которые отправляют burst на подключении, могут держать больше. */
#define RADIO_PREBUFFER_LIVE_TARGET (128U * 1024U)

/* Целевой объём для трека из файла (сервер отправляет быстрее реального времени,
   поэтому можно держать больше — защита от обрыва соединения mid-track). */
#define RADIO_PREBUFFER_TRACK_TARGET (192U * 1024U)

/* ms после начала воспроизведения трека, после которого цель возрастает с
   LIVE_TARGET до TRACK_TARGET. */
#define RADIO_PREBUFFER_TRACK_AFTER_MS 3000U

/* Начальный объём backlog перед запуском звука: 1 секунда аудио при известном
   битрейте, или 24 KB если битрейт desconoc. Не больше target. */
#define RADIO_PREBUFFER_START_MS 1000U
#define RADIO_PREBUFFER_START_UNKNOWN (24U * 1024U)
#define RADIO_PREBUFFER_START_HOLD_MS 1500U

/* Сглаживание отображаемого уровня буфера: окно 250 мс, вес 4 (чётверть от
   нового значения за окно). */
#define RADIO_PREBUFFER_SMOOTH_MS 250U
#define RADIO_PREBUFFER_SMOOTH_WEIGHT 4U

/* Отметка "нет backlog" для отображения. */
#define RADIO_PREBUFFER_PERCENT_NONE 0xFFU

/* Конфигурация предбуфера. */
typedef struct {
    size_t capacity;          /* Общий размер входного буфера, байт */
    size_t target;            /* Целевой объём backlog, байт */
    size_t critical;          /* Ниже этого — критическая ситуация, читаем дольше */
    uint32_t normal_budget_ms;   /* Бюджет чтения в нормальном режиме, мс */
    uint32_t urgent_budget_ms;   /* Бюджет чтения в критическом режиме, мс */
} radio_prebuffer_config_t;

/* План чтения на один проход цикла декодирования. */
typedef struct {
    bool should_read;         /* Нужно ли читать из сети на этом проходе */
    uint32_t budget_ms;       /* 0 = не блокировать, взять только то, что есть */
    size_t max_bytes;         /* Максимум байт за этот проход */
} radio_prebuffer_plan_t;

/* Инициализировать конфигурацию на основе ёмкости буфера и размера чанка. */
void radio_prebuffer_config_init(radio_prebuffer_config_t *config,
                                 size_t capacity, size_t chunk);

/* Вернуть целевой объём backlog для живой станции (lossless или нет). */
size_t radio_prebuffer_live_target(const radio_prebuffer_config_t *config,
                                   bool lossless);

/* Вернуть целевой объём для живой станции после played_ms миллисекунд
   воспроизведения (растёт от START_TARGET до LIVE_TARGET за RAMP_MS). */
size_t radio_prebuffer_live_target_after(const radio_prebuffer_config_t *config,
                                         bool lossless, uint32_t played_ms);

/* Вернуть целевой объём для трека из файла. */
size_t radio_prebuffer_track_target(const radio_prebuffer_config_t *config,
                                    uint32_t played_ms);

/* Вернуть начальное количество байт для запуска звука при известном битрейте. */
size_t radio_prebuffer_start_bytes(uint32_t bitrate_kbps, size_t target);

/* Сформировать план чтения: available — сколько ещё есть в буфере,
   need_input — не может ли декодер продолжить без новых данных. */
radio_prebuffer_plan_t radio_prebuffer_plan(const radio_prebuffer_config_t *config,
                                            size_t available, bool need_input);

/* Milliseconds of audio a backlog represents, for logging. 0 if bitrate
   unknown (normal before first decoded frame). */
uint32_t radio_prebuffer_millis(size_t available, uint32_t bitrate_kbps);

/* How full the input buffer is, 0..100, for display.
   Pass the target level the source aims to hold. */
uint8_t radio_prebuffer_percent(size_t available, size_t capacity);

/* Одно сглаженное значение уровня буфера. */
uint8_t radio_prebuffer_smooth(uint8_t shown, uint8_t sample);

#ifdef __cplusplus
}
#endif

#endif /* RADIO_PREBUFFER_H */