idf_component_register(SRCS "main.cpp" EMBED_FILES "type.bin" INCLUDE_DIRS "." "../../micro-bridge/src" "../../../include"
    PRIV_REQUIRES badge-bsp esp_driver_uart esp_timer nvs_flash esp_lcd)
