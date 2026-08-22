# mjpeg_source_sd.c 内部用 #if CONFIG_EPASS_MJPEG_SOURCE_SD 保护（关闭时编译为空），
# 因此始终编译并始终链接 sdmmc/fatfs，避免 CMake 两遍处理时条件依赖失效。
idf_component_register(
    SRCS "app_main.c" "lvgl_demo_ui.c" "display/nv3007.c"
         "video/mjpeg_player.c" "video/mjpeg_source_flash.c" "video/mjpeg_source_sd.c"
         "ui/app.c" "ui/player.c" "ui/menu.c" "ui/sd_font.c" "ui/sd_card.c"
         "ui/anim_source.c" "ui/battery_source.c" "ui/battery_widget.c"
         "ui/friend_overlay.c" "ui/settings_store.c"
         "wifi/wifi_discovery.c" "wifi/bump_transfer.c" "wifi/phone_sync.c"
         "input/adc_keys.c"
         "assets/font_cn_16.c" "assets/font_cn_24.c"
    INCLUDE_DIRS "." "display" "video" "ui" "input" "wifi"
    PRIV_REQUIRES esp_lcd lvgl esp_lvgl_port driver esp_new_jpeg esp_timer sdmmc fatfs esp_adc esp_driver_ledc esp_wifi esp_netif nvs_flash cjson lwip esp_event esp_hw_support spi_flash esp_psram esp_app_format esp_http_server
    EMBED_FILES "assets/intro.mjpeg" "assets/loop.mjpeg"
)
