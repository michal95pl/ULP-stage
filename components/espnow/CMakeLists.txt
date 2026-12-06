idf_component_register(
    SRCS "espnow_manager.c"
    INCLUDE_DIRS "include"
    REQUIRES common
    PRIV_REQUIRES esp_wifi
)