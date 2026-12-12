idf_component_register(SRCS "app_main.c" "display.c" "svc_device.c" "net_fetch.c" "sound.c" "photo.c" "family.c" "quran.c" "schools_dl.c" "voice.c" "speedtest.c"
                       INCLUDE_DIRS "."
                       REQUIRES homedeck_ui esp_wifi esp_netif esp_event nvs_flash esp_http_client esp_http_server
                                esp-tls mbedtls esp_driver_ledc esp_timer)
idf_build_set_property(COMPILE_DEFINITIONS "LV_COLOR_FORMAT_DEFAULT=LV_COLOR_FORMAT_RGB565;LV_COLOR_DEPTH=16" APPEND)
