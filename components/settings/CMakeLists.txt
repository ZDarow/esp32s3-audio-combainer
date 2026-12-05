# Компонент settings — хранение пользовательских настроек в NVS
#
# Сохраняет: яркость, язык, таймер выключения, громкость
# Данные сохраняются между перезагрузками через ESP-IDF NVS

idf_component_register(SRCS "src/settings.c"
                      INCLUDE_DIRS "include"
                      REQUIRES nvs_flash)
