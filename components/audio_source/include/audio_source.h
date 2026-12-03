#ifndef AUDIO_SOURCE_H
#define AUDIO_SOURCE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Типы аудиоисточников. При добавлении нового источника не перенумеровывать
   существующие — сохранённые настройки могут содержать старые индексы. */
typedef enum {
    AUDIO_SOURCE_NONE = 0,
    AUDIO_SOURCE_INTERNET_RADIO,   /* HTTP поток через audio_pipeline      */
    AUDIO_SOURCE_DLNA,             /* DLNA MediaRenderer (SOAP/UPnP)       */
    AUDIO_SOURCE_YANDEX,           /* Яндекс.Музыка (P4, ротор API)        */
    AUDIO_SOURCE_FILE,             /* Файл с USB/SD (P5+)                  */
    AUDIO_SOURCE_FM,               /* FM тюнер (P5+)                       */
    AUDIO_SOURCE_BLUETOOTH,        /* Bluetooth A2DP (P5+)                 */
} audio_source_t;

/* Истина для источников, которые являются файловой системой с браузером. */
static inline bool audio_source_is_files(audio_source_t source)
{
    return source == AUDIO_SOURCE_FILE;
}

/* Истина для источников, которые являются плоским списком станций. */
static inline bool audio_source_is_stations(audio_source_t source)
{
    return source == AUDIO_SOURCE_INTERNET_RADIO ||
           source == AUDIO_SOURCE_DLNA ||
           source == AUDIO_SOURCE_YANDEX;
}

typedef enum {
    AUDIO_SOURCE_OK = 0,
    AUDIO_SOURCE_BUSY,            /* Другой источник уже активен          */
    AUDIO_SOURCE_INVALID_ARGUMENT,
} audio_source_result_t;

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_SOURCE_H */