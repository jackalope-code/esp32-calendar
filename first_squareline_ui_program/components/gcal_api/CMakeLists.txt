idf_component_register(
    SRCS "gcal_api.c"
    INCLUDE_DIRS "."
    REQUIRES "esp_http_client" "json" "gcal_oauth"
    PRIV_REQUIRES mbedtls
)
