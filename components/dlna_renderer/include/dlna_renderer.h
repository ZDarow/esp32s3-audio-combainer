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

/**
 * @brief Установить текущий трек для воспроизведения (из DLNA Control Point)
 *
 * @param url URL аудиопотока
 * @param title Название трека (DIDL-Lite Title)
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_set_track(const char *url, const char *title);

/**
 * @brief Начать воспроизведение (из DLNA Control Point)
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_play(void);

/**
 * @brief Поставить на паузу (из DLNA Control Point)
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_pause(void);

/**
 * @brief Остановить воспроизведение (из DLNA Control Point)
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_stop_playback(void);

/**
 * @brief Перемотать на позицию (из DLNA Control Point)
 *
 * @param unit Единица измерения (ABS_TIME, REL_TIME, и т.д.)
 * @param target Целевая позиция (строка)
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_seek(const char *unit, const char *target);

/**
 * @brief Установить громкость (из DLNA Control Point)
 *
 * @param volume Громкость 0..100
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_set_volume(int volume);

/**
 * @brief Установить режим тишины (из DLNA Control Point)
 *
 * @param mute true — тишина, false — звук
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_set_mute(bool mute);

/**
 * @brief Получить режим тишины
 *
 * @param mute Указатель для возврата значения
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_get_mute(bool *mute);

/**
 * @brief Получить текущую громкость
 *
 * @param volume Указатель для возврата значения 0..100
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_get_volume(int *volume);

/**
 * @brief Получить текущее состояние воспроизведения
 *
 * @param state Указатель для возврата состояния (0=stopped, 1=playing, 2=paused)
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_get_state(int *state);

/**
 * @brief Установить дескриптор аудиопайплайна для управления воспроизведением
 *
 * @param pipeline Дескриптор аудиопайплайна, возвращённый audio_pipeline_create()
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_set_pipeline(void *pipeline);

/**
 * @brief Уведомить подписчиков GENA об изменении состояния AVTransport
 *
 * Вызывается при изменении воспроизведения (play/pause/stop/set_track).
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_notify_lastchange_avtransport(void);

/**
 * @brief Уведомить подписчиков GENA об изменении состояния RenderingControl
 *
 * Вызывается при изменении громкости или mute.
 *
 * @return ESP_OK на успех, иначе код ошибки
 */
esp_err_t dlna_renderer_notify_lastchange_renderingcontrol(void);

/**
 * @brief Инициализировать систему GENA подписок (внутренняя)
 */
esp_err_t dlna_subscriptions_init(void);

/**
 * @brief Освободить систему GENA подписок (внутренняя)
 */
void dlna_subscriptions_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* DLNA_RENDERER_H */
