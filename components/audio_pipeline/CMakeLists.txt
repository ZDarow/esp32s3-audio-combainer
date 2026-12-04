idf_component_register(SRCS "src/audio_pipeline.c"
                      "src/radio_prebuffer.c"
                      "src/icy_metadata.c"
                      "src/minimp3.c"
                      INCLUDE_DIRS "include"
                      REQUIRES driver esp_http_client esp_netif
                      PRIV_REQUIRES mbedtls)
