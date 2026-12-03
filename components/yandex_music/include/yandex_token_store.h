#ifndef YANDEX_TOKEN_STORE_H
#define YANDEX_TOKEN_STORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "yandex_auth.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Хранение OAuth токена Яндекс.Музыки.
 *
 * Токен — эквивалент пароля: даёт полный доступ к библиотеке аккаунта до
 * отзыва пользователем. Живет в том же разделе LittleFS, что и wifi.json,
 * gitignored точно так же, никуда не логируется и не передаётся по LAN.
 * ============================================================================ */

typedef struct {
    char token[YANDEX_AUTH_TOKEN_MAX + 1];
    /* Стабилен при повторной авторизации намеренно: переиспользование заставляет
       Яндекс обновлять существующую запись "jRadio" в списке устройств аккаунта,
       а не добавлять новую каждый раз. */
    char device_id[YANDEX_AUTH_DEVICE_ID_MAX + 1];
} yandex_token_t;

/* Проверить, что строка выглядит как валидный токен (не пустая, разумной длины). */
bool yandex_token_is_valid(const char *token);

/* Проверить, что device_id выглядит валидно. */
bool yandex_token_device_id_is_valid(const char *device_id);

/* Сгенерировать случайный device_id. next_random передаётся как аргумент,
   чтобы хост-тесты могли подать детерминированный генератор; на устройстве
   это esp_random. */
void yandex_token_generate_device_id(char *device_id, size_t capacity,
                                     uint32_t (*next_random)(void));

#ifdef ESP_PLATFORM
#include "esp_err.h"

/* Инициализировать хранилище (прочитать существующий токен, если есть). */
esp_err_t yandex_token_store_init(void);

/* Отсутствующий файл — не ошибка: нормальное состояние до первой авторизации,
   вызывающий получает пустой токен. */
esp_err_t yandex_token_store_load(yandex_token_t *token);

/* Сохранить токен и device_id. */
esp_err_t yandex_token_store_save(const yandex_token_t *token);

/* Очистить сохранённый токен. */
esp_err_t yandex_token_store_clear(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* YANDEX_TOKEN_STORE_H */