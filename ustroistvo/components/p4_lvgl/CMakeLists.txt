idf_component_register(
    SRCS "p4_lvgl.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_lcd
        esp_timer
        lvgl
        p4_board
        p4_display
        p4_touch
    PRIV_REQUIRES
        esp_driver_ppa
        esp_mm
        esp_hw_support
        esp_system
        heap
        p4_io_expander_070
)
