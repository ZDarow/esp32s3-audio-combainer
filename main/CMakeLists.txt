idf_component_register(SRCS "audio_player.c"
                      INCLUDE_DIRS "include"
                      REQUIRES driver audio_pipeline wifi_sta esp_wifi esp_event esp_netif dlna_renderer audio_source yandex_music web_server ota settings captive_portal)
