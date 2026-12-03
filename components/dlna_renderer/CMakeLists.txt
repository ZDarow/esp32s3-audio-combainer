idf_component_register(SRCS "src/dlna_ssdp.c"
                     INCLUDE_DIRS "include"
                     REQUIRES driver esp_http_client esp_netif esp_wifi lwip)
