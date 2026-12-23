#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Pollable Ethernet diagnostic state.
 *
 * IPv4 fields use network byte order, matching esp_netif_ip_info_t. A caller
 * can pass their addresses to IP2STR by wrapping them in esp_ip4_addr_t.
 */
typedef struct {
    bool started;
    bool link_up;
    bool dhcp_has_address;
    uint32_t ip_address;
    uint32_t netmask;
    uint32_t gateway;
    uint16_t speed_mbps;
    bool full_duplex;
    uint8_t mac[6];
    uint32_t gateway_ping_sent;
    uint32_t gateway_ping_received;
    bool gateway_ping_completed;
} p4_ethernet_status_t;

/**
 * @brief Start the onboard IP101GRI Ethernet port and its DHCP diagnostic.
 *
 * The component owns the ESP32-P4 EMAC, the IP101GRI PHY, and the board's RMII
 * pins. It logs link parameters and DHCP configuration, then pings the default
 * gateway five times. Concurrent or repeated calls are rejected. There is no
 * stop API; the driver and its background services remain active until reboot.
 *
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE if startup is in progress or
 *         complete, or an error from the Ethernet or network stack initialization.
 */
esp_err_t p4_ethernet_start(void);

/**
 * @brief Copy the current Ethernet state for polling from another task.
 *
 * The returned snapshot is internally synchronized and does not retain any
 * pointers owned by the component.
 *
 * @param[out] status Destination for the status snapshot.
 * @return ESP_OK, or ESP_ERR_INVALID_ARG if status is NULL.
 */
esp_err_t p4_ethernet_get_status(p4_ethernet_status_t *status);

#ifdef __cplusplus
}
#endif
