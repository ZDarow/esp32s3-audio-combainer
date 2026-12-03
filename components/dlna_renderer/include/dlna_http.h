#ifndef DLNA_HTTP_H
#define DLNA_HTTP_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include "esp_err.h"

/**
 * @brief Запустить HTTP сервер DLNA
 *
 * Сервер обслуживает:
 * - /description.xml — описание устройства
 * - /scpd/{service}.xml — SCPD для сервисов
 * - /control/{service} — SOAP вызовы
 * - /event/{service} — GENA подписки
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_http_server_start(void);

/**
 * @brief Остановить HTTP сервер DLNA
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_http_server_stop(void);

/**
 * @brief Проверить, запущен ли HTTP сервер
 *
 * @return true если сервер запущен, иначе false
 */
bool dlna_http_server_is_running(void);

#ifdef __cplusplus
}
#endif

#endif /* DLNA_HTTP_H */
