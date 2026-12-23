idf_component_register(
    SRCS "p4_wifi.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_netif
        esp_wifi
    PRIV_REQUIRES
        esp_event
        esp_hosted
        nvs_flash
)
