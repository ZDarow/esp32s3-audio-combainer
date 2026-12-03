#ifndef AUDIO_SOURCE_MANAGER_H
#define AUDIO_SOURCE_MANAGER_H

#include "audio_source.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Безопасное обнуление буфера с паролем/токеном (volatile предотвращает
   удаление компилятором как "мёртвого кода"). */
void secure_zero(void *memory, size_t size);

/* Менеджер активного аудиоисточника. Гарантирует, что в любой момент
   играет не более одного источника. */
typedef struct {
    audio_source_t active_source;
} audio_source_manager_t;

/* Инициализировать менеджер (активный источник = NONE). */
void audio_source_manager_init(audio_source_manager_t *manager);

/* Попытаться запустить источник. Возвращает BUSY, если уже активен другой. */
audio_source_result_t audio_source_manager_start(audio_source_manager_t *manager,
                                                 audio_source_t source);

/* Остановить источник. Возвращает BUSY, если запрашиваемый не активен. */
audio_source_result_t audio_source_manager_stop(audio_source_manager_t *manager,
                                                audio_source_t source);

/* Получить текущий активный источник. */
audio_source_t audio_source_manager_active(const audio_source_manager_t *manager);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_SOURCE_MANAGER_H */