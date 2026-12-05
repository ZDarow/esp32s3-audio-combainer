/*
 * SPDX-FileCopyrightText: 2026 Kilo Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Captive Portal — точка доступа для первичной настройки Wi-Fi.
 * Когда устройство не может подключиться к известной сети, оно запускает
 * AP режим с веб-формой для ввода SSID и пароля.
 * DNS сервер перенаправляет все запросы на страницу настройки.
 */

#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "lwip/udp.h"
#include "lwip/ip_addr.h"
#include "nvs_flash.h"
#include "nvs.h"

#include "captive_portal.h"
#include "settings.h"
#include "wifi_sta.h"

static const char *TAG = "captive_portal";

/* ============================================================================
 * Константы
 * ============================================================================ */

/* DNS порт */
#define DNS_PORT 53

/* HTTP порт */
#define HTTP_PORT 80

/* HTML страница captive portal */
static const char *captive_portal_html =
    "<!DOCTYPE html>\n"
    "<html>\n"
    "<head>\n"
    "  <meta charset=\"UTF-8\">\n"
    "  <meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
    "  <title>Настройка Wi-Fi — AudioCombiner</title>\n"
    "  <style>\n"
    "    body { font-family: sans-serif; max-width: 400px; margin: 50px auto; padding: 20px; }\n"
    "    h1 { color: #333; }\n"
    "    form { display: flex; flex-direction: column; gap: 15px; }\n"
    "    label { font-weight: bold; }\n"
    "    input[type=\"text\"], input[type=\"password\"] { padding: 10px; font-size: 16px; width: 100%; box-sizing: border-box; }\n"
    "    input[type=\"submit\"] { padding: 12px; font-size: 16px; background: #007bff; color: white; border: none; cursor: pointer; }\n"
    "    input[type=\"submit\"]:hover { background: #0056b3; }\n"
    "    .status { margin-top: 20px; padding: 10px; border-radius: 4px; }\n"
    "    .success { background: #d4edda; color: #155724; }\n"
    "    .error { background: #f8d7da; color: #721c24; }\n"
    "  </style>\n"
    "</head>\n"
    "<body>\n"
    "  <h1>Настройка Wi-Fi</h1>\n"
    "  <p>Подключите устройство к вашей домашней сети:</p>\n"
    "  <form action=\"/save\" method=\"POST\">\n"
    "    <label for=\"ssid\">Название сети (SSID):</label>\n"
    "    <input type=\"text\" id=\"ssid\" name=\"ssid\" required>\n"
    "    <label for=\"password\">Пароль:</label>\n"
    "    <input type=\"password\" id=\"password\" name=\"password\">\n"
    "    <input type=\"submit\" value=\"Сохранить и подключиться\">\n"
    "  </form>\n"
    "  <div id=\"status\"></div>\n"
    "  <script>\n"
    "    document.querySelector('form').addEventListener('submit', async (e) => {\n"
    "      e.preventDefault();\n"
    "      const formData = new FormData(e.target);\n"
    "      const response = await fetch('/save', {\n"
    "        method: 'POST',\n"
    "        body: new URLSearchParams(formData)\n"
    "      });\n"
    "      const status = document.getElementById('status');\n"
    "      if (response.ok) {\n"
    "        status.className = 'status success';\n"
    "        status.textContent = 'Настройки сохранены! Устройство перезагрузится и подключится к сети.';\n"
    "      } else {\n"
    "        status.className = 'status error';\n"
    "        status.textContent = 'Ошибка сохранения настроек.';\n"
    "      }\n"
    "    });\n"
    "  </script>\n"
    "</body>\n"
    "</html>\n";

/* ============================================================================
 * Глобальные переменные
 * ============================================================================ */

/* Сетевые интерфейсы */
static esp_netif_t *s_ap_netif = NULL;

/* HTTP сервер */
static httpd_handle_t s_http_server = NULL;

/* DNS сервер */
static struct udp_pcb *s_dns_pcb = NULL;

/* Флаг работы captive portal */
static bool s_captive_portal_running = false;

/* Forward declaration */
static void captive_portal_reboot_task(void *param);

/* ============================================================================
 * DNS сервер — перенаправление всех запросов на 192.168.4.1
 * ============================================================================ */

/* Создать DNS ответ — перенаправление на AP IP */
static void dns_recv(void *arg, struct udp_pcb *pcb, struct pbuf *p,
                     const ip_addr_t *addr, u16_t port)
{
    if (p == NULL) return;

    /* DNS заголовок: ID (2 байта), флаги (2), вопросы (2), ответы (2), авторитет (2), дополнительные (2) */
    uint8_t *dns = (uint8_t *)p->payload;
    if (p->len < 12) {
        pbuf_free(p);
        return;
    }

    /* Создаём ответ: копируем заголовок запроса, меняем флаги */
    uint8_t response[512];
    memcpy(response, dns, p->len > 512 ? 512 : p->len);

    /* Флаги: QR=1, Opcode=0, AA=1, RD=0, RA=0, RCODE=0 */
    response[2] = 0x81; /* QR=1, Opcode=0, AA=1 */
    response[3] = 0x80; /* RD=0, RA=0, RCODE=0 */

    /* Количество вопросов = 1, ответов = 1 */
    response[6] = 0x00;
    response[7] = 0x01; /* QDCOUNT = 1 */
    response[8] = 0x00;
    response[9] = 0x01; /* ANCOUNT = 1 */
    response[10] = 0x00;
    response[11] = 0x00; /* NSCOUNT = 0 */
    response[12] = 0x00;
    response[13] = 0x00; /* ARCOUNT = 0 */

    /* Найдём конец вопроса в запросе */
    size_t offset = 12;
    while (offset < p->len && dns[offset] != 0) {
        offset += dns[offset] + 1;
    }
    offset += 1; /* ноль-терминатор */
    offset += 4; /* QTYPE + QCLASS (4 байта) */

    /* Добавляем ответ после вопроса */
    size_t resp_len = offset;

    /* Имя: ссылка на начало вопроса (0xC0 0x0C) */
    response[resp_len++] = 0xC0;
    response[resp_len++] = 0x0C;

    /* TYPE = A (1), CLASS = IN (1), TTL = 60 */
    response[resp_len++] = 0x00;
    response[resp_len++] = 0x01; /* TYPE A */
    response[resp_len++] = 0x00;
    response[resp_len++] = 0x01; /* CLASS IN */
    response[resp_len++] = 0x00;
    response[resp_len++] = 0x00;
    response[resp_len++] = 0x00;
    response[resp_len++] = 0x3C; /* TTL = 60 */
    response[resp_len++] = 0x00;
    response[resp_len++] = 0x04; /* RDLENGTH = 4 */

    /* IP адрес: 192.168.4.1 */
    response[resp_len++] = 192;
    response[resp_len++] = 168;
    response[resp_len++] = 4;
    response[resp_len++] = 1;

    /* Отправляем ответ */
    struct pbuf *resp_p = pbuf_alloc(PBUF_TRANSPORT, resp_len, PBUF_RAM);
    if (resp_p != NULL) {
        memcpy(resp_p->payload, response, resp_len);
        udp_sendto(pcb, resp_p, addr, port);
        pbuf_free(resp_p);
    }

    pbuf_free(p);
}

/* Запустить DNS сервер */
static esp_err_t dns_server_start(void)
{
    s_dns_pcb = udp_new();
    if (s_dns_pcb == NULL) {
        ESP_LOGE(TAG, "Не удалось создать UDP PCB для DNS");
        return ESP_ERR_NO_MEM;
    }

    err_t err = udp_bind(s_dns_pcb, IP_ADDR_ANY, DNS_PORT);
    if (err != ERR_OK) {
        ESP_LOGE(TAG, "Не удалось привязать DNS к порту %d: %d", DNS_PORT, err);
        udp_remove(s_dns_pcb);
        s_dns_pcb = NULL;
        return ESP_FAIL;
    }

    udp_recv(s_dns_pcb, dns_recv, NULL);
    ESP_LOGI(TAG, "DNS сервер запущен на порту %d", DNS_PORT);
    return ESP_OK;
}

/* Остановить DNS сервер */
static void dns_server_stop(void)
{
    if (s_dns_pcb != NULL) {
        udp_remove(s_dns_pcb);
        s_dns_pcb = NULL;
    }
}

/* ============================================================================
 * HTTP сервер — веб-форма настройки Wi-Fi
 * ============================================================================ */

/* Обработчик главной страницы */
static esp_err_t root_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, captive_portal_html, strlen(captive_portal_html));
    return ESP_OK;
}

/* Обработчик сохранения настроек Wi-Fi */
static esp_err_t save_handler(httpd_req_t *req)
{
    char buf[128];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_send(req, "Ошибка чтения запроса", 21);
        return ESP_FAIL;
    }
    buf[ret] = '\0';

    /* Парсим form-urlencoded данные */
    char ssid[32] = {0};
    char password[64] = {0};

    char *ssid_ptr = strstr(buf, "ssid=");
    if (ssid_ptr != NULL) {
        ssid_ptr += 5;
        char *end = strchr(ssid_ptr, '&');
        size_t len = end ? (size_t)(end - ssid_ptr) : strlen(ssid_ptr);
        if (len > 0 && len < sizeof(ssid)) {
            memcpy(ssid, ssid_ptr, len);
            ssid[len] = '\0';
        }
    }

    char *pass_ptr = strstr(buf, "password=");
    if (pass_ptr != NULL) {
        pass_ptr += 9;
        size_t len = strlen(pass_ptr);
        if (len > 0 && len < sizeof(password)) {
            memcpy(password, pass_ptr, len);
            password[len] = '\0';
        }
    }

    if (ssid[0] == '\0') {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_send(req, "SSID не указан", 14);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Получены настройки Wi-Fi: SSID=%s, пароль=%s",
             ssid, password[0] != '\0' ? "установлен" : "открытая сеть");

    /* Сохраняем в NVS через компонент settings */
    settings_t settings;
    esp_err_t ret_set = settings_get(&settings);
    if (ret_set != ESP_OK) {
        /* Инициализируем настройки если ещё не загружены */
        settings_init();
        settings_get(&settings);
    }

    /* Сохраняем SSID и пароль в настройках (используем существующие поля) */
    /* Примечание: settings_t не имеет полей для Wi-Fi, сохраняем отдельно в NVS */
    nvs_handle handle;
    esp_err_t nvs_ret = nvs_open("wifi_settings", NVS_READWRITE, &handle);
    if (nvs_ret == ESP_OK) {
        nvs_set_str(handle, "ssid", ssid);
        if (password[0] != '\0') {
            nvs_set_str(handle, "password", password);
        }
        nvs_commit(handle);
        nvs_close(handle);
        ESP_LOGI(TAG, "Настройки Wi-Fi сохранены в NVS");
    } else {
        ESP_LOGE(TAG, "Не удалось открыть NVS для записи Wi-Fi: %s", esp_err_to_name(nvs_ret));
    }

    /* Отправляем ответ об успехе */
    const char *success_html =
        "<html><body><h1>Настройки сохранены!</h1>"
        "<p>Устройство перезагрузится и подключится к сети.</p>"
        "<script>setTimeout(()=>location.reload(), 3000);</script>"
        "</body></html>";
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, success_html, strlen(success_html));

    /* Запускаем отложенную перезагрузку через задачу */
    xTaskCreate(captive_portal_reboot_task, "captive_portal_reboot", 2048, NULL, 5, NULL);

    return ESP_OK;
}

/* Задача отложенной перезагрузки после сохранения настроек */
static void captive_portal_reboot_task(void *param)
{
    vTaskDelay(pdMS_TO_TICKS(3000));
    ESP_LOGI(TAG, "Перезагрузка для применения настроек Wi-Fi...");
    esp_restart();
    vTaskDelete(NULL);
}

/* Таблица URI для captive portal */
static const httpd_uri_t captive_uri_handlers[] = {
    { .uri = "/", .method = HTTP_GET, .handler = root_handler, .user_ctx = NULL },
    { .uri = "/save", .method = HTTP_POST, .handler = save_handler, .user_ctx = NULL },
};

/* Запустить HTTP сервер captive portal */
static esp_err_t captive_http_server_start(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = HTTP_PORT;
    config.max_uri_handlers = 8;
    config.stack_size = 4096;

    esp_err_t ret = httpd_start(&s_http_server, &config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось запустить HTTP сервер captive portal: %s", esp_err_to_name(ret));
        return ret;
    }

    for (size_t i = 0; i < sizeof(captive_uri_handlers) / sizeof(captive_uri_handlers[0]); i++) {
        ret = httpd_register_uri_handler(s_http_server, &captive_uri_handlers[i]);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Не удалось зарегистрировать URI %s: %s",
                     captive_uri_handlers[i].uri, esp_err_to_name(ret));
        }
    }

    ESP_LOGI(TAG, "HTTP сервер captive portal запущен на порту %d", HTTP_PORT);
    return ESP_OK;
}

/* Остановить HTTP сервер captive portal */
static esp_err_t captive_http_server_stop(void)
{
    if (s_http_server != NULL) {
        esp_err_t ret = httpd_stop(s_http_server);
        s_http_server = NULL;
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Не удалось остановить HTTP сервер: %s", esp_err_to_name(ret));
            return ret;
        }
    }
    return ESP_OK;
}

/* ============================================================================
 * Wi-Fi AP режим
 * ============================================================================ */

/* Обработчик событий Wi-Fi для AP режима */
static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                                int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_AP_STACONNECTED: {
                wifi_event_ap_staconnected_t *event = (wifi_event_ap_staconnected_t *)event_data;
                ESP_LOGI(TAG, "Клиент подключился к AP: AID=%d", event->aid);
                break;
            }
            case WIFI_EVENT_AP_STADISCONNECTED: {
                wifi_event_ap_stadisconnected_t *event = (wifi_event_ap_stadisconnected_t *)event_data;
                ESP_LOGI(TAG, "Клиент отключился от AP: AID=%d", event->aid);
                break;
            }
            default:
                break;
        }
    }
}

/* Запустить Wi-Fi в режиме AP */
static esp_err_t wifi_ap_start(void)
{
    esp_err_t ret;

    /* Создать AP сетевой интерфейс */
    s_ap_netif = esp_netif_create_default_wifi_ap();
    if (s_ap_netif == NULL) {
        ESP_LOGE(TAG, "Не удалось создать AP интерфейс");
        return ESP_ERR_NO_MEM;
    }

    /* Настроить IP адрес AP */
    esp_netif_ip_info_t ip_info;
    IP4_ADDR(&ip_info.ip, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.gw, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
    esp_netif_set_ip_info(s_ap_netif, &ip_info);

    /* Настроить конфигурацию AP */
    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.ap.ssid, CAPTIVE_PORTAL_AP_SSID,
            sizeof(wifi_config.ap.ssid) - 1);
    strncpy((char *)wifi_config.ap.password, CAPTIVE_PORTAL_AP_PASSWORD,
            sizeof(wifi_config.ap.password) - 1);
    wifi_config.ap.ssid_len = strlen(CAPTIVE_PORTAL_AP_SSID);
    wifi_config.ap.channel = CAPTIVE_PORTAL_AP_CHANNEL;
    wifi_config.ap.authmode = WIFI_AUTH_WPA_WPA2_PSK;
    wifi_config.ap.max_connection = CAPTIVE_PORTAL_AP_MAX_CONN;
    wifi_config.ap.beacon_interval = 100;

    ret = esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось настроить AP: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Регистрируем обработчик событий AP */
    ret = esp_event_handler_instance_register(WIFI_EVENT,
                                              ESP_EVENT_ANY_ID,
                                              &wifi_event_handler,
                                              NULL, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не зарегистрировать обработчик WIFI_EVENT: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Wi-Fi AP запущен: SSID=%s, пароль=%s, IP=192.168.4.1",
             CAPTIVE_PORTAL_AP_SSID, CAPTIVE_PORTAL_AP_PASSWORD);
    return ESP_OK;
}

/* Остановить Wi-Fi AP режим */
static esp_err_t wifi_ap_stop(void)
{
    esp_err_t ret = esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось переключиться в режим STA: %s", esp_err_to_name(ret));
        return ret;
    }

    if (s_ap_netif != NULL) {
        esp_netif_destroy(s_ap_netif);
        s_ap_netif = NULL;
    }

    return ESP_OK;
}

/* ============================================================================
 * Публичный API
 * ============================================================================ */

esp_err_t captive_portal_start(void)
{
    if (s_captive_portal_running) {
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Запуск captive portal...");

    /* Инициализировать NVS */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS требует форматирования");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать NVS: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Инициализировать сетевой стек */
    ret = esp_netif_init();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Не удалось инициализировать esp_netif: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Создать цикл событий */
    ret = esp_event_loop_create_default();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Не удалось создать цикл событий: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Инициализировать Wi-Fi */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ret = esp_wifi_init(&cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось инициализировать Wi-Fi: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Установить режим AP+STA */
    ret = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось установить режим AP+STA: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Запустить Wi-Fi */
    ret = esp_wifi_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось запустить Wi-Fi: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Запустить AP режим */
    ret = wifi_ap_start();
    if (ret != ESP_OK) {
        return ret;
    }

    /* Запустить DNS сервер */
    ret = dns_server_start();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "DNS сервер не запущен, captive portal может не работать корректно");
    }

    /* Запустить HTTP сервер */
    ret = captive_http_server_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось запустить HTTP сервер: %s", esp_err_to_name(ret));
        return ret;
    }

    s_captive_portal_running = true;
    ESP_LOGI(TAG, "Captive portal запущен. Подключитесь к точке %s и откройте http://192.168.4.1",
             CAPTIVE_PORTAL_AP_SSID);

    return ESP_OK;
}

esp_err_t captive_portal_stop(void)
{
    if (!s_captive_portal_running) {
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Остановка captive portal...");

    /* Остановить HTTP сервер */
    captive_http_server_stop();

    /* Остановить DNS сервер */
    dns_server_stop();

    /* Переключиться в режим STA */
    wifi_ap_stop();

    s_captive_portal_running = false;
    ESP_LOGI(TAG, "Captive portal остановлен");

    return ESP_OK;
}

bool captive_portal_is_running(void)
{
    return s_captive_portal_running;
}
