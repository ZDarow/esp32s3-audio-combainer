#ifndef WIFI_STA_H
#define WIFI_STA_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_netif.h"

/**
 * @brief Инициализировать Wi-Fi в режиме STA (клиент)
 *
 * Настраивает esp_netif, esp_wifi, регистрирует обработчики событий.
 * Должна быть вызвана перед app_wifi_connect().
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t app_wifi_init(void);

/**
 * @brief Подключиться к Wi-Fi сети
 *
 * @param ssid      Имя сети (SSID)
 * @param password  Пароль сети (может быть NULL для открытых сетей)
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t app_wifi_connect(const char *ssid, const char *password);

/**
 * @brief Отключиться от Wi-Fi сети
 *
 * @return ESP_OK на успех
 */
esp_err_t app_wifi_disconnect(void);

/**
 * @brief Ожидать получения IP-адреса
 *
 * Блокирующая функция с таймаутом.
 *
 * @param timeout_ms Таймаут в миллисекундах
 * @param ip_out     Указатель для возврата IP-адреса (может быть NULL)
 *
 * @return ESP_OK на успех, ESP_ERR_TIMEOUT на истечение времени
 */
esp_err_t app_wifi_wait_for_ip(uint32_t timeout_ms, esp_ip4_addr_t *ip_out);

/**
 * @brief Получить текущий IP-адрес
 *
 * @param ip_out Указатель для возврата IP-адреса
 *
 * @return ESP_OK если подключён и есть IP, иначе ошибка
 */
esp_err_t app_wifi_get_ip(esp_ip4_addr_t *ip_out);

/**
 * @brief Проверить, подключён ли Wi-Fi к сети
 *
 * @return true если подключён, false иначе
 */
bool app_wifi_is_connected(void);

#ifdef __cplusplus
}
#endif

#endif /* WIFI_STA_H */
