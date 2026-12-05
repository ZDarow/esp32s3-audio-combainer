#ifndef CAPTIVE_PORTAL_H
#define CAPTIVE_PORTAL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include "esp_err.h"

/* ============================================================================
 * Captive Portal — точка доступа для первичной настройки Wi-Fi
 * ============================================================================ */

/* Инициализировать captive portal.
 * Запускает AP режим, DNS сервер и веб-сервер с формой настройки.
 * Возвращает ESP_OK на успех. */
esp_err_t captive_portal_start(void);

/* Остановить captive portal и переключиться в обычный режим STA. */
esp_err_t captive_portal_stop(void);

/* Проверить, запущен ли сейчас captive portal. */
bool captive_portal_is_running(void);

/* SSID точки доступа по умолчанию */
#define CAPTIVE_PORTAL_AP_SSID      "AudioCombiner"
#define CAPTIVE_PORTAL_AP_PASSWORD  "audiocom"
#define CAPTIVE_PORTAL_AP_CHANNEL   1
#define CAPTIVE_PORTAL_AP_MAX_CONN  4

/* IP адрес точки доступа */
#define CAPTIVE_PORTAL_AP_IP        "192.168.4.1"
#define CAPTIVE_PORTAL_AP_NETMASK   "255.255.255.0"
#define CAPTIVE_PORTAL_AP_GW        "192.168.4.1"

#ifdef __cplusplus
}
#endif

#endif /* CAPTIVE_PORTAL_H */
