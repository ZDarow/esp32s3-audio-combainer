idf_component_register(SRCS "src/web_view_model.c"
                      "src/web_socket.c"
                      INCLUDE_DIRS "include"
                      REQUIRES driver esp_netif esp_http_server audio_pipeline
                      PRIV_REQUIRES mbedtls)