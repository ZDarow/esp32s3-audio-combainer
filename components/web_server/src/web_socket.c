#include "web_socket.h"

#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "audio_pipeline.h"
#include "settings.h"
#include "wifi_sta.h"
#include "yandex_auth.h"
#include "yandex_session.h"

/* Локальные объявления функций из main/audio_player.c
   (избегаем циклической зависимости main -> web_server) */
esp_err_t audio_player_start_test_tone(void);
esp_err_t audio_player_stop_test_tone(void);
bool audio_player_is_test_tone_active(void);

static const char *TAG = "ws_server";

static httpd_handle_t s_ws_server = NULL;
static int s_client_count = 0;
static void *s_pipeline = NULL;
#define WS_MAX_CLIENTS 6

/* Дескрипторы клиентских сокетов WebSocket для broadcast */
static int s_ws_client_fds[WS_MAX_CLIENTS] = { -1, -1, -1, -1, -1, -1 };

/* Текущие настройки (загружаются из NVS) */
static settings_t s_web_settings;

/* ============================================================================
 * Безопасность веб-UI
 * ============================================================================ */

/* Безопасное обнуление буфера с паролем/командой (volatile предотвращает
   удаление компилятором как "мёртвого кода"). */
void ws_secure_zero(void *memory, size_t size)
{
    volatile unsigned char *bytes = (volatile unsigned char *)memory;
    while (size-- > 0U) {
        *bytes++ = 0U;
    }
}

/* Валидация имени файла — защита от path traversal.
 * Возвращает true если имя безопасно. */
bool ws_validate_filename(const char *filename)
{
    if (filename == NULL || filename[0] == '\0') return false;

    /* Запрет на абсолютные пути */
    if (filename[0] == '/') return false;

    /* Запрет на traversal через .. */
    if (strstr(filename, "..") != NULL) return false;

    /* Запрет на null-байты */
    if (strchr(filename, '\0') != filename + strlen(filename)) return false;

    /* Запрет на зарезервированные имена */
    if (strcmp(filename, ".") == 0 || strcmp(filename, "..") == 0) return false;

    /* Разрешены только алфавитно-цифровые символы, точка, подчёркивание, дефис */
    for (const char *p = filename; *p; p++) {
        if (!((*p >= 'a' && *p <= 'z') ||
              (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9') ||
              *p == '.' || *p == '_' || *p == '-')) {
            return false;
        }
    }

    return true;
}

/* Проверка лимита клиентов. Возвращает true если можно принять нового. */
bool ws_can_accept_client(void)
{
    return s_client_count < WS_MAX_CLIENTS;
}

/* Увеличить счётчик клиентов. */
void ws_client_add(void)
{
    if (s_client_count < WS_MAX_CLIENTS) s_client_count++;
}

/* Уменьшить счётчик клиентов. */
void ws_client_remove(void)
{
    if (s_client_count > 0) s_client_count--;
}

/* Получить текущее число клиентов. */
int ws_client_count(void)
{
    return s_client_count;
}

/* Добавить клиентский сокет WebSocket для broadcast */
static void ws_add_client_fd(int fd)
{
    for (int i = 0; i < WS_MAX_CLIENTS; i++) {
        if (s_ws_client_fds[i] < 0) {
            s_ws_client_fds[i] = fd;
            ESP_LOGD(TAG, "Добавлен WebSocket клиент fd=%d в слот %d", fd, i);
            return;
        }
    }
    ESP_LOGW(TAG, "Не удалось добавить WebSocket клиент fd=%d — все слоты заняты", fd);
}

/* Удалить клиентский сокет WebSocket */
static void ws_remove_client_fd(int fd)
{
    for (int i = 0; i < WS_MAX_CLIENTS; i++) {
        if (s_ws_client_fds[i] == fd) {
            s_ws_client_fds[i] = -1;
            ESP_LOGD(TAG, "Удалён WebSocket клиент fd=%d из слота %d", fd, i);
            return;
        }
    }
}

/* Отправить текстовое WebSocket сообщение всем подключённым клиентам */
static int ws_broadcast_text(const char *data, size_t len)
{
    if (s_ws_server == NULL || data == NULL || len == 0) return 0;

    int sent = 0;
    for (int i = 0; i < WS_MAX_CLIENTS; i++) {
        int fd = s_ws_client_fds[i];
        if (fd < 0) continue;

        httpd_ws_frame_t resp_pkt;
        memset(&resp_pkt, 0, sizeof(resp_pkt));
        resp_pkt.type = HTTPD_WS_TYPE_TEXT;
        resp_pkt.payload = (uint8_t *)data;
        resp_pkt.len = len;

        esp_err_t ret = httpd_ws_send_frame_async(s_ws_server, fd, &resp_pkt);
        if (ret == ESP_OK) {
            sent++;
        } else {
            ESP_LOGD(TAG, "Не удалось отправить WebSocket клиенту fd=%d: %s", fd, esp_err_to_name(ret));
            ws_remove_client_fd(fd);
        }
    }
    return sent;
}
esp_err_t ws_server_set_pipeline(void *pipeline)
{
    if (pipeline == NULL) return ESP_ERR_INVALID_ARG;
    s_pipeline = pipeline;
    ESP_LOGI(TAG, "Дескриптор аудиопайплайна установлен в веб-сервер");
    return ESP_OK;
}

/* ============================================================================
 * Внутренние хелперы сериализации JSON
 * ============================================================================ */

/* Экранировать строку для JSON (заменить спецсимволы). */
static size_t json_escape(const char *in, char *out, size_t out_size)
{
    size_t i = 0, j = 0;
    while (in[i] && j < out_size - 1) {
        switch (in[i]) {
            case '"':  out[j++] = '\\'; out[j++] = '"'; break;
            case '\\': out[j++] = '\\'; out[j++] = '\\'; break;
            case '\n': out[j++] = '\\'; out[j++] = 'n'; break;
            case '\r': out[j++] = '\\'; out[j++] = 'r'; break;
            case '\t': out[j++] = '\\'; out[j++] = 't'; break;
            default:   out[j++] = in[i]; break;
        }
        i++;
    }
    out[j] = '\0';
    return j;
}

/* ============================================================================
 * Сериализация секций в JSON
 * ============================================================================ */

int ws_serialize_player(const web_player_snapshot_t *player,
                        char *out, size_t out_size)
{
    if (player == NULL || out == NULL || out_size == 0) return -1;

    char title[128], artist[128], album[128], url[256];
    json_escape(player->track_title, title, sizeof(title));
    json_escape(player->track_artist, artist, sizeof(artist));
    json_escape(player->track_album, album, sizeof(album));
    json_escape(player->track_url, url, sizeof(url));

    int len = snprintf(out, out_size,
        "{\"section\":\"player\",\"playing\":%s,\"paused\":%s,\"volume\":%d,"
        "\"position_ms\":%" PRIu32 ",\"title\":\"%s\",\"artist\":\"%s\","
        "\"album\":\"%s\",\"url\":\"%s\"}",
        player->is_playing ? "true" : "false",
        player->is_paused ? "true" : "false",
        player->volume,
        player->position_ms,
        title, artist, album, url);
    return len;
}

int ws_serialize_wifi(const web_wifi_snapshot_t *wifi,
                      char *out, size_t out_size)
{
    if (wifi == NULL || out == NULL || out_size == 0) return -1;

    char ssid[64], ip[16];
    json_escape(wifi->ssid, ssid, sizeof(ssid));
    json_escape(wifi->ip, ip, sizeof(ip));

    int len = snprintf(out, out_size,
        "{\"section\":\"wifi\",\"connected\":%s,\"ssid\":\"%s\","
        "\"ip\":\"%s\",\"rssi\":%d}",
        wifi->connected ? "true" : "false",
        ssid, ip, wifi->rssi);
    return len;
}

int ws_serialize_settings(const web_settings_snapshot_t *settings,
                          char *out, size_t out_size)
{
    if (settings == NULL || out == NULL || out_size == 0) return -1;

    int len = snprintf(out, out_size,
        "{\"section\":\"settings\",\"brightness\":%d,\"language\":%d,"
        "\"sleep_timer\":%s,\"sleep_minutes\":%" PRIu32 "}",
        settings->brightness, settings->language,
        settings->sleep_timer ? "true" : "false",
        settings->sleep_minutes);
    return len;
}

int ws_serialize_capabilities(const web_capabilities_snapshot_t *caps,
                              char *out, size_t out_size)
{
    if (caps == NULL || out == NULL || out_size == 0) return -1;

    int len = snprintf(out, out_size,
        "{\"section\":\"capabilities\",\"internet_radio\":%s,\"dlna\":%s,"
        "\"yandex_music\":%s,\"file_playback\":%s,\"fm\":%s,"
        "\"bluetooth\":%s,\"max_volume\":%d}",
        caps->supports_internet_radio ? "true" : "false",
        caps->supports_dlna ? "true" : "false",
        caps->supports_yandex_music ? "true" : "false",
        caps->supports_file_playback ? "true" : "false",
        caps->supports_fm ? "true" : "false",
        caps->supports_bluetooth ? "true" : "false",
        caps->max_volume);
    return len;
}

int ws_serialize_list_count(size_t count, char *out, size_t out_size)
{
    if (out == NULL || out_size == 0) return -1;

    int len = snprintf(out, out_size,
        "{\"section\":\"list\",\"count\":%u}", (unsigned int)count);
    return len;
}

/* ============================================================================
 * Веб-страницы и ассеты (встроенные в прошивку как строки).
 * ============================================================================ */

/* Главная страница веб-интерфейса. */
static const char index_html[] =
    "<!DOCTYPE html>\n"
    "<html lang=\"ru\">\n"
    "<head>\n"
    "  <meta charset=\"UTF-8\">\n"
    "  <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n"
    "  <title>ESP32-S3 Audio Combainer</title>\n"
    "  <link rel=\"stylesheet\" href=\"/static/css/style.css\">\n"
    "</head>\n"
    "<body>\n"
    "  <div class=\"container\">\n"
    "    <h1>📻 ESP32-S3 Audio Combainer</h1>\n"
    "\n"
    "    <div class=\"card\">\n"
    "      <h2>Статус проигрывателя</h2>\n"
    "      <div id=\"player-status\">Загрузка...</div>\n"
    "      <div class=\"controls\">\n"
    "        <button onclick=\"sendCommand('play')\">▶ Воспроизвести</button>\n"
    "        <button onclick=\"sendCommand('pause')\">⏸ Пауза</button>\n"
    "        <button onclick=\"sendCommand('stop')\">⏹ Стоп</button>\n"
    "      </div>\n"
    "      <div class=\"volume\">\n"
    "        <label>Громкость: <span id=\"volume-val\">80</span>%</label>\n"
    "        <input type=\"range\" id=\"volume-slider\" min=\"0\" max=\"100\" value=\"80\">\n"
    "      </div>\n"
    "    </div>\n"
    "\n"
    "    <div class=\"card\">\n"
    "      <h2>Wi-Fi</h2>\n"
    "      <div id=\"wifi-status\">Загрузка...</div>\n"
    "    </div>\n"
    "\n"
    "    <div class=\"card\">\n"
    "      <h2>DLNA MediaRenderer</h2>\n"
    "      <p>Устройство доступно в сети как DLNA MediaRenderer.</p>\n"
    "      <p>Используйте BubbleUPnP, foobar2000 или любой DLNA-контроллер.</p>\n"
    "    </div>\n"
    "\n"
    "    <div class=\"card\">\n"
    "      <h2>Яндекс.Музыка</h2>\n"
    "      <div id=\"yandex-status\">Загрузка...</div>\n"
    "    </div>\n"
    "  </div>\n"
    "  <script src=\"/static/js/app.js\"></script>\n"
    "</body>\n"
    "</html>\n";

static const char style_css[] =
    "* { box-sizing: border-box; margin: 0; padding: 0; }\n"
    "body { font-family: system-ui, -apple-system, sans-serif; background: #f5f5f7; color: #333; }\n"
    ".container { max-width: 600px; margin: 2rem auto; padding: 0 1rem; }\n"
    "h1 { color: #1a1a1a; margin-bottom: 1.5rem; }\n"
    "h2 { color: #4a4a4a; margin-bottom: 0.8rem; font-size: 1.1rem; }\n"
    ".card { background: #fff; border-radius: 12px; padding: 1.5rem; margin-bottom: 1rem; box-shadow: 0 2px 8px rgba(0,0,0,0.08); }\n"
    ".controls { display: flex; gap: 0.5rem; margin-bottom: 1rem; }\n"
    ".controls button { flex: 1; padding: 0.75rem; border: none; border-radius: 8px; background: #2563eb; color: #fff; font-size: 0.95rem; cursor: pointer; }\n"
    ".controls button:hover { background: #1d4ed8; }\n"
    ".volume { margin-top: 1rem; }\n"
    ".volume label { display: block; margin-bottom: 0.5rem; font-weight: 500; }\n"
    ".volume input { width: 100%; }\n"
    "#player-status, #wifi-status, #yandex-status { padding: 0.75rem; background: #f3f4f6; border-radius: 8px; margin-top: 0.5rem; font-size: 0.9rem; }\n";

static const char app_js[] =
    "async function fetchStatus() {\n"
    "  try {\n"
    "    const resp = await fetch('/api/status');\n"
    "    const data = await resp.json();\n"
    "    \n"
    "    document.getElementById('player-status').innerHTML =\n"
    "      '<strong>Состояние:</strong> ' + (data.player?.playing ? 'Играет' : data.player?.paused ? 'Пауза' : 'Остановлен') +\n"
    "      '<br><strong>Громкость:</strong> ' + data.player?.volume + '%' +\n"
    "      '<br><strong>Трек:</strong> ' + (data.player?.title || '—');\n"
    "    \n"
    "    document.getElementById('volume-val').textContent = data.player?.volume || 0;\n"
    "    document.getElementById('volume-slider').value = data.player?.volume || 0;\n"
    "    \n"
    "    document.getElementById('wifi-status').innerHTML =\n"
    "      '<strong>Подключён:</strong> ' + (data.wifi?.connected ? 'Да' : 'Нет') +\n"
    "      (data.wifi?.ip ? '<br><strong>IP:</strong> ' + data.wifi.ip : '');\n"
    "    \n"
    "    document.getElementById('yandex-status').innerHTML =\n"
    "      '<strong>Статус:</strong> ' + (data.yandex?.authorized ? 'Авторизован' : 'Не авторизован');\n"
    "  } catch (e) {\n"
    "    console.error('Ошибка загрузки статуса:', e);\n"
    "  }\n"
    "}\n"
    "\n"
    "async function sendCommand(cmd) {\n"
    "  try {\n"
    "    await fetch('/api/command/' + cmd, { method: 'POST' });\n"
    "    setTimeout(fetchStatus, 500);\n"
    "  } catch (e) {\n"
    "    console.error('Ошибка команды:', e);\n"
    "  }\n"
    "}\n"
    "\n"
    "document.getElementById('volume-slider').addEventListener('input', async (e) => {\n"
    "  const vol = e.target.value;\n"
    "  document.getElementById('volume-val').textContent = vol;\n"
    "  try {\n"
    "    await fetch('/api/command/set_volume?vol=' + vol, { method: 'POST' });\n"
    "  } catch (e) { console.error('Ошибка громкости:', e); }\n"
    "});\n"
    "\n"
    "fetchStatus();\n"
    "setInterval(fetchStatus, 5000);\n";

/* ============================================================================
 * Предварительное объявление WebSocket обработчика
 * ============================================================================ */

static esp_err_t ws_handler(httpd_req_t *req);

/* ============================================================================
 * URI обработчики HTTP сервера
 * ============================================================================ */

/* Обработчик главной страницы. */
static esp_err_t index_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, index_html, strlen(index_html));
    return ESP_OK;
}

/* Обработчик CSS. */
static esp_err_t css_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/css");
    httpd_resp_send(req, style_css, strlen(style_css));
    return ESP_OK;
}

/* Обработчик JS. */
static esp_err_t js_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/javascript");
    httpd_resp_send(req, app_js, strlen(app_js));
    return ESP_OK;
}

/* Обработчик API статуса. */
static esp_err_t api_status_handler(httpd_req_t *req)
{
    if (s_pipeline == NULL) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, "{\"error\":\"pipeline_not_set\"}", 24);
        return ESP_OK;
    }

    audio_state_t state;
    int volume = 0;
    uint32_t position_ms = 0;

    audio_pipeline_get_state(s_pipeline, &state);
    audio_pipeline_get_volume(s_pipeline, &volume);
    audio_pipeline_get_position(s_pipeline, &position_ms);

    /* Получить настройки из NVS */
    settings_get(&s_web_settings);

    /* Получить IP и SSID Wi-Fi */
    esp_ip4_addr_t ip_addr;
    bool wifi_connected = app_wifi_is_connected();
    char ip_str[16] = "0.0.0.0";
    char ssid_str[64] = "—";
    if (wifi_connected && app_wifi_get_ip(&ip_addr) == ESP_OK) {
        snprintf(ip_str, sizeof(ip_str), IPSTR, IP2STR(&ip_addr));
    }

    char json[512];
    int len = snprintf(json, sizeof(json),
        "{\"player\":{\"playing\":%s,\"paused\":%s,\"volume\":%d,\"position_ms\":%lu,\"title\":\"KEXP Seattle\",\"artist\":\"—\",\"album\":\"—\",\"url\":\"\"},"
        "\"wifi\":{\"connected\":%s,\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":-42},"
        "\"settings\":{\"brightness\":%d,\"language\":%d,\"sleep_timer\":%s,\"sleep_minutes\":%lu},"
        "\"capabilities\":{\"internet_radio\":true,\"dlna\":true,\"yandex_music\":true,\"file_playback\":false,\"fm\":false,\"bluetooth\":false,\"max_volume\":100},"
        "\"list\":{\"count\":0}}",
        state == AUDIO_STATE_PLAYING ? "true" : "false",
        state == AUDIO_STATE_PAUSED ? "true" : "false",
        volume, (unsigned long)position_ms,
        wifi_connected ? "true" : "false",
        ssid_str, ip_str,
        s_web_settings.brightness, s_web_settings.language,
        s_web_settings.sleep_timer ? "true" : "false",
        (unsigned long)s_web_settings.sleep_minutes);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json, len);
    return ESP_OK;
}

/* Обработчик API команд. */
static esp_err_t api_command_handler(httpd_req_t *req)
{
    if (s_pipeline == NULL) {
        ESP_LOGW(TAG, "Аудиопайплайн не установлен в веб-сервере");
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, "{\"ok\":false,\"error\":\"pipeline_not_set\"}", 42);
        return ESP_OK;
    }

    /* Определить команду по URI */
    const char *uri = req->uri;
    esp_err_t ret = ESP_OK;

    if (strstr(uri, "/api/command/play") != NULL) {
        ret = audio_pipeline_play(s_pipeline);
        ESP_LOGI(TAG, "Команда play: %s", esp_err_to_name(ret));
    } else if (strstr(uri, "/api/command/pause") != NULL) {
        ret = audio_pipeline_pause(s_pipeline);
        ESP_LOGI(TAG, "Команда pause: %s", esp_err_to_name(ret));
    } else if (strstr(uri, "/api/command/stop") != NULL) {
        ret = audio_pipeline_stop(s_pipeline);
        ESP_LOGI(TAG, "Команда stop: %s", esp_err_to_name(ret));
    } else if (strstr(uri, "/api/command/set_volume") != NULL) {
        /* Парсить query parameter vol=X */
        char query_buf[64] = {0};
        size_t query_len = httpd_req_get_url_query_len(req) + 1;
        if (query_len > 1 && query_len <= sizeof(query_buf)) {
            if (httpd_req_get_url_query_str(req, query_buf, sizeof(query_buf)) == ESP_OK) {
                char vol_param[8] = {0};
                if (httpd_query_key_value(query_buf, "vol", vol_param, sizeof(vol_param)) == ESP_OK) {
                    int vol = atoi(vol_param);
                    if (vol >= 0 && vol <= 100) {
                        ret = audio_pipeline_set_volume(s_pipeline, vol);
                        ESP_LOGI(TAG, "Команда set_volume=%d: %s", vol, esp_err_to_name(ret));
                        /* Сохраняем громкость в настройки */
                        if (ret == ESP_OK) {
                            settings_get(&s_web_settings);
                            s_web_settings.volume = vol;
                            settings_set(&s_web_settings);
                        }
                    } else {
                        ESP_LOGW(TAG, "Неверное значение громкости: %s", vol_param);
                        httpd_resp_set_type(req, "application/json");
                        httpd_resp_send(req, "{\"ok\":false,\"error\":\"invalid_volume\"}", 41);
                        return ESP_OK;
                    }
                }
            }
        }
    } else if (strstr(uri, "/api/command/set_brightness") != NULL) {
        char query_buf[64] = {0};
        size_t query_len = httpd_req_get_url_query_len(req) + 1;
        if (query_len > 1 && query_len <= sizeof(query_buf)) {
            if (httpd_req_get_url_query_str(req, query_buf, sizeof(query_buf)) == ESP_OK) {
                char val_param[8] = {0};
                if (httpd_query_key_value(query_buf, "val", val_param, sizeof(val_param)) == ESP_OK) {
                    int val = atoi(val_param);
                    if (val >= 0 && val <= 100) {
                        settings_get(&s_web_settings);
                        s_web_settings.brightness = val;
                        ret = settings_set(&s_web_settings);
                        ESP_LOGI(TAG, "Команда set_brightness=%d: %s", val, esp_err_to_name(ret));
                    } else {
                        ESP_LOGW(TAG, "Неверное значение яркости: %s", val_param);
                        httpd_resp_set_type(req, "application/json");
                        httpd_resp_send(req, "{\"ok\":false,\"error\":\"invalid_brightness\"}", 42);
                        return ESP_OK;
                    }
                }
            }
        }
    } else if (strstr(uri, "/api/command/set_language") != NULL) {
        char query_buf[64] = {0};
        size_t query_len = httpd_req_get_url_query_len(req) + 1;
        if (query_len > 1 && query_len <= sizeof(query_buf)) {
            if (httpd_req_get_url_query_str(req, query_buf, sizeof(query_buf)) == ESP_OK) {
                char val_param[8] = {0};
                if (httpd_query_key_value(query_buf, "val", val_param, sizeof(val_param)) == ESP_OK) {
                    int val = atoi(val_param);
                    if (val >= 0 && val <= 1) {
                        settings_get(&s_web_settings);
                        s_web_settings.language = val;
                        ret = settings_set(&s_web_settings);
                        ESP_LOGI(TAG, "Команда set_language=%d: %s", val, esp_err_to_name(ret));
                    } else {
                        ESP_LOGW(TAG, "Неверное значение языка: %s", val_param);
                        httpd_resp_set_type(req, "application/json");
                        httpd_resp_send(req, "{\"ok\":false,\"error\":\"invalid_language\"}", 42);
                        return ESP_OK;
                    }
                }
            }
        }
    } else if (strstr(uri, "/api/command/set_sleep_timer") != NULL) {
        char query_buf[64] = {0};
        size_t query_len = httpd_req_get_url_query_len(req) + 1;
        if (query_len > 1 && query_len <= sizeof(query_buf)) {
            if (httpd_req_get_url_query_str(req, query_buf, sizeof(query_buf)) == ESP_OK) {
                char val_param[8] = {0};
                if (httpd_query_key_value(query_buf, "val", val_param, sizeof(val_param)) == ESP_OK) {
                    int val = atoi(val_param);
                    if (val >= 0) {
                        settings_get(&s_web_settings);
                        s_web_settings.sleep_timer = (val > 0);
                        s_web_settings.sleep_minutes = (uint32_t)val;
                        ret = settings_set(&s_web_settings);
                        ESP_LOGI(TAG, "Команда set_sleep_timer=%d: %s", val, esp_err_to_name(ret));
                    } else {
                        ESP_LOGW(TAG, "Неверное значение таймера сна: %s", val_param);
                        httpd_resp_set_type(req, "application/json");
                        httpd_resp_send(req, "{\"ok\":false,\"error\":\"invalid_sleep_timer\"}", 43);
                        return ESP_OK;
                    }
                }
            }
        }
    } else if (strstr(uri, "/api/yandex/auth/begin") != NULL) {
        /* Начать OAuth Device Flow для Яндекс.Музыки */
        ret = yandex_auth_begin();
        if (ret == ESP_OK) {
            yandex_auth_start_poll_task();
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":true,\"message\":\"OAuth Device Flow started\"}", 45);
        } else if (ret == ESP_ERR_INVALID_STATE && yandex_auth_is_authorized()) {
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":true,\"message\":\"Already authorized\"}", 41);
        } else {
            ESP_LOGE(TAG, "Не удалось начать авторизацию Яндекс.Музыки: %s", esp_err_to_name(ret));
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":false,\"error\":\"auth_begin_failed\"}", 39);
        }
        return ESP_OK;
    } else if (strstr(uri, "/api/yandex/auth/cancel") != NULL) {
        /* Отменить авторизацию */
        ret = yandex_auth_cancel();
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, "{\"ok\":true}", 11);
        return ESP_OK;
    } else if (strstr(uri, "/api/yandex/auth/status") != NULL) {
        /* Статус авторизации и сессии */
        yandex_auth_status_t auth_status = yandex_auth_get_status();
        yandex_session_status_t session_status = yandex_session_get_status();
        char json[256];
        int len = snprintf(json, sizeof(json),
            "{\"authorized\":%s,\"auth_state\":%d,\"auth_error\":%d,\"user_code\":\"%s\","
            "\"session_state\":%d,\"session_error\":%d,\"tracks_remaining\":%d}",
            yandex_auth_is_authorized() ? "true" : "false",
            (int)auth_status.state, (int)auth_status.error, auth_status.user_code,
            (int)session_status.state, (int)session_status.error, session_status.tracks_remaining);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, json, len);
        return ESP_OK;
    } else if (strstr(uri, "/api/yandex/play") != NULL) {
        /* Начать воспроизведение Яндекс.Музыки (задача уже запущена в app_main) */
        if (yandex_auth_is_authorized()) {
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":true,\"message\":\"Yandex Music task running\"}", 46);
        } else {
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":false,\"error\":\"not_authorized\"}", 40);
        }
        return ESP_OK;
    } else if (strstr(uri, "/api/yandex/stop") != NULL) {
        /* Остановить воспроизведение Яндекс.Музыки */
        ret = audio_pipeline_stop(s_pipeline);
        if (ret == ESP_OK) {
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":true}", 11);
        } else {
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":false,\"error\":\"stop_failed\"}", 38);
        }
        return ESP_OK;
    } else if (strstr(uri, "/api/test/tone/start") != NULL) {
        /* Запустить тестовый тон 440 Гц */
        ret = audio_player_start_test_tone();
        if (ret == ESP_OK) {
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":true,\"message\":\"Test tone 440Hz started\"}", 48);
        } else {
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":false,\"error\":\"tone_start_failed\"}", 41);
        }
        return ESP_OK;
    } else if (strstr(uri, "/api/test/tone/stop") != NULL) {
        /* Остановить тестовый тон 440 Гц */
        ret = audio_player_stop_test_tone();
        if (ret == ESP_OK) {
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":true,\"message\":\"Test tone stopped\"}", 41);
        } else {
            httpd_resp_set_type(req, "application/json");
            httpd_resp_send(req, "{\"ok\":false,\"error\":\"tone_stop_failed\"}", 40);
        }
        return ESP_OK;
    } else if (strstr(uri, "/api/test/tone/status") != NULL) {
        /* Статус тестового тона */
        bool active = audio_player_is_test_tone_active();
        char json[64];
        int len = snprintf(json, sizeof(json),
                           "{\"ok\":true,\"active\":%s}", active ? "true" : "false");
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, json, len);
        return ESP_OK;
    } else {
        ESP_LOGW(TAG, "Неизвестная команда: %s", uri);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, "{\"ok\":false,\"error\":\"unknown_command\"}", 40);
        return ESP_OK;
    }

    if (ret != ESP_OK) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, "{\"ok\":false,\"error\":\"pipeline_error\"}", 40);
        return ESP_OK;
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, "{\"ok\":true}", 10);
    return ESP_OK;
}

/* Таблица URI. */
static const httpd_uri_t uri_handlers[] = {
    { .uri = "/", .method = HTTP_GET, .handler = index_handler, .user_ctx = NULL },
    { .uri = "/static/css/style.css", .method = HTTP_GET, .handler = css_handler, .user_ctx = NULL },
    { .uri = "/static/js/app.js", .method = HTTP_GET, .handler = js_handler, .user_ctx = NULL },
    { .uri = "/api/status", .method = HTTP_GET, .handler = api_status_handler, .user_ctx = NULL },
    { .uri = "/api/command/play", .method = HTTP_POST, .handler = api_command_handler, .user_ctx = NULL },
    { .uri = "/api/command/pause", .method = HTTP_POST, .handler = api_command_handler, .user_ctx = NULL },
    { .uri = "/api/command/stop", .method = HTTP_POST, .handler = api_command_handler, .user_ctx = NULL },
    { .uri = "/api/command/set_volume", .method = HTTP_POST, .handler = api_command_handler, .user_ctx = NULL },
    { .uri = "/api/command/set_brightness", .method = HTTP_POST, .handler = api_command_handler, .user_ctx = NULL },
    { .uri = "/api/command/set_language", .method = HTTP_POST, .handler = api_command_handler, .user_ctx = NULL },
    { .uri = "/api/command/set_sleep_timer", .method = HTTP_POST, .handler = api_command_handler, .user_ctx = NULL },
    { .uri = "/ws", .method = HTTP_GET, .handler = ws_handler, .is_websocket = true, .user_ctx = NULL },
};

#define MAX_URI_HANDLERS 12

esp_err_t ws_server_start(void)
{
    if (s_ws_server != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_uri_handlers = MAX_URI_HANDLERS;
    config.max_resp_headers = 4;
    config.backlog_conn = 1;
    config.lru_purge_enable = true;
    config.stack_size = 4096;
    config.task_priority = 2;
    config.core_id = 0;
    config.max_open_sockets = 4;

    /* Пробуем запустить сервер несколько раз с задержкой,
       так как стек сети может быть ещё не готов сразу после подключения Wi-Fi */
    esp_err_t ret = ESP_FAIL;
    for (int attempt = 0; attempt < 5; attempt++) {
        ret = httpd_start(&s_ws_server, &config);
        if (ret == ESP_OK) {
            break;
        }
        ESP_LOGW(TAG, "Попытка %d запуска HTTP сервера не удалась: %s, пробуем через 2с",
                 attempt + 1, esp_err_to_name(ret));
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось запустить HTTP сервер после 5 попыток: %s",
                 esp_err_to_name(ret));
        return ret;
    }

    /* Регистрируем все URI обработчики */
    for (size_t i = 0; i < sizeof(uri_handlers) / sizeof(uri_handlers[0]); i++) {
        ret = httpd_register_uri_handler(s_ws_server, &uri_handlers[i]);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Не удалось зарегистрировать URI %s: %s",
                     uri_handlers[i].uri, esp_err_to_name(ret));
        }
    }

    ESP_LOGI(TAG, "HTTP сервер запущен на порту %d, зарегистрировано %zu URI обработчиков",
             config.server_port, sizeof(uri_handlers) / sizeof(uri_handlers[0]));

    /* Загрузить настройки из NVS */
    settings_get(&s_web_settings);
    ESP_LOGI(TAG, "Настройки загружены: яркость=%d, язык=%d, сон=%s(%dмин), громкость=%d",
             s_web_settings.brightness, s_web_settings.language,
             s_web_settings.sleep_timer ? "вкл" : "выкл", s_web_settings.sleep_minutes,
             s_web_settings.volume);

    return ESP_OK;
}

/* ============================================================================
 * WebSocket обработчик
 * ============================================================================ */

/* Обработчик WebSocket подключений на /ws.
 * Принимает сообщения от клиента и эхо-отправляет их обратно.
 * Также обрабатывает команды управления воспроизведением. */
static esp_err_t ws_handler(httpd_req_t *req)
{
    if (req->method == HTTP_GET) {
        /* Пред-handshake: добавляем клиентский сокет для broadcast */
        int client_fd = httpd_req_to_sockfd(req);
        if (client_fd >= 0) {
            ws_add_client_fd(client_fd);
        }
        ESP_LOGD(TAG, "WebSocket пред-handshake для %s, fd=%d", req->uri, client_fd);
        return ESP_OK;
    }

    /* После handshake: читаем и обрабатываем кадры */
    httpd_ws_frame_t ws_pkt;
    uint8_t buf[128] = {0};
    memset(&ws_pkt, 0, sizeof(ws_pkt));
    ws_pkt.payload = buf;
    ws_pkt.len = 0;

    esp_err_t ret = httpd_ws_recv_frame(req, &ws_pkt, 128);
    if (ret != ESP_OK) {
        /* Клиент отключился — удаляем его сокет */
        int client_fd = httpd_req_to_sockfd(req);
        if (client_fd >= 0) {
            ws_remove_client_fd(client_fd);
        }
        ESP_LOGD(TAG, "httpd_ws_recv_frame не удалось: %s, удалён клиент fd=%d",
                 esp_err_to_name(ret), client_fd);
        return ret;
    }

    ESP_LOGD(TAG, "Получен WebSocket кадр: тип=%d, длина=%d, данные=%.*s",
             ws_pkt.type, ws_pkt.len, (int)ws_pkt.len, (char *)ws_pkt.payload);

    /* Обработать текстовое сообщение */
    if (ws_pkt.type == HTTPD_WS_TYPE_TEXT && ws_pkt.len > 0) {
        buf[ws_pkt.len] = '\0';

        if (s_pipeline != NULL) {
            if (strstr((char *)buf, "play") != NULL) {
                audio_pipeline_play(s_pipeline);
            } else if (strstr((char *)buf, "pause") != NULL) {
                audio_pipeline_pause(s_pipeline);
            } else if (strstr((char *)buf, "stop") != NULL) {
                audio_pipeline_stop(s_pipeline);
            } else if (strstr((char *)buf, "volume=") != NULL) {
                char *vol_str = strstr((char *)buf, "volume=") + 7;
                int vol = atoi(vol_str);
                if (vol >= 0 && vol <= 100) {
                    audio_pipeline_set_volume(s_pipeline, vol);
                }
            }
        }

        /* Эхо-ответ */
        httpd_ws_frame_t resp_pkt;
        memset(&resp_pkt, 0, sizeof(resp_pkt));
        resp_pkt.type = HTTPD_WS_TYPE_TEXT;
        resp_pkt.payload = buf;
        resp_pkt.len = ws_pkt.len;
        httpd_ws_send_frame(req, &resp_pkt);
    }

    return ESP_OK;
}

esp_err_t ws_server_stop(void)
{
    if (s_ws_server == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret = httpd_stop(s_ws_server);
    if (ret == ESP_OK) {
        s_ws_server = NULL;
        ESP_LOGI(TAG, "WebSocket сервер остановлен");
    }
    return ret;
}

bool ws_server_is_running(void)
{
    return s_ws_server != NULL;
}

int ws_section_broadcast(ws_section_t section, const char *json, size_t json_len)
{
    if (json == NULL || json_len == 0) return 0;

    /* Оборачиваем в общий формат с секцией */
    char wrapped[512 + 64];
    int len = snprintf(wrapped, sizeof(wrapped),
                       "{\"section\":%d,\"data\":%.*s}",
                       (int)section, (int)json_len, json);
    if (len < 0 || (size_t)len >= sizeof(wrapped)) {
        len = sizeof(wrapped) - 1;
    }
    wrapped[len] = '\0';

    return ws_broadcast_text(wrapped, strlen(wrapped));
}