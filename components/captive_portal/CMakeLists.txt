# Компонент captive_portal — точка доступа для первичной настройки Wi-Fi
#
# Когда устройство не может подключиться к известной сети, оно запускает
# точку доступа (AP) с веб-формой для ввода SSID и пароля.
# DNS сервер перенаправляет все запросы на страницу настройки.

idf_component_register(SRCS "src/captive_portal.c"
                      INCLUDE_DIRS "include"
                      REQUIRES driver esp_netif esp_wifi esp_event esp_http_server lwip settings nvs_flash
                      PRIV_REQUIRES wifi_sta)
