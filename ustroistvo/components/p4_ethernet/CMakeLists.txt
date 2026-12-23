idf_component_register(
    SRCS "p4_ethernet.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES
        esp_event
        esp_eth
        esp_netif
        ip101
        lwip
)
