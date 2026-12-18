idf_component_register(
    SRCS "gcal_oauth.c"
    INCLUDE_DIRS "."
    REQUIRES "esp_http_client" "json" "nvs_flash" "esp_timer" "main"
    PRIV_REQUIRES mbedtls
)
