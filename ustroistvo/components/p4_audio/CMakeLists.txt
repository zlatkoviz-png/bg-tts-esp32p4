idf_component_register(
    SRCS "p4_audio.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_driver_i2c
    PRIV_REQUIRES
        esp_codec_dev
        esp_driver_gpio
        esp_driver_i2s
        p4_board
        p4_io_expander_070
)
