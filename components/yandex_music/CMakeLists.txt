idf_component_register(SRCS "src/yandex_auth_flow.c"
                      "src/yandex_auth_json.c"
                      "src/yandex_auth.c"
                      "src/yandex_token_store.c"
                      "src/yandex_session.c"
                      "src/yandex_catalog.c"
                      INCLUDE_DIRS "include"
                      REQUIRES esp_http_client esp_netif nvs_flash
                      PRIV_REQUIRES mbedtls)