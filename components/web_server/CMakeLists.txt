idf_component_register(SRCS "src/web_view_model.c"
                      "src/web_socket.c"
                      INCLUDE_DIRS "include"
                      REQUIRES driver esp_netif esp_http_server audio_pipeline settings yandex_music
                      PRIV_REQUIRES mbedtls wifi_sta)