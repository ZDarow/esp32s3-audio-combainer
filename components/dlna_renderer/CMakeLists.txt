idf_component_register(SRCS "src/dlna_ssdp.c"
                      "src/dlna_http.c"
                      INCLUDE_DIRS "include"
                      REQUIRES driver esp_http_client esp_netif esp_http_server esp_wifi lwip
                      PRIV_REQUIRES audio_pipeline)
