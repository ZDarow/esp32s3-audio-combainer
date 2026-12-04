/*
 * SPDX-FileCopyrightText: 2026 Kilo Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * DLNA MediaRenderer — HTTP сервер
 *
 * Обрабатывает HTTP запросы для DLNA:
 * - /description.xml — описание устройства
 * - /scpd/{service}.xml — SCPD для сервисов (AVTransport, RenderingControl, ConnectionManager)
 * - /control/{service} — SOAP вызовы
 * - /event/{service} — GENA подписки
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_http_server.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"

#include "dlna_renderer.h"
#include "audio_pipeline.h"

static const char *TAG = "dlna_http";

/* HTTP сервер дескриптор */
static httpd_handle_t s_httpd = NULL;

/* Состояние рендерера (для SOAP ответов) */
static char s_current_url[256] = {0}; /* Текущий URL трека */
static char s_current_title[128] = {0}; /* Текущее название трека */

/* Дескриптор аудиопайплайна (из dlna_ssdp.c) */
extern void *s_audio_pipeline;

/* ============================================================================
 * GENA подписки (LastChange уведомления)
 * ============================================================================ */

#define DLNA_MAX_SUBSCRIPTIONS  4
#define DLNA_SUBSCRIBE_TIMEOUT  1800  /* 30 минут по умолчанию */
#define DLNA_SID_PREFIX         "uuid:ESP32S3-AudioRenderer-"

typedef struct {
    bool used;
    char sid[64];
    char service_type[96];     /* AVTransport или RenderingControl */
    char callback_url[256];    /* URL для отправки NOTIFY */
    int timeout_seconds;       /* Время жизни подписки */
    int64_t last_event_time;   /* Время последнего события (для rate limiting) */
} dlna_subscription_t;

static dlna_subscription_t s_subscriptions[DLNA_MAX_SUBSCRIPTIONS];
static SemaphoreHandle_t s_subs_mutex = NULL;

/* Генерировать уникальный SID для подписки */
static void dlna_generate_sid(char *out, size_t out_size, int index)
{
    snprintf(out, out_size, "%s-%08x", DLNA_SID_PREFIX, index);
}

/* Найти свободный слот для подписки */
static int dlna_find_free_subscription(void)
{
    for (int i = 0; i < DLNA_MAX_SUBSCRIPTIONS; i++) {
        if (!s_subscriptions[i].used) {
            return i;
        }
    }
    return -1;
}

/* Найти подписку по SID */
static int dlna_find_subscription_by_sid(const char *sid)
{
    for (int i = 0; i < DLNA_MAX_SUBSCRIPTIONS; i++) {
        if (s_subscriptions[i].used && strcmp(s_subscriptions[i].sid, sid) == 0) {
            return i;
        }
    }
    return -1;
}

/* Инициализировать систему подписок */
esp_err_t dlna_subscriptions_init(void)
{
    if (s_subs_mutex == NULL) {
        s_subs_mutex = xSemaphoreCreateMutex();
        if (s_subs_mutex == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    memset(s_subscriptions, 0, sizeof(s_subscriptions));
    return ESP_OK;
}

/* Освободить систему подписок */
void dlna_subscriptions_deinit(void)
{
    if (s_subs_mutex) {
        vSemaphoreDelete(s_subs_mutex);
        s_subs_mutex = NULL;
    }
    memset(s_subscriptions, 0, sizeof(s_subscriptions));
}

/* Добавить новую подписку */
static esp_err_t dlna_subscription_add(const char *service_type, const char *callback_url, int timeout_seconds, char *out_sid, size_t out_sid_size)
{
    if (!service_type || !callback_url || !out_sid || out_sid_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_subs_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    int idx = dlna_find_free_subscription();
    if (idx < 0) {
        xSemaphoreGive(s_subs_mutex);
        return ESP_ERR_NO_MEM;
    }

    dlna_generate_sid(out_sid, out_sid_size, idx);

    s_subscriptions[idx].used = true;
    strncpy(s_subscriptions[idx].service_type, service_type, sizeof(s_subscriptions[idx].service_type) - 1);
    s_subscriptions[idx].service_type[sizeof(s_subscriptions[idx].service_type) - 1] = '\0';
    strncpy(s_subscriptions[idx].callback_url, callback_url, sizeof(s_subscriptions[idx].callback_url) - 1);
    s_subscriptions[idx].callback_url[sizeof(s_subscriptions[idx].callback_url) - 1] = '\0';
    s_subscriptions[idx].timeout_seconds = timeout_seconds > 0 ? timeout_seconds : DLNA_SUBSCRIBE_TIMEOUT;
    s_subscriptions[idx].last_event_time = 0;

    xSemaphoreGive(s_subs_mutex);
    ESP_LOGI(TAG, "GENA подписка добавлена: sid=%s, service=%s, timeout=%d", out_sid, service_type, timeout_seconds);
    return ESP_OK;
}

/* Удалить подписку по SID (UNSUBSCRIBE) */
static esp_err_t dlna_subscription_remove(const char *sid)
{
    if (!sid) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_subs_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    int idx = dlna_find_subscription_by_sid(sid);
    if (idx < 0) {
        xSemaphoreGive(s_subs_mutex);
        return ESP_ERR_NOT_FOUND;
    }

    memset(&s_subscriptions[idx], 0, sizeof(dlna_subscription_t));
    xSemaphoreGive(s_subs_mutex);
    ESP_LOGI(TAG, "GENA подписка удалена: sid=%s", sid);
    return ESP_OK;
}

/* Получить список активных подписок для сервиса */
static int dlna_get_active_subscriptions(const char *service_type, dlna_subscription_t **out_subs)
{
    if (!service_type || !out_subs) {
        return 0;
    }

    if (xSemaphoreTake(s_subs_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return 0;
    }

    int count = 0;
    for (int i = 0; i < DLNA_MAX_SUBSCRIPTIONS; i++) {
        if (s_subscriptions[i].used && strcmp(s_subscriptions[i].service_type, service_type) == 0) {
            count++;
        }
    }

    if (count > 0) {
        *out_subs = s_subscriptions;
    }

    xSemaphoreGive(s_subs_mutex);
    return count;
}

/* Отправить NOTIFY событие одному подписчику */
static esp_err_t dlna_send_notify(const char *callback_url, const char *nt, const char *nts, const char *sid, const char *lastchange_xml)
{
    if (!callback_url || !nt || !nts || !sid) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_http_client_config_t config = {
        .url = callback_url,
        .method = HTTP_METHOD_NOTIFY,
        .timeout_ms = 5000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        return ESP_ERR_NO_MEM;
    }

    esp_http_client_set_header(client, "HOST", "239.255.255.250:1900");
    esp_http_client_set_header(client, "NT", nt);
    esp_http_client_set_header(client, "NTS", nts);
    esp_http_client_set_header(client, "SID", sid);
    esp_http_client_set_header(client, "SEQ", "0");
    esp_http_client_set_header(client, "CONTENT-TYPE", "text/xml; charset=\"utf-8\"");

    if (lastchange_xml) {
        char content_len[16];
        snprintf(content_len, sizeof(content_len), "%d", (int)strlen(lastchange_xml));
        esp_http_client_set_header(client, "CONTENT-LENGTH", content_len);
        esp_err_t ret = esp_http_client_set_post_field(client, lastchange_xml, strlen(lastchange_xml));
        if (ret != ESP_OK) {
            esp_http_client_cleanup(client);
            return ret;
        }
    } else {
        esp_http_client_set_header(client, "CONTENT-LENGTH", "0");
    }

    esp_err_t ret = esp_http_client_perform(client);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "NOTIFY送信 не удалось: %s", esp_err_to_name(ret));
    } else {
        int status = esp_http_client_get_status_code(client);
        ESP_LOGD(TAG, "NOTIFY отправлен, статус=%d", status);
    }

    esp_http_client_cleanup(client);
    return ret;
}

/* Построить LastChange XML для AVTransport */
static size_t dlna_build_lastchange_avtransport(char *out, size_t out_size)
{
    int state;
    dlna_renderer_get_state(&state);
    const char *transport_state = "STOPPED";
    const char *transport_status = "OK";
    if (state == 1) transport_state = "PLAYING";
    else if (state == 2) transport_state = "PAUSED_PLAYBACK";

    int volume;
    dlna_renderer_get_volume(&volume);

    bool mute;
    dlna_renderer_get_mute(&mute);

    return snprintf(out, out_size,
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<LastChange xmlns=\"urn:schemas-upnp-org:av:avtransport\">\n"
        "<Event xmlns=\"urn:schemas-upnp-org:av:avtransport\">\n"
        "<InstanceID val=\"0\">\n"
        "<TransportState val=\"%s\"/>\n"
        "<TransportStatus val=\"%s\"/>\n"
        "<CurrentURI val=\"%s\"/>\n"
        "<CurrentURIMetaData val=\"&lt;DIDL-Lite&gt;&lt;dc:title>%s&lt;/dc:title&gt;&lt;/DIDL-Lite&gt;\"/>\n"
        "</InstanceID>\n"
        "</Event>\n"
        "</LastChange>\n",
        transport_state, transport_status,
        s_current_url[0] ? s_current_url : "",
        s_current_title[0] ? s_current_title : "");
}

/* Построить LastChange XML для RenderingControl */
static size_t dlna_build_lastchange_renderingcontrol(char *out, size_t out_size)
{
    int volume;
    dlna_renderer_get_volume(&volume);

    bool mute;
    dlna_renderer_get_mute(&mute);

    return snprintf(out, out_size,
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<LastChange xmlns=\"urn:schemas-upnp-org:av:renderingcontrol\">\n"
        "<Event xmlns=\"urn:schemas-upnp-org:av:renderingcontrol\">\n"
        "<InstanceID val=\"0\">\n"
        "<Volume val=\"%d\"/>\n"
        "<Mute val=\"%d\"/>\n"
        "</InstanceID>\n"
        "</Event>\n"
        "</LastChange>\n",
        volume, mute ? 1 : 0);
}

/* Отправить LastChange уведомление всем подписчикам сервиса */
static esp_err_t dlna_notify_lastchange(const char *service_type, const char *lastchange_xml)
{
    dlna_subscription_t *subs = NULL;
    int count = dlna_get_active_subscriptions(service_type, &subs);
    if (count == 0) {
        return ESP_OK;
    }

    int64_t now = esp_log_timestamp();
    int sent = 0;

    for (int i = 0; i < DLNA_MAX_SUBSCRIPTIONS; i++) {
        if (!subs[i].used || strcmp(subs[i].service_type, service_type) != 0) {
            continue;
        }

        /* Rate limiting: не чаще 5 событий в секунду на подписчика */
        if (subs[i].last_event_time > 0 && (now - subs[i].last_event_time) < 200) {
            continue;
        }

        esp_err_t ret = dlna_send_notify(
            subs[i].callback_url,
            "urn:schemas-upnp-org:service:%s:1",  /* NT */
            "propchange",                            /* NTS */
            subs[i].sid,
            lastchange_xml);
        if (ret == ESP_OK) {
            subs[i].last_event_time = now;
            sent++;
        }
    }

    ESP_LOGI(TAG, "LastChange уведомление отправлено: %d/%d подписчиков (service=%s)", sent, count, service_type);
    return ESP_OK;
}

/* Публичная функция: уведомить об изменении состояния (вызывается из dlna_ssdp.c) */
esp_err_t dlna_renderer_notify_lastchange_avtransport(void)
{
    char xml[512];
    dlna_build_lastchange_avtransport(xml, sizeof(xml));
    return dlna_notify_lastchange("AVTransport", xml);
}

esp_err_t dlna_renderer_notify_lastchange_renderingcontrol(void)
{
    char xml[512];
    dlna_build_lastchange_renderingcontrol(xml, sizeof(xml));
    return dlna_notify_lastchange("RenderingControl", xml);
}

/* ============================================================================
 * HTTP ответы — шаблоны XML
 * ============================================================================ */

/* Корневое описание устройства */
static const char *description_xml =
"<?xml version=\"1.0\"?>\n"
"<root xmlns=\"urn:schemas-upnp-org:device-1-0\">\n"
"  <specVersion>\n"
"    <major>1</major>\n"
"    <minor>0</minor>\n"
"  </specVersion>\n"
"  <device>\n"
"    <deviceType>urn:schemas-upnp-org:Device:MediaRenderer:1</deviceType>\n"
"    <friendlyName>ESP32-S3 Audio Renderer</friendlyName>\n"
"    <manufacturer>Kilo Project</manufacturer>\n"
"    <manufacturerURL>https://github.com/ZDarow/esp32s3-audio-combainer</manufacturerURL>\n"
"    <modelDescription>ESP32-S3 Audio Combainer with DLNA MediaRenderer</modelDescription>\n"
"    <modelName>AudioCombainer</modelName>\n"
"    <modelNumber>1.0</modelNumber>\n"
"    <modelURL>https://github.com/ZDarow/esp32s3-audio-combainer</modelURL>\n"
"    <serialNumber>ESP32S3-001</serialNumber>\n"
"    <UDN>uuid:ESP32S3-AudioRenderer-001</UDN>\n"
"    <presentationURL>http://0.0.0.0:49152/</presentationURL>\n"
"    <iconList>\n"
"      <icon>\n"
"        <mimetype>image/png</mimetype>\n"
"        <width>48</width>\n"
"        <height>48</height>\n"
"        <depth>24</depth>\n"
"        <url>/icon.png</url>\n"
"      </icon>\n"
"    </iconList>\n"
"    <serviceList>\n"
"      <service>\n"
"        <serviceType>urn:schemas-upnp-org:service:AVTransport:1</serviceType>\n"
"        <serviceId>urn:upnp-org:serviceId:AVTransport</serviceId>\n"
"        <SCPDURL>/scpd/avtransport.xml</SCPDURL>\n"
"        <controlURL>/control/avtransport</controlURL>\n"
"        <eventSubURL>/event/avtransport</eventSubURL>\n"
"      </service>\n"
"      <service>\n"
"        <serviceType>urn:schemas-upnp-org:service:RenderingControl:1</serviceType>\n"
"        <serviceId>urn:upnp-org:serviceId:RenderingControl</serviceId>\n"
"        <SCPDURL>/scpd/renderingcontrol.xml</SCPDURL>\n"
"        <controlURL>/control/renderingcontrol</controlURL>\n"
"        <eventSubURL>/event/renderingcontrol</eventSubURL>\n"
"      </service>\n"
"      <service>\n"
"        <serviceType>urn:schemas-upnp-org:service:ConnectionManager:1</serviceType>\n"
"        <serviceId>urn:upnp-org:serviceId:ConnectionManager</serviceId>\n"
"        <SCPDURL>/scpd/connectionmanager.xml</SCPDURL>\n"
"        <controlURL>/control/connectionmanager</controlURL>\n"
"        <eventSubURL>/event/connectionmanager</eventSubURL>\n"
"      </service>\n"
"    </serviceList>\n"
"    <presentationURL>http://0.0.0.0:49152/</presentationURL>\n"
"  </device>\n"
"</root>\n";

/* SCPD для AVTransport */
static const char *avtransport_scpd =
"<?xml version=\"1.0\"?>\n"
"<scpd xmlns=\"urn:schemas-upnp-org:service-1-0\">\n"
"  <specVersion>\n"
"    <major>1</major>\n"
"    <minor>0</minor>\n"
"  </specVersion>\n"
"  <actionList>\n"
"    <action>\n"
"      <name>SetAVTransportURI</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>CurrentURI</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>CurrentURI</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>CurrentURIMetaData</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>CurrentURIMetaData</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>Play</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>Speed</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>TransportSpeed</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>Pause</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>Stop</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>Seek</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>Unit</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_SeekMode</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>Target</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_SeekTarget</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>GetPositionInfo</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>Track</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>CurrentTrack</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>TrackDuration</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>CurrentTrackDuration</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>TrackMetaData</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>CurrentTrackMetaData</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>TrackURI</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>CurrentURI</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>RelTime</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>RelTime</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>AbsTime</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>AbsTime</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>RelCount</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>RelCount</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>AbsCount</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>AbsCount</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>GetTransportInfo</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>CurrentTransportState</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>TransportState</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>CurrentTransportStatus</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>TransportStatus</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>CurrentSpeed</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>TransportSpeed</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"  </actionList>\n"
"  <serviceStateTable>\n"
"    <stateVariable sendEvents=\"yes\">\n"
"      <name>TransportState</name>\n"
"      <dataType>string</dataType>\n"
"      <allowedValueList>\n"
"        <allowedValue>STOPPED</allowedValue>\n"
"        <allowedValue>PLAYING</allowedValue>\n"
"        <allowedValue>PAUSED_PLAYBACK</allowedValue>\n"
"        <allowedValue>TRANSITIONING</allowedValue>\n"
"        <allowedValue>NO_MEDIA_PRESENT</allowedValue>\n"
"      </allowedValueList>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"yes\">\n"
"      <name>TransportStatus</name>\n"
"      <dataType>string</dataType>\n"
"      <allowedValueList>\n"
"        <allowedValue>OK</allowedValue>\n"
"        <allowedValue>ERROR_OCCURRED</allowedValue>\n"
"      </allowedValueList>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"yes\">\n"
"      <name>TransportSpeed</name>\n"
"      <dataType>string</dataType>\n"
"      <allowedValueList>\n"
"        <allowedValue>1</allowedValue>\n"
"      </allowedValueList>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>CurrentURI</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>CurrentURIMetaData</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"yes\">\n"
"      <name>CurrentTrack</name>\n"
"      <dataType>i4</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>CurrentTrackDuration</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>CurrentTrackMetaData</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"yes\">\n"
"      <name>RelTime</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>AbsTime</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>RelCount</name>\n"
"      <dataType>i4</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>AbsCount</name>\n"
"      <dataType>i4</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>A_ARG_TYPE_InstanceID</name>\n"
"      <dataType>i4</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>A_ARG_TYPE_SeekMode</name>\n"
"      <dataType>string</dataType>\n"
"      <allowedValueList>\n"
"        <allowedValue>ABS_TIME</allowedValue>\n"
"        <allowedValue>REL_TIME</allowedValue>\n"
"        <allowedValue>ABS_COUNT</allowedValue>\n"
"        <allowedValue>REL_COUNT</allowedValue>\n"
"        <allowedValue>CHANNEL_NR</allowedValue>\n"
"        <allowedValue>TRACK_NR</allowedValue>\n"
"      </allowedValueList>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>A_ARG_TYPE_SeekTarget</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"  </serviceStateTable>\n"
"</scpd>\n";

/* SCPD для RenderingControl */
static const char *renderingcontrol_scpd =
"<?xml version=\"1.0\"?>\n"
"<scpd xmlns=\"urn:schemas-upnp-org:service-1-0\">\n"
"  <specVersion>\n"
"    <major>1</major>\n"
"    <minor>0</minor>\n"
"  </specVersion>\n"
"  <actionList>\n"
"    <action>\n"
"      <name>SetVolume</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>Channel</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_Channel</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>DesiredVolume</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>Volume</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>SetMute</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>Channel</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_Channel</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>DesiredMute</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>Mute</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>GetVolume</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>Channel</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_Channel</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>CurrentVolume</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>Volume</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>GetMute</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>InstanceID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>Channel</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_Channel</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>CurrentMute</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>Mute</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"  </actionList>\n"
"  <serviceStateTable>\n"
"    <stateVariable sendEvents=\"yes\">\n"
"      <name>Volume</name>\n"
"      <dataType>i2</dataType>\n"
"      <allowedValueRange>\n"
"        <minimum>0</minimum>\n"
"        <maximum>100</maximum>\n"
"      </allowedValueRange>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"yes\">\n"
"      <name>Mute</name>\n"
"      <dataType>boolean</dataType>\n"
"      <allowedValueList>\n"
"        <allowedValue>0</allowedValue>\n"
"        <allowedValue>1</allowedValue>\n"
"      </allowedValueList>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>A_ARG_TYPE_InstanceID</name>\n"
"      <dataType>i4</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>A_ARG_TYPE_Channel</name>\n"
"      <dataType>string</dataType>\n"
"      <allowedValueList>\n"
"        <allowedValue>Master</allowedValue>\n"
"      </allowedValueList>\n"
"    </stateVariable>\n"
"  </serviceStateTable>\n"
"</scpd>\n";

/* SCPD для ConnectionManager */
static const char *connectionmanager_scpd =
"<?xml version=\"1.0\"?>\n"
"<scpd xmlns=\"urn:schemas-upnp-org:service-1-0\">\n"
"  <specVersion>\n"
"    <major>1</major>\n"
"    <minor>0</minor>\n"
"  </specVersion>\n"
"  <actionList>\n"
"    <action>\n"
"      <name>GetProtocolInfo</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>Source</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>SourceProtocolInfo</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>Sink</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>SinkProtocolInfo</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>GetCurrentConnectionIDs</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>ConnectionIDs</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>CurrentConnectionIDs</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"    <action>\n"
"      <name>GetCurrentConnectionInfo</name>\n"
"      <argumentList>\n"
"        <argument>\n"
"          <name>ConnectionID</name>\n"
"          <direction>in</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_ConnectionID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>RcsID</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_RcsID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>AVTransportID</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>A_ARG_TYPE_AVTransportID</relatedStateVariable>\n"
"        </argument>\n"
"        <argument>\n"
"          <name>ProtocolInfo</name>\n"
"          <direction>out</direction>\n"
"          <relatedStateVariable>CurrentConnectionIDs</relatedStateVariable>\n"
"        </argument>\n"
"      </argumentList>\n"
"    </action>\n"
"  </actionList>\n"
"  <serviceStateTable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>SourceProtocolInfo</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>SinkProtocolInfo</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"yes\">\n"
"      <name>CurrentConnectionIDs</name>\n"
"      <dataType>string</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>A_ARG_TYPE_ConnectionID</name>\n"
"      <dataType>i4</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>A_ARG_TYPE_RcsID</name>\n"
"      <dataType>i4</dataType>\n"
"    </stateVariable>\n"
"    <stateVariable sendEvents=\"no\">\n"
"      <name>A_ARG_TYPE_AVTransportID</name>\n"
"      <dataType>i4</dataType>\n"
"    </stateVariable>\n"
"  </serviceStateTable>\n"
"</scpd>\n";

/* ============================================================================
 * HTTP обработчики
 * ============================================================================ */

/* Обработчик /description.xml */
static esp_err_t description_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/xml");
    httpd_resp_send(req, description_xml, strlen(description_xml));
    return ESP_OK;
}

/* Обработчик SCPD для AVTransport */
static esp_err_t scpd_avtransport_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/xml");
    httpd_resp_send(req, avtransport_scpd, strlen(avtransport_scpd));
    return ESP_OK;
}

/* Обработчик SCPD для RenderingControl */
static esp_err_t scpd_renderingcontrol_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/xml");
    httpd_resp_send(req, renderingcontrol_scpd, strlen(renderingcontrol_scpd));
    return ESP_OK;
}

/* Обработчик SCPD для ConnectionManager */
static esp_err_t scpd_connectionmanager_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/xml");
    httpd_resp_send(req, connectionmanager_scpd, strlen(connectionmanager_scpd));
    return ESP_OK;
}

/* Обработчик SOAP control */
static esp_err_t soap_control_handler(httpd_req_t *req)
{
    char buf[512];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) {
        if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
            httpd_resp_send_408(req);
        }
        return ESP_FAIL;
    }
    buf[ret] = '\0';

    ESP_LOGD(TAG, "SOAP запрос: %s", buf);

    /* Определяем действие из SOAP */
    esp_err_t result = ESP_OK;

    if (strstr(buf, "SetAVTransportURI")) {
        /* Парсим URL из SOAP тела */
        char *url_start = strstr(buf, "<CurrentURI>");
        if (url_start) {
            url_start += strlen("<CurrentURI>");
            char *url_end = strstr(url_start, "</CurrentURI>");
            if (url_end) {
                size_t url_len = url_end - url_start;
                if (url_len > 0 && url_len < sizeof(s_current_url) - 1) {
                    memcpy(s_current_url, url_start, url_len);
                    s_current_url[url_len] = '\0';
                    ESP_LOGI(TAG, "DLNA SetAVTransportURI: %s", s_current_url);
                }
            }
        }
        char *title_start = strstr(buf, "<CurrentURIMetaData>");
        if (title_start) {
            title_start += strlen("<CurrentURIMetaData>");
            char *title_end = strstr(title_start, "</CurrentURIMetaData>");
            if (title_end) {
                size_t title_len = title_end - title_start;
                if (title_len > 0 && title_len < sizeof(s_current_title) - 1) {
                    memcpy(s_current_title, title_start, title_len);
                    s_current_title[title_len] = '\0';
                    ESP_LOGI(TAG, "DLNA Track: %s", s_current_title);
                }
            }
        }
        result = dlna_renderer_set_track(s_current_url, s_current_title);
        if (result == ESP_OK) {
            result = dlna_renderer_play();
        }
    } else if (strstr(buf, "<Play>")) {
        result = dlna_renderer_play();
    } else if (strstr(buf, "<Pause>")) {
        result = dlna_renderer_pause();
    } else if (strstr(buf, "<Stop>")) {
        result = dlna_renderer_stop_playback();
    } else if (strstr(buf, "<Seek>")) {
        char *unit_start = strstr(buf, "<Unit>");
        char *target_start = strstr(buf, "<Target>");
        if (unit_start && target_start) {
            unit_start += strlen("<Unit>");
            char *unit_end = strstr(unit_start, "</Unit>");
            target_start += strlen("<Target>");
            char *target_end = strstr(target_start, "</Target>");
            if (unit_end && target_end) {
                size_t unit_len = unit_end - unit_start;
                size_t target_len = target_end - target_start;
                if (unit_len > 0 && unit_len < 32 && target_len > 0 && target_len < 64) {
                    char unit[32] = {0};
                    char target[64] = {0};
                    memcpy(unit, unit_start, unit_len);
                    memcpy(target, target_start, target_len);
                    result = dlna_renderer_seek(unit, target);
                }
            }
        }
        if (result != ESP_OK) result = ESP_OK;
    } else if (strstr(buf, "SetVolume")) {
        char *vol_start = strstr(buf, "<DesiredVolume>");
        if (vol_start) {
            vol_start += strlen("<DesiredVolume>");
            char *vol_end = strstr(vol_start, "</DesiredVolume>");
            if (vol_end) {
                int vol = atoi(vol_start);
                dlna_renderer_set_volume(vol);
            }
        }
        result = ESP_OK;
    } else if (strstr(buf, "SetMute")) {
        char *mute_start = strstr(buf, "<DesiredMute>");
        if (mute_start) {
            mute_start += strlen("<DesiredMute>");
            char *mute_end = strstr(mute_start, "</DesiredMute>");
            if (mute_end) {
                bool mute = (atoi(mute_start) != 0);
                dlna_renderer_set_mute(mute);
            }
        }
        result = ESP_OK;
    } else if (strstr(buf, "GetVolume")) {
        int vol;
        dlna_renderer_get_volume(&vol);
        /* Отправляем SOAP ответ с текущей громкостью */
        char response[512];
        int len = snprintf(response, sizeof(response),
            "<?xml version=\"1.0\"?>\n"
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"\n"
            " s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\n"
            "<s:Body>\n"
            "<u:GetVolumeResponse xmlns:u=\"urn:schemas-upnp-org:service:RenderingControl:1\">\n"
            "<CurrentVolume>%d</CurrentVolume>\n"
            "</u:GetVolumeResponse>\n"
            "</s:Body>\n"
            "</s:Envelope>\n", vol);
        httpd_resp_set_type(req, "text/xml");
        httpd_resp_send(req, response, len);
        return ESP_OK;
    } else if (strstr(buf, "GetMute")) {
        bool mute;
        dlna_renderer_get_mute(&mute);
        char response[512];
        int len = snprintf(response, sizeof(response),
            "<?xml version=\"1.0\"?>\n"
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"\n"
            " s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\n"
            "<s:Body>\n"
            "<u:GetMuteResponse xmlns:u=\"urn:schemas-upnp-org:service:RenderingControl:1\">\n"
            "<CurrentMute>%d</CurrentMute>\n"
            "</u:GetMuteResponse>\n"
            "</s:Body>\n"
            "</s:Envelope>\n", mute ? 1 : 0);
        httpd_resp_set_type(req, "text/xml");
        httpd_resp_send(req, response, len);
        return ESP_OK;
    } else if (strstr(buf, "GetTransportInfo")) {
        int state;
        dlna_renderer_get_state(&state);
        const char *state_str = "STOPPED";
        if (state == 1) state_str = "PLAYING";
        else if (state == 2) state_str = "PAUSED_PLAYBACK";
        char response[512];
        int len = snprintf(response, sizeof(response),
            "<?xml version=\"1.0\"?>\n"
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"\n"
            " s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\n"
            "<s:Body>\n"
            "<u:GetTransportInfoResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\">\n"
            "<CurrentTransportState>%s</CurrentTransportState>\n"
            "<CurrentTransportStatus>OK</CurrentTransportStatus>\n"
            "<CurrentSpeed>1</CurrentSpeed>\n"
            "</u:GetTransportInfoResponse>\n"
            "</s:Body>\n"
            "</s:Envelope>\n", state_str);
        httpd_resp_set_type(req, "text/xml");
        httpd_resp_send(req, response, len);
        return ESP_OK;
    } else if (strstr(buf, "GetPositionInfo")) {
        uint32_t position_ms = 0;
        if (s_audio_pipeline != NULL) {
            audio_pipeline_get_position(s_audio_pipeline, &position_ms);
        }
        /* Конвертируем мс в формат HH:MM:SS */
        int hh = position_ms / 3600000;
        int mm = (position_ms % 3600000) / 60000;
        int ss = (position_ms % 60000) / 1000;
        char time_str[16];
        snprintf(time_str, sizeof(time_str), "%d:%02d:%02d", hh, mm, ss);
        char response[1024];
        int len = snprintf(response, sizeof(response),
            "<?xml version=\"1.0\"?>\n"
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"\n"
            " s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\n"
            "<s:Body>\n"
            "<u:GetPositionInfoResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\">\n"
            "<Track>1</Track>\n"
            "<TrackDuration>0:00:00</TrackDuration>\n"
            "<TrackMetaData>&lt;DIDL-Lite&gt;&lt;dc:title>%s&lt;/dc:title&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>\n"
            "<TrackURI>%s</TrackURI>\n"
            "<RelTime>%s</RelTime>\n"
            "<AbsTime>%s</AbsTime>\n"
            "<RelCount>0</RelCount>\n"
            "<AbsCount>0</AbsCount>\n"
            "</u:GetPositionInfoResponse>\n"
            "</s:Body>\n"
            "</s:Envelope>\n", s_current_title[0] ? s_current_title : "Unknown", s_current_url[0] ? s_current_url : "", time_str, time_str);
        httpd_resp_set_type(req, "text/xml");
        httpd_resp_send(req, response, len);
        return ESP_OK;
    } else if (strstr(buf, "GetProtocolInfo")) {
        char response[512];
        int len = snprintf(response, sizeof(response),
            "<?xml version=\"1.0\"?>\n"
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"\n"
            " s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\n"
            "<s:Body>\n"
            "<u:GetProtocolInfoResponse xmlns:u=\"urn:schemas-upnp-org:service:ConnectionManager:1\">\n"
            "<Source></Source>\n"
            "<Sink>http-get:*:audio/mpeg:*</Sink>\n"
            "</u:GetProtocolInfoResponse>\n"
            "</s:Body>\n"
            "</s:Envelope>\n");
        httpd_resp_set_type(req, "text/xml");
        httpd_resp_send(req, response, len);
        return ESP_OK;
    } else if (strstr(buf, "GetCurrentConnectionIDs")) {
        char response[512];
        int len = snprintf(response, sizeof(response),
            "<?xml version=\"1.0\"?>\n"
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"\n"
            " s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\n"
            "<s:Body>\n"
            "<u:GetCurrentConnectionIDsResponse xmlns:u=\"urn:schemas-upnp-org:service:ConnectionManager:1\">\n"
            "<ConnectionIDs>0</ConnectionIDs>\n"
            "</u:GetCurrentConnectionIDsResponse>\n"
            "</s:Body>\n"
            "</s:Envelope>\n");
        httpd_resp_set_type(req, "text/xml");
        httpd_resp_send(req, response, len);
        return ESP_OK;
    }

    /* Отправляем ответ по умолчанию */
    char response[512];
    int len = snprintf(response, sizeof(response),
        "<?xml version=\"1.0\"?>\n"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"\n"
        " s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\n"
        "<s:Body>\n"
        "<u:Response xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\">\n"
        "<Result>%d</Result>\n"
        "</u:Response>\n"
        "</s:Body>\n"
        "</s:Envelope>\n", result == ESP_OK ? 0 : 1);
    httpd_resp_set_type(req, "text/xml");
    httpd_resp_send(req, response, len);
    return ESP_OK;
}

/* Обработчик GENA подписки (SUBSCRIBE / UNSUBSCRIBE) */
static esp_err_t event_subscribe_handler(httpd_req_t *req)
{
    char buf[512];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) {
        if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
            httpd_resp_send_408(req);
        }
        return ESP_FAIL;
    }
    buf[ret] = '\0';

    ESP_LOGD(TAG, "GENA запрос: %s", buf);

    /* Инициализируем систему подписок при первом запросе */
    if (s_subs_mutex == NULL) {
        dlna_subscriptions_init();
    }

    /* Определяем сервис из URL */
    const char *service_type = NULL;
    if (strstr(req->uri, "avtransport")) {
        service_type = "AVTransport";
    } else if (strstr(req->uri, "renderingcontrol")) {
        service_type = "RenderingControl";
    } else if (strstr(req->uri, "connectionmanager")) {
        service_type = "ConnectionManager";
    }

    /* Проверяем метод: UNSUBSCRIBE */
    bool is_unsubscribe = strstr(buf, "UNSUBSCRIBE") != NULL;

    if (is_unsubscribe) {
        /* Удаляем подписку по SID */
        char *sid_start = strstr(buf, "SID: ");
        if (sid_start) {
            sid_start += strlen("SID: ");
            char *sid_end = strstr(sid_start, "\r\n");
            if (sid_end) {
                size_t sid_len = sid_end - sid_start;
                if (sid_len > 0 && sid_len < 63) {
                    char sid[64];
                    memcpy(sid, sid_start, sid_len);
                    sid[sid_len] = '\0';
                    dlna_subscription_remove(sid);
                }
            }
        }
        httpd_resp_set_status(req, "200 OK");
        httpd_resp_set_type(req, "text/xml");
        httpd_resp_set_hdr(req, "CONTENT-LENGTH", "0");
        httpd_resp_send(req, NULL, 0);
        return ESP_OK;
    }

    /* SUBSCRIBE - парсим CALLBACK и TIMEOUT заголовки */
    char callback_url[256] = {0};
    char *cb_start = strstr(buf, "CALLBACK: <");
    if (cb_start) {
        cb_start += strlen("CALLBACK: <");
        char *cb_end = strstr(cb_start, ">");
        if (cb_end) {
            size_t cb_len = cb_end - cb_start;
            if (cb_len > 0 && cb_len < sizeof(callback_url) - 1) {
                memcpy(callback_url, cb_start, cb_len);
                callback_url[cb_len] = '\0';
            }
        }
    }

    int timeout_seconds = DLNA_SUBSCRIBE_TIMEOUT;
    char *timeout_start = strstr(buf, "TIMEOUT: Second-");
    if (timeout_start) {
        timeout_start += strlen("TIMEOUT: Second-");
        timeout_seconds = atoi(timeout_start);
    }

    if (callback_url[0] == '\0' || !service_type) {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_type(req, "text/xml");
        httpd_resp_send(req, NULL, 0);
        return ESP_FAIL;
    }

    char sid[64];
    esp_err_t add_ret = dlna_subscription_add(service_type, callback_url, timeout_seconds, sid, sizeof(sid));
    if (add_ret != ESP_OK) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        httpd_resp_set_type(req, "text/xml");
        httpd_resp_send(req, NULL, 0);
        return ESP_FAIL;
    }

    /* Отправляем ответ 200 OK с SID и timeout */
    httpd_resp_set_status(req, "200 OK");
    httpd_resp_set_type(req, "text/xml");
    httpd_resp_set_hdr(req, "SID", sid);
    char timeout_hdr[32];
    snprintf(timeout_hdr, sizeof(timeout_hdr), "Second-%d", timeout_seconds);
    httpd_resp_set_hdr(req, "TIMEOUT", timeout_hdr);
    httpd_resp_set_hdr(req, "CONTENT-LENGTH", "0");
    httpd_resp_send(req, NULL, 0);

    ESP_LOGI(TAG, "GENA SUBSCRIBE принят: sid=%s, service=%s, callback=%s", sid, service_type, callback_url);
    return ESP_OK;
}

/* Регистрация URI обработчиков */
static esp_err_t register_uri_handlers(httpd_handle_t server)
{
    httpd_uri_t desc_uri = {
        .uri = "/description.xml",
        .method = HTTP_GET,
        .handler = description_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &desc_uri);

    httpd_uri_t scpd_av_uri = {
        .uri = "/scpd/avtransport.xml",
        .method = HTTP_GET,
        .handler = scpd_avtransport_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &scpd_av_uri);

    httpd_uri_t scpd_rc_uri = {
        .uri = "/scpd/renderingcontrol.xml",
        .method = HTTP_GET,
        .handler = scpd_renderingcontrol_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &scpd_rc_uri);

    httpd_uri_t scpd_cm_uri = {
        .uri = "/scpd/connectionmanager.xml",
        .method = HTTP_GET,
        .handler = scpd_connectionmanager_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &scpd_cm_uri);

    httpd_uri_t control_uri = {
        .uri = "/*",
        .method = HTTP_POST,
        .handler = soap_control_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &control_uri);

    httpd_uri_t event_uri = {
        .uri = "/*",
        .method = HTTP_SUBSCRIBE,
        .handler = event_subscribe_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &event_uri);

    return ESP_OK;
}

/* ============================================================================
 * Публичные функции HTTP сервера
 * ============================================================================ */

esp_err_t dlna_http_server_start(void)
{
    if (s_httpd != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 49152;
    config.ctrl_port = 32769;
    config.max_uri_handlers = 16;
    config.max_resp_headers = 8;
    config.backlog_conn = 5;
    config.lru_purge_enable = true;

    esp_err_t ret = httpd_start(&s_httpd, &config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Не удалось запустить HTTP сервер: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = register_uri_handlers(s_httpd);
    if (ret != ESP_OK) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
        return ret;
    }

    ESP_LOGI(TAG, "HTTP сервер DLNA запущен на порту %d", config.server_port);
    return ESP_OK;
}

esp_err_t dlna_http_server_stop(void)
{
    if (s_httpd == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret = httpd_stop(s_httpd);
    if (ret == ESP_OK) {
        s_httpd = NULL;
        ESP_LOGI(TAG, "HTTP сервер DLNA остановлен");
    }
    return ret;
}

bool dlna_http_server_is_running(void)
{
    return s_httpd != NULL;
}
