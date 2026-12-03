#ifndef OTA_UPDATE_H
#define OTA_UPDATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef ESP_PLATFORM
#include "esp_err.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * OTA обновление с двумя слотами и откатом (rollback).
 *
 * ESP32-S3 поддерживает OTA через esp_ota_ops. Два слота (ota_0, ota_1)
 * позволяют безопасно обновлять прошивку: новая версия записывается в
 * неактивный слот, подтверждается после успешной загрузки, и при проблеме
 * происходит автоматический откат к предыдущей версии.
 * ============================================================================ */

/* Состояния OTA обновления. */
typedef enum {
    OTA_STATE_IDLE = 0,           /* Нет активного обновления */
    OTA_STATE_RECEIVING,          /* Получение образа прошивки */
    OTA_STATE_CONFIRM,            /* Ожидание подтверждения после загрузки */
    OTA_STATE_CONFIRMED,          /* Прошивка подтверждена и активна */
    OTA_STATE_FAILED,             /* Ошибка обновления */
    OTA_STATE_RESTARTING,         /* Перезагрузка в новую прошивку */
} ota_state_t;

/* Результаты операций OTA. */
typedef enum {
    OTA_OK = 0,
    OTA_ERR_INVALID_ARG,
    OTA_ERR_NO_MEM,
    OTA_ERR_NETWORK,
    OTA_ERR_FLASH,
    OTA_ERR_VERIFY,
    OTA_ERR_STATE,
} ota_err_t;

/* Информация о текущем OTA слоте. */
typedef struct {
    ota_state_t state;
    int         active_slot;      /* 0 или 1 — текущий активный слот */
    int         target_slot;      /* 0 или 1 — слот для записи новой прошивки */
    uint32_t    bytes_received;   /* Количество записанных байт */
    uint32_t    image_size;       /* Ожидаемый размер образа */
    ota_err_t   last_error;       /* Последняя ошибка */
} ota_info_t;

/* Инициализировать OTA подсистему. */
esp_err_t ota_update_init(void);

/* Начать запись нового образа прошивки.
 * image_size — ожидаемый размер образа в байтах.
 * Возвращает OTA_OK при успехе. */
esp_err_t ota_update_begin(uint32_t image_size);

/* Записать chunk образа прошивки.
 * offset — смещение в образе, data — данные, len — длина. */
esp_err_t ota_update_write(uint32_t offset, const void *data, size_t len);

/* Завершить запись образа и пометить его как готовый к подтверждению. */
esp_err_t ota_update_finish(void);

/* Подтвердить активную прошивку после успешной загрузки.
 * Вызывается из app_main через 30 секунд после загрузки. */
esp_err_t ota_update_confirm_after_boot(void);

/* Откатиться к предыдущей прошивке (переключить активный слот). */
esp_err_t ota_update_rollback(void);

/* Получить информацию о текущем состоянии OTA. */
ota_info_t ota_update_get_info(void);

/* Проверить, идёт ли в данный момент обновление. */
bool ota_update_is_in_progress(void);

#ifdef __cplusplus
}
#endif

#endif /* OTA_UPDATE_H */