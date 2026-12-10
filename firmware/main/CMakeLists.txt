file(GLOB ASSET_SRCS "assets/*.c")
idf_component_register(
    SRCS "main.c" "frame.c" "face.c" "snake.c" "ui.c" "ble_link.c" "ota.c" ${ASSET_SRCS}
    INCLUDE_DIRS "." "assets"
    REQUIRES board lvgl__lvgl json esp_hw_support bt nvs_flash esp_timer app_update esp_app_format
)
