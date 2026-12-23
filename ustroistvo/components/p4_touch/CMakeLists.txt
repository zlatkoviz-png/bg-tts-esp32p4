idf_component_register(
    SRCS "p4_touch.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_driver_i2c
        esp_lcd_touch_gt911
        p4_board
    PRIV_REQUIRES
        esp_driver_gpio
        p4_display
        p4_io_expander_070
)
