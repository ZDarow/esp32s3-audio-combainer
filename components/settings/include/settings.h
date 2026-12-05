#ifndef SETTINGS_H
#define SETTINGS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/* ============================================================================
 * Настройки устройства (хранятся в NVS)
 * ============================================================================ */

/* Структура всех настроек */
typedef struct {
    int     brightness;      /* Яркость дисплея 0..100 */
    int     language;        /* Индекс языка (0=русский, 1=английский) */
    bool    sleep_timer;     /* Таймер выключения включён */
    uint32_t sleep_minutes;  /* Минуты до выключения */
    int     volume;          /* Громкость 0..100 */
} settings_t;

/* Инициализировать модуль настроек (открыть NVS, загрузить значения)
 * Возвращает ESP_OK на успех */
esp_err_t settings_init(void);

/* Загрузить настройки из NVS в структуру */
esp_err_t settings_load(settings_t *settings);

/* Сохранить настройки в NVS */
esp_err_t settings_save(const settings_t *settings);

/* Получить текущие настройки (копия из памяти) */
esp_err_t settings_get(settings_t *settings);

/* Установить настройки (в памяти и в NVS) */
esp_err_t settings_set(const settings_t *settings);

/* Сбросить настройки к значениям по умолчанию */
esp_err_t settings_reset_to_defaults(void);

/* Значения по умолчанию */
#define SETTINGS_DEFAULT_BRIGHTNESS   70
#define SETTINGS_DEFAULT_LANGUAGE     0
#define SETTINGS_DEFAULT_SLEEP_TIMER  false
#define SETTINGS_DEFAULT_SLEEP_MINS   0
#define SETTINGS_DEFAULT_VOLUME       80

#ifdef __cplusplus
}
#endif

#endif /* SETTINGS_H */
