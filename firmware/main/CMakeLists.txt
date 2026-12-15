file(GLOB ASSET_SRCS "assets/*.c")
idf_component_register(
    SRCS "main.c" "frame.c" "termi.c" "snake.c" "ui.c" "ble_link.c" "ota.c" "audio.c" ${ASSET_SRCS}
    INCLUDE_DIRS "." "assets"
    REQUIRES board lvgl__lvgl json esp_hw_support bt nvs_flash esp_timer app_update esp_app_format esp_driver_i2s
             esp_driver_gpio espressif__esp_codec_dev
    EMBED_FILES "../../design/sounds/battery_low.wav" "../../design/sounds/claude_limit.wav"
                "../../design/sounds/site_down.wav" "../../design/sounds/volume.wav"
                "../../design/sounds/connected.wav" "../../design/sounds/disconnected.wav"
)
