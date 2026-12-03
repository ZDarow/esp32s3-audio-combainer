#ifndef YANDEX_CATALOG_H
#define YANDEX_CATALOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Яндекс.Музыка — каталог станций.
 *
 * Предоставляет список доступных станций для ротора. Каждая станция имеет
 * уникальный идентификатор, название и URL потока.
 * ============================================================================ */

#define YANDEX_CATALOG_STATION_ID_MAX  63
#define YANDEX_CATALOG_STATION_TITLE_MAX 127
#define YANDEX_CATALOG_STATION_URL_MAX 255

typedef struct {
    char id[YANDEX_CATALOG_STATION_ID_MAX + 1];
    char title[YANDEX_CATALOG_STATION_TITLE_MAX + 1];
    char stream_url[YANDEX_CATALOG_STATION_URL_MAX + 1];
} yandex_catalog_station_t;

/* Максимальное количество станций в каталоге. */
#define YANDEX_CATALOG_MAX_STATIONS 64

typedef struct {
    yandex_catalog_station_t stations[YANDEX_CATALOG_MAX_STATIONS];
    size_t count;
    bool loaded;
} yandex_catalog_t;

/* Загрузить каталог станций из API Яндекс.Музыки.
   Требует действительного OAuth токена. */
bool yandex_catalog_load(void);

/* Получить станцию по индексу. Возвращает false если индекс вне диапазона. */
bool yandex_catalog_get_station(size_t index, yandex_catalog_station_t *station);

/* Получить количество станций в каталоге. */
size_t yandex_catalog_count(void);

/* Проверить, загружен ли каталог. */
bool yandex_catalog_is_loaded(void);

/* Очистить каталог. */
void yandex_catalog_clear(void);

#ifdef __cplusplus
}
#endif

#endif /* YANDEX_CATALOG_H */