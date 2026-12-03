idf_component_register(SRCS "src/audio_pipeline.c"
                     INCLUDE_DIRS "include"
                     REQUIRES driver esp_http_client esp_netif
                     PRIV_REQUIRES mbedtls)
