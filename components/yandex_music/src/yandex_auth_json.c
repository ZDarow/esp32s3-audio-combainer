#include "yandex_auth.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ============================================================================
 * Простой парсер JSON для ответов OAuth Яндекса.
 * Чистый C, без ESP-IDF — полностью тестируема на хосте.
 * ============================================================================ */

/* Пропустить пробельные символы. */
static const char *json_skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

/* Ожидать конкретный символ, вернуть указатель за ним или NULL. */
static const char *json_expect(const char *p, char c)
{
    p = json_skip_ws(p);
    if (*p != c) return NULL;
    return p + 1;
}

/* Скопировать строковое значение JSON в буфер. Обрабатывает escaped символы. */
static bool json_copy_string(const char **pp, char *out, size_t out_size)
{
    const char *p = json_skip_ws(*pp);
    if (*p != '"') return false;
    p++;

    size_t i = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            switch (*p) {
                case '"': out[i] = '"'; break;
                case '\\': out[i] = '\\'; break;
                case '/': out[i] = '/'; break;
                case 'b': out[i] = '\b'; break;
                case 'f': out[i] = '\f'; break;
                case 'n': out[i] = '\n'; break;
                case 'r': out[i] = '\r'; break;
                case 't': out[i] = '\t'; break;
                default: out[i] = *p; break;
            }
        } else {
            out[i] = *p;
        }
        p++;
        i++;
        if (i >= out_size - 1U) return false; /* буфер переполнен */
    }
    if (*p != '"') return false;
    p++; /* закрывающая кавычка */
    out[i] = '\0';
    *pp = p;
    return true;
}

/* Прочитать беззнаковое целое из JSON. */
static bool json_read_uint(const char **pp, uint32_t *out)
{
    const char *p = json_skip_ws(*pp);
    if (*p < '0' || *p > '9') return false;
    uint32_t val = 0;
    while (*p >= '0' && *p <= '9') {
        val = val * 10U + (uint32_t)(*p - '0');
        p++;
    }
    *out = val;
    *pp = p;
    return true;
}

/* Пропустить значение JSON (пропускаем объекты, массивы, строки, числа). */
static bool json_skip_value(const char **pp)
{
    const char *p = json_skip_ws(*pp);
    char dummy[16];
    switch (*p) {
        case '"': {
            /* строка */
            if (!json_copy_string(&p, dummy, sizeof(dummy))) return false;
            break;
        }
        case '{': {
            /* объект */
            p++;
            p = json_skip_ws(p);
            if (*p == '}') { p++; break; }
            while (1) {
                if (!json_copy_string(&p, dummy, sizeof(dummy))) return false;
                p = json_expect(p, ':');
                if (!p) return false;
                if (!json_skip_value(&p)) return false;
                p = json_skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p == '}') { p++; break; }
                return false;
            }
            break;
        }
        case '[': {
            /* массив */
            p++;
            p = json_skip_ws(p);
            if (*p == ']') { p++; break; }
            while (1) {
                if (!json_skip_value(&p)) return false;
                p = json_skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p == ']') { p++; break; }
                return false;
            }
            break;
        }
        case 't': case 'f': case 'n':
            if (strncmp(p, "true", 4) == 0) p += 4;
            else if (strncmp(p, "false", 5) == 0) p += 5;
            else if (strncmp(p, "null", 4) == 0) p += 4;
            else return false;
            break;
        default:
            if ((*p >= '0' && *p <= '9') || *p == '-') {
                while (*p && (*p == '-' || *p == '+' || *p == '.' || (*p >= '0' && *p <= '9') || *p == 'e' || *p == 'E')) p++;
            } else {
                return false;
            }
            break;
    }
    *pp = p;
    return true;
}

/* ============================================================================
 * yandex_auth_parse_device_code
 * ============================================================================ */

bool yandex_auth_parse_device_code(const char *json, yandex_auth_device_code_t *code)
{
    if (json == NULL || code == NULL) return false;

    const char *p = json_skip_ws(json);
    if (*p != '{') return false;
    p++;

    bool saw_device_code = false, saw_user_code = false;
    bool saw_verification_url = false, saw_expires_in = false, saw_interval = false;

    p = json_skip_ws(p);
    if (*p == '}') return false; /* пустой объект */

    while (1) {
        /* ключ */
        char key[64];
        if (!json_copy_string(&p, key, sizeof(key))) return false;
        p = json_expect(p, ':');
        if (!p) return false;

        if (strcmp(key, "device_code") == 0) {
            if (!json_copy_string(&p, code->device_code, sizeof(code->device_code))) return false;
            saw_device_code = true;
        } else if (strcmp(key, "user_code") == 0) {
            if (!json_copy_string(&p, code->user_code, sizeof(code->user_code))) return false;
            saw_user_code = true;
        } else if (strcmp(key, "verification_url") == 0) {
            if (!json_copy_string(&p, code->verification_url, sizeof(code->verification_url))) return false;
            saw_verification_url = true;
        } else if (strcmp(key, "expires_in") == 0) {
            if (!json_read_uint(&p, &code->expires_in_s)) return false;
            saw_expires_in = true;
        } else if (strcmp(key, "interval") == 0) {
            if (!json_read_uint(&p, &code->interval_s)) return false;
            saw_interval = true;
        } else {
            if (!json_skip_value(&p)) return false;
        }

        p = json_skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == '}') { p++; break; }
        return false;
    }

    return saw_device_code && saw_user_code && saw_verification_url &&
           saw_expires_in && saw_interval;
}

/* ============================================================================
 * yandex_auth_parse_token
 * ============================================================================ */

yandex_auth_token_result_t yandex_auth_parse_token(const char *json, char *token,
                                                   size_t token_size)
{
    if (json == NULL || token == NULL || token_size == 0) {
        return YANDEX_AUTH_TOKEN_INVALID;
    }

    const char *p = json_skip_ws(json);
    if (*p != '{') return YANDEX_AUTH_TOKEN_INVALID;
    p++;

    /* Сначала ищем поля ошибки — они имеют приоритет. */
    bool has_error = false;
    char error_desc[128] = {0};

    p = json_skip_ws(p);
    if (*p == '}') return YANDEX_AUTH_TOKEN_INVALID;

    while (1) {
        char key[64];
        if (!json_copy_string(&p, key, sizeof(key))) return YANDEX_AUTH_TOKEN_INVALID;
        p = json_expect(p, ':');
        if (!p) return YANDEX_AUTH_TOKEN_INVALID;

        if (strcmp(key, "error") == 0) {
            char err_val[64];
            if (!json_copy_string(&p, err_val, sizeof(err_val))) return YANDEX_AUTH_TOKEN_INVALID;
            has_error = true;
            strncpy(error_desc, err_val, sizeof(error_desc) - 1);
        } else if (strcmp(key, "error_description") == 0) {
            char desc[256];
            if (!json_copy_string(&p, desc, sizeof(desc))) return YANDEX_AUTH_TOKEN_INVALID;
            strncpy(error_desc, desc, sizeof(error_desc) - 1);
        } else if (strcmp(key, "access_token") == 0) {
            if (!json_copy_string(&p, token, token_size)) return YANDEX_AUTH_TOKEN_INVALID;
        } else {
            if (!json_skip_value(&p)) return YANDEX_AUTH_TOKEN_INVALID;
        }

        p = json_skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == '}') { p++; break; }
        return YANDEX_AUTH_TOKEN_INVALID;
    }

    /* Если была ошибка — возвращаем соответствующий результат. */
    if (has_error) {
        if (strstr(error_desc, "slow_down") != NULL) {
            return YANDEX_AUTH_TOKEN_SLOW_DOWN;
        }
        if (strstr(error_desc, "authorization_pending") != NULL) {
            return YANDEX_AUTH_TOKEN_PENDING;
        }
        if (strstr(error_desc, "access_denied") != NULL) {
            return YANDEX_AUTH_TOKEN_DENIED;
        }
        if (strstr(error_desc, "expired_token") != NULL ||
            strstr(error_desc, "expired") != NULL) {
            return YANDEX_AUTH_TOKEN_EXPIRED;
        }
        return YANDEX_AUTH_TOKEN_INVALID;
    }

    /* Если токена нет и нет ошибки — pending. */
    if (token[0] == '\0') {
        return YANDEX_AUTH_TOKEN_PENDING;
    }

    return YANDEX_AUTH_TOKEN_OK;
}