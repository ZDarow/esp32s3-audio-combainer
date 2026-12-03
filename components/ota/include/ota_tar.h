#ifndef OTA_TAR_H
#define OTA_TAR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * OTA Tar Parser.
 *
 * Потоковый парсер tar-архивов для обновления веб-ассетов (HTML, JS, CSS)
 * отдельно от прошивки. Позволяет обновлять веб-интерфейс без перепрошивки
 * всего устройства.
 * ============================================================================ */

/* Заголовок tar-записи (512 байт). */
#define OTA_TAR_HEADER_SIZE 512
#define OTA_TAR_BLOCK_SIZE 512

/* Типы записей tar. */
#define OTA_TAR_TYPE_REGULAR '0'
#define OTA_TAR_TYPE_DIR     '5'

typedef struct {
    char name[100];       /* Имя файла */
    char mode[8];         /* Права доступа */
    char uid[8];          /* Владелец */
    char gid[8];          /* Группа */
    char size[12];        /* Размер в восьмеричной системе */
    char mtime[12];       /* Время модификации */
    char chksum[8];       /* Контрольная сумма */
    char typeflag;        /* Тип записи */
    char linkname[100];   /* Имя цели ссылки */
    char magic[6];        /* "ustar" */
    char version[2];      /* Версия формата */
    char uname[32];       /* Имя владельца */
    char gname[32];       /* Имя группы */
    char devmajor[8];     /* Старший номер устройства */
    char devminor[8];     /* Младший номер устройства */
    char prefix[155];     /* Префикс пути */
    char padding[12];     /* Выравнивание до 512 байт */
} ota_tar_header_t;

/* Результаты парсинга tar. */
typedef enum {
    OTA_TAR_OK = 0,
    OTA_TAR_ERR_INVALID_HEADER,   /* Неверный заголовок записи */
    OTA_TAR_ERR_END_OF_ARCHIVE,   /* Конец архива (две пустые записи) */
    OTA_TAR_ERR_UNSUPPORTED_TYPE, /* Неподдерживаемый тип записи */
    OTA_TAR_ERR_READ_ERROR,       /* Ошибка чтения */
    OTA_TAR_ERR_INVALID_ARG,      /* Неверный аргумент */
} ota_tar_err_t;

/* Callback для обработки найденного файла в архиве.
 * name — имя файла, size — размер, data — указатель на данные,
 * user_ctx — пользовательский контекст. */
typedef bool (*ota_tar_file_callback_t)(const char *name, uint32_t size,
                                         const uint8_t *data, void *user_ctx);

/* Распарсить tar-архив из буфера и вызвать callback для каждого файла.
 * data — указатель на начало архива, size — размер буфера.
 * callback — функция обратного вызова для каждого файла.
 * user_ctx — пользовательский контекст, передаваемый в callback.
 * Возвращает OTA_TAR_OK при успехе. */
ota_tar_err_t ota_tar_parse(const uint8_t *data, size_t size,
                            ota_tar_file_callback_t callback, void *user_ctx);

/* Извлечь размер файла из octal-представления в tar-заголовке. */
uint32_t ota_tar_parse_size(const char *size_field);

/* Проверить, является ли запись директорией. */
bool ota_tar_is_dir(char typeflag);

#ifdef __cplusplus
}
#endif

#endif /* OTA_TAR_H */