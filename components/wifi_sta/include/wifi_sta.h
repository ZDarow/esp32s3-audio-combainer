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
 * Конфигурация (SSID/пароль) применяется при событии WIFI_EVENT_STA_START,
 * после чего вызывается esp_wifi_connect() автоматически.
 *
 * @param ssid      Имя сети (SSID)
 * @param password  Пароль сети (может быть NULL для открытых сетей)
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t app_wifi_init(const char *ssid, const char *password);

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

/**
 * @brief Загрузить сохранённые настройки Wi-Fi из NVS
 *
 * @param ssid      Буфер для SSID (минимум 32 байта)
 * @param ssid_size Размер буфера ssid
 * @param password  Буфер для пароля (минимум 64 байта)
 * @param password_size Размер буфера password
 * @return true если настройки найдены, false если нет
 */
bool app_wifi_load_saved_config(char *ssid, size_t ssid_size,
                                 char *password, size_t password_size);

/**
 * @brief Переключить Wi-Fi в режим только STA (остановить AP)
 *
 * @return ESP_OK на успех
 */
esp_err_t app_wifi_switch_to_sta_only(void);

#ifdef __cplusplus
}
#endif

#endif /* WIFI_STA_H */
