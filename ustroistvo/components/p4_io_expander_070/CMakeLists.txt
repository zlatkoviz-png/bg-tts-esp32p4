idf_component_register(
    SRCS "p4_io_expander_070.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_driver_i2c
    PRIV_REQUIRES
        esp_driver_gpio
)
