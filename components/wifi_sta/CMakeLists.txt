idf_component_register(SRCS "src/wifi_sta.c"
                     INCLUDE_DIRS "include"
                     REQUIRES driver esp_wifi esp_event esp_netif nvs_flash)
