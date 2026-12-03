idf_component_register(SRCS "src/ota_update.c"
                      "src/ota_image.c"
                      "src/ota_tar.c"
                      INCLUDE_DIRS "include"
                      REQUIRES app_update esp_partition efuse)