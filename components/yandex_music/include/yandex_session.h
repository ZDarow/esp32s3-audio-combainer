#ifndef YANDEX_SESSION_H
#define YANDEX_SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "yandex_auth.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Яндекс.Музыка — ротор сессий.
 *
 * Сессия Яндекс.Музыки работает через ротор: сначала создаётся сессия
 * (session/new), затем из неё забираются треки по одному (session/tracks).
 * После проигрывания трека отправляется feedback (session/feedback).
 * ============================================================================ */

#define YANDEX_SESSION_TRACK_URL_MAX 255
#define YANDEX_SESSION_TRACK_TITLE_MAX 128
#define YANDEX_SESSION_TRACK_ARTIST_MAX 128
#define YANDEX_SESSION_TRACK_ALBUM_MAX 128
#define YANDEX_SESSION_TRACK_ID_MAX 63

typedef enum {
    YANDEX_SESSION_IDLE = 0,
    YANDEX_SESSION_CREATING,      /* session/new в прогрессе */
    YANDEX_SESSION_READY,         /* сессия активна, можно забирать треки */
    YANDEX_SESSION_EXHAUSTED,     /* треки в роторе закончились */
    YANDEX_SESSION_FAILED,        /* ошибка сессии */
} yandex_session_state_t;

typedef enum {
    YANDEX_SESSION_ERROR_NONE = 0,
    YANDEX_SESSION_ERROR_NETWORK,
    YANDEX_SESSION_ERROR_SERVER,
    YANDEX_SESSION_ERROR_AUTH,    /* токен недействителен, нужно ре-аторизоваться */
} yandex_session_error_t;

typedef struct {
    char url[YANDEX_SESSION_TRACK_URL_MAX + 1];
    char title[YANDEX_SESSION_TRACK_TITLE_MAX + 1];
    char artist[YANDEX_SESSION_TRACK_ARTIST_MAX + 1];
    char album[YANDEX_SESSION_TRACK_ALBUM_MAX + 1];
    char track_id[YANDEX_SESSION_TRACK_ID_MAX + 1];
} yandex_session_track_t;

typedef struct {
    yandex_session_state_t state;
    yandex_session_error_t error;
    int tracks_remaining;         /* сколько треков осталось в роторе (<0 если неизвестно) */
} yandex_session_status_t;

/* Создать новую сессию ротора. Требует действительного OAuth токена. */
bool yandex_session_create(void);

/* Получить следующий трек из ротора. Возвращает true если трек получен. */
bool yandex_session_next_track(yandex_session_track_t *track);

/* Отправить feedback о проигранном треке (like/dislike/skip). */
bool yandex_session_feedback(const char *track_id, bool liked);

/* Получить статус сессии. */
yandex_session_status_t yandex_session_get_status(void);

/* Проверить, активна ли сессия. */
bool yandex_session_is_active(void);

/* Остановить сессию и очистить состояние. */
void yandex_session_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* YANDEX_SESSION_H */
