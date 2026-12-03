#ifndef WEB_VIEW_MODEL_H
#define WEB_VIEW_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Веб View Model — сравнение снэпшотов состояния для Diff-обновлений через
 * WebSocket.
 *
 * Вместо отправки полного состояния при каждом изменении, сервер шлёт только
 * секции, которые реально изменились. Это уменьшает трафик и нагрузку на
 * клиентский браузер.
 * ============================================================================ */

/* Секции состояния, которые могут изменяться независимо. */
typedef enum {
    WEB_SECTION_CAPABILITIES = 0,  /* Возможности устройства (поддерживаемые источники, форматы) */
    WEB_SECTION_PLAYER,            /* Состояние проигрывателя (играет/пауза, громкость, позиция, трек) */
    WEB_SECTION_LIST,              /* Список станций/треков (каталог, плейлист) */
    WEB_SECTION_WIFI,              /* Состояние Wi-Fi (подключён, IP, SSID) */
    WEB_SECTION_SETTINGS,          /* Настройки (яркость, язык, таймер выключения) */
    WEB_SECTION_COUNT              /* Количество секций */
} web_section_t;

/* Снэпшот состояния проигрывателя. */
typedef struct {
    bool     is_playing;      /* Идёт ли воспроизведение */
    bool     is_paused;       /* На паузе */
    int      volume;          /* Громкость 0..100 */
    uint32_t position_ms;     /* Позиция в миллисекундах */
    char     track_title[128]; /* Название текущего трека */
    char     track_artist[128];/* Исполнитель */
    char     track_album[128];  /* Альбом */
    char     track_url[256];   /* URL потока */
} web_player_snapshot_t;

/* Снэпшот состояния Wi-Fi. */
typedef struct {
    bool   connected;      /* Подключён к сети */
    char   ssid[64];       /* Имя сети */
    char   ip[16];         /* IP-адрес */
    int    rssi;           /* Уровень сигнала */
} web_wifi_snapshot_t;

/* Снэпшот настроек. */
typedef struct {
    int    brightness;     /* Яркость дисплея 0..100 */
    int    language;       /* Индекс языка */
    bool   sleep_timer;    /* Таймер выключения включён */
    uint32_t sleep_minutes; /* Минуты до выключения */
} web_settings_snapshot_t;

/* Снэпшот возможностей устройства. */
typedef struct {
    bool   supports_internet_radio;  /* Поддержка интернет-радио */
    bool   supports_dlna;            /* Поддержка DLNA MediaRenderer */
    bool   supports_yandex_music;    /* Поддержка Яндекс.Музыки */
    bool   supports_file_playback;   /* Воспроизведение файлов */
    bool   supports_fm;              /* FM тюнер */
    bool   supports_bluetooth;       /* Bluetooth A2DP */
    int    max_volume;               /* Максимальная громкость */
} web_capabilities_snapshot_t;

/* Полный снэпшот состояния устройства. */
typedef struct {
    web_capabilities_snapshot_t capabilities;
    web_player_snapshot_t       player;
    web_wifi_snapshot_t         wifi;
    web_settings_snapshot_t     settings;
    /* list_count — количество элементов в списке станций/треков */
    size_t                      list_count;
} web_view_snapshot_t;

/* Сравнить два снэпшота и вернуть маску изменённых секций.
 *
 * Возвращает битovou маску, где каждый бит соответствует секции из
 * web_section_t. Если секция не изменилась — бит 0.
 *
 * Пример:
 *   uint32_t changed = web_view_snapshot_changes(&old, &new);
 *   if (changed & (1u << WEB_SECTION_PLAYER)) send_player_update();
 */
uint32_t web_view_snapshot_changes(const web_view_snapshot_t *old,
                                   const web_view_snapshot_t *new);

/* Инициализировать снэпшот значениями по умолчанию. */
void web_view_snapshot_init(web_view_snapshot_t *snapshot);

/* Скопировать снэпшот. */
void web_view_snapshot_copy(web_view_snapshot_t *dst,
                            const web_view_snapshot_t *src);

#ifdef __cplusplus
}
#endif

#endif /* WEB_VIEW_MODEL_H */