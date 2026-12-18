idf_component_register(
    SRCS "waveshare_rgb_lcd_port.c" "main.c" "lvgl_port.c" "wifi_manager.c" "timezone.c" # ai-generated: no rewrites. service: Cursor. family: Grok 4.7
    INCLUDE_DIRS "."
    REQUIRES ui chronodot esp_lcd espressif__esp_lcd_touch_gt911
    PRIV_REQUIRES esp_wifi nvs_flash gcal_oauth gcal_api
)
idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_compile_options(${lvgl_lib} PRIVATE -Wno-format)