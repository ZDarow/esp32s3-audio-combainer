#include "web_view_model.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* ============================================================================
 * Сравнение полей снэпшота проигрывателя.
 * Возвращает true если какие-то поля изменились.
 * ============================================================================ */
static bool player_changed(const web_player_snapshot_t *old,
                           const web_player_snapshot_t *new)
{
    if (old == NULL || new == NULL) return true;

    if (old->is_playing != new->is_playing) return true;
    if (old->is_paused != new->is_paused) return true;
    if (old->volume != new->volume) return true;
    if (old->position_ms != new->position_ms) return true;
    if (strcmp(old->track_title, new->track_title) != 0) return true;
    if (strcmp(old->track_artist, new->track_artist) != 0) return true;
    if (strcmp(old->track_album, new->track_album) != 0) return true;
    if (strcmp(old->track_url, new->track_url) != 0) return true;

    return false;
}

/* ============================================================================
 * Сравнение полей снэпшота Wi-Fi.
 * ============================================================================ */
static bool wifi_changed(const web_wifi_snapshot_t *old,
                         const web_wifi_snapshot_t *new)
{
    if (old == NULL || new == NULL) return true;

    if (old->connected != new->connected) return true;
    if (old->rssi != new->rssi) return true;
    if (strcmp(old->ssid, new->ssid) != 0) return true;
    if (strcmp(old->ip, new->ip) != 0) return true;

    return false;
}

/* ============================================================================
 * Сравнение полей снэпшота настроек.
 * ============================================================================ */
static bool settings_changed(const web_settings_snapshot_t *old,
                             const web_settings_snapshot_t *new)
{
    if (old == NULL || new == NULL) return true;

    if (old->brightness != new->brightness) return true;
    if (old->language != new->language) return true;
    if (old->sleep_timer != new->sleep_timer) return true;
    if (old->sleep_minutes != new->sleep_minutes) return true;

    return false;
}

/* ============================================================================
 * Сравнение полей снэпшота возможностей.
 * ============================================================================ */
static bool capabilities_changed(const web_capabilities_snapshot_t *old,
                                 const web_capabilities_snapshot_t *new)
{
    if (old == NULL || new == NULL) return true;

    if (old->supports_internet_radio != new->supports_internet_radio) return true;
    if (old->supports_dlna != new->supports_dlna) return true;
    if (old->supports_yandex_music != new->supports_yandex_music) return true;
    if (old->supports_file_playback != new->supports_file_playback) return true;
    if (old->supports_fm != new->supports_fm) return true;
    if (old->supports_bluetooth != new->supports_bluetooth) return true;
    if (old->max_volume != new->max_volume) return true;

    return false;
}

/* ============================================================================
 * web_view_snapshot_changes — сравнить два снэпшота.
 * ============================================================================ */
uint32_t web_view_snapshot_changes(const web_view_snapshot_t *old,
                                   const web_view_snapshot_t *new)
{
    if (old == NULL || new == NULL) {
        /* Если один из снэпшотов NULL — считаем, что всё изменилось. */
        return 0xFFFFFFFFu;
    }

    uint32_t changed = 0u;

    if (capabilities_changed(&old->capabilities, &new->capabilities)) {
        changed |= (1u << WEB_SECTION_CAPABILITIES);
    }
    if (player_changed(&old->player, &new->player)) {
        changed |= (1u << WEB_SECTION_PLAYER);
    }
    if (wifi_changed(&old->wifi, &new->wifi)) {
        changed |= (1u << WEB_SECTION_WIFI);
    }
    if (settings_changed(&old->settings, &new->settings)) {
        changed |= (1u << WEB_SECTION_SETTINGS);
    }
    if (old->list_count != new->list_count) {
        changed |= (1u << WEB_SECTION_LIST);
    }

    return changed;
}

/* ============================================================================
 * web_view_snapshot_init — значения по умолчанию.
 * ============================================================================ */
void web_view_snapshot_init(web_view_snapshot_t *snapshot)
{
    if (snapshot == NULL) return;

    memset(snapshot, 0, sizeof(*snapshot));

    snapshot->capabilities.supports_internet_radio = true;
    snapshot->capabilities.supports_dlna = true;
    snapshot->capabilities.supports_yandex_music = true;
    snapshot->capabilities.supports_file_playback = false;
    snapshot->capabilities.supports_fm = false;
    snapshot->capabilities.supports_bluetooth = false;
    snapshot->capabilities.max_volume = 100;

    snapshot->player.is_playing = false;
    snapshot->player.is_paused = false;
    snapshot->player.volume = 80;
    snapshot->player.position_ms = 0;
    snapshot->player.track_title[0] = '\0';
    snapshot->player.track_artist[0] = '\0';
    snapshot->player.track_album[0] = '\0';
    snapshot->player.track_url[0] = '\0';

    snapshot->wifi.connected = false;
    snapshot->wifi.rssi = 0;
    snapshot->wifi.ssid[0] = '\0';
    snapshot->wifi.ip[0] = '\0';

    snapshot->settings.brightness = 70;
    snapshot->settings.language = 0;
    snapshot->settings.sleep_timer = false;
    snapshot->settings.sleep_minutes = 0;

    snapshot->list_count = 0;
}

/* ============================================================================
 * web_view_snapshot_copy — скопировать снэпшот.
 * ============================================================================ */
void web_view_snapshot_copy(web_view_snapshot_t *dst,
                            const web_view_snapshot_t *src)
{
    if (dst == NULL || src == NULL) return;
    memcpy(dst, src, sizeof(*dst));
}