#ifndef WEB_SOCKET_H
#define WEB_SOCKET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef ESP_PLATFORM
#include "esp_err.h"
#endif

#include "web_view_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * WebSocket секции для рассылки обновлений состояния.
 *
 * Вместо отправки полного состояния при каждом изменении, сервер шлёт только
 * секции, которые реально изменились (определяется через web_view_snapshot_changes).
 * ============================================================================ */

/* Типы секций в JSON-сообщении WebSocket. */
typedef enum {
    WS_SECTION_CAPABILITIES = 0,
    WS_SECTION_PLAYER,
    WS_SECTION_LIST,
    WS_SECTION_WIFI,
    WS_SECTION_SETTINGS,
    WS_SECTION_COUNT
} ws_section_t;

/* Сообщение WebSocket с данными одной секции. */
typedef struct {
    ws_section_t section;
    char         json[512];   /* Сериализованные данные секции в JSON */
    size_t       json_len;
} ws_message_t;

/* Инициализировать WebSocket сервер.
 * Возвращает ESP_OK при успехе. */
esp_err_t ws_server_start(void);

/* Остановить WebSocket сервер. */
esp_err_t ws_server_stop(void);

/* Проверить, запущен ли сервер. */
bool ws_server_is_running(void);

/* Установить дескриптор аудиопайплайна для управления громкостью и воспроизведением.
 * Вызывается из app_main после создания пайплайна. */
esp_err_t ws_server_set_pipeline(void *pipeline);

/* Отправить обновление секции всем подключённым клиентам.
 * Возвращает количество успешно получивших сообщение клиентов. */
int ws_section_broadcast(ws_section_t section, const char *json, size_t json_len);

/* Сериализовать снэпшот игрока в JSON для секции PLAYER.
 * Возвращает длину строки (без завершающего нуля) или -1 при ошибке. */
int ws_serialize_player(const web_player_snapshot_t *player,
                        char *out, size_t out_size);

/* Сериализовать снэпшот Wi-Fi в JSON для секции WIFI. */
int ws_serialize_wifi(const web_wifi_snapshot_t *wifi,
                      char *out, size_t out_size);

/* Сериализовать снэпшот настроек в JSON для секции SETTINGS. */
int ws_serialize_settings(const web_settings_snapshot_t *settings,
                          char *out, size_t out_size);

/* Сериализовать снэпшот возможностей в JSON для секции CAPABILITIES. */
int ws_serialize_capabilities(const web_capabilities_snapshot_t *caps,
                              char *out, size_t out_size);

/* Сериализовать количество элементов списка в JSON для секции LIST. */
int ws_serialize_list_count(size_t count, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif

#endif /* WEB_SOCKET_H */