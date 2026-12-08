idf_component_register(
    SRCS "board.cpp" "lvgl_port.cpp" "i2c_bsp.cpp" "display_bsp.cpp" "power_bsp.cpp" "xpowers/XPowersLibInterface.cpp"
    INCLUDE_DIRS "." "xpowers" "xpowers/REG"
    REQUIRES driver esp_lcd lvgl__lvgl
    PRIV_REQUIRES esp_timer freertos espressif__esp_lcd_sh8601 waveshare__esp_lcd_touch_cst9217 waveshare__qmi8658
)
target_compile_definitions(${COMPONENT_LIB} PRIVATE XPOWERS_CHIP_AXP2101 CONFIG_XPOWERS_ESP_IDF_NEW_API)
