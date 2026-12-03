#ifndef DLNA_RENDERER_H
#define DLNA_RENDERER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/**
 * @brief Инициализировать DLNA MediaRenderer компонент
 *
 * Настраивает SSDP обнаружение, HTTP сервер для description.xml,
 * SOAP управление и GENA события.
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_init(void);

/**
 * @brief Запустить DLNA MediaRenderer компонент
 *
 * Начинает SSDP объявление и HTTP сервер.
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_start(void);

/**
 * @brief Остановить DLNA MediaRenderer компонент
 *
 * Останавливает SSDP объявление и HTTP сервер.
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_stop(void);

/**
 * @brief Уничтожить DLNA MediaRenderer компонент
 *
 * Освобождает все ресурсы.
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_destroy(void);

/**
 * @brief Получить статус DLNA рендерера
 *
 * @param running Указатель для возврата флага работы
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_get_status(bool *running);

#ifdef __cplusplus
}
#endif

#endif /* DLNA_RENDERER_H */
