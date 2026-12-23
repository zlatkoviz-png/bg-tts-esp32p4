# p4_ethernet

English | [中文](README_CN.md)

10/100 Mbit/s Ethernet on the RJ45 port: starts the ESP32-P4 EMAC with the
onboard PHY and gets an address by DHCP. After that, use sockets, HTTP or
MQTT as usual (lwIP / `esp_netif`).

## Hardware

Same on all three boards.

| Item | Value |
| --- | --- |
| PHY | IC+ IP101GRI, RMII, PHY address 1 |
| MDC / MDIO | GPIO31 / GPIO52 |
| PHY reset (low = reset) | GPIO51 |
| RMII REF_CLK (50 MHz in) | GPIO50 |
| TX_EN, TXD0, TXD1 | GPIO49, GPIO34, GPIO35 |
| CRS_DV, RXD0, RXD1 | GPIO28, GPIO29, GPIO30 |

## API

| Function | Purpose |
| --- | --- |
| `p4_ethernet_start()` | Start Ethernet and DHCP (once; runs until reboot) |
| `p4_ethernet_get_status(&status)` | Link, speed, duplex, IP / netmask / gateway, MAC |

## Example

`CMakeLists.txt`: `REQUIRES p4_ethernet`. `sdkconfig.defaults`:
`CONFIG_ETH_USE_ESP32_EMAC=y`.

```c
#include "esp_netif.h"
#include "p4_ethernet.h"

ESP_ERROR_CHECK(p4_ethernet_start());

p4_ethernet_status_t st;
do {
    vTaskDelay(pdMS_TO_TICKS(500));
    p4_ethernet_get_status(&st);
} while (!st.dhcp_has_address);

esp_ip4_addr_t ip = {.addr = st.ip_address};
printf("IP " IPSTR ", %u Mbit/s %s duplex\n", IP2STR(&ip),
       st.speed_mbps, st.full_duplex ? "full" : "half");
// Sockets, esp_http_client, MQTT ... work from here on.
```

## Notes

- `p4_ethernet_start()` calls `esp_netif_init()` and creates the default
  event loop when needed, so it works next to Wi-Fi and 4G. Call it once: a
  second call returns `ESP_ERR_INVALID_STATE`; Ethernet runs until reboot,
  there is no stop.
- Instead of polling you can register for `IP_EVENT_ETH_GOT_IP`. The IPv4
  fields of the status are in network byte order, as in
  `esp_netif_ip_info_t`, so `IP2STR` prints them.
- After the address, the component pings the gateway five times and logs
  the result (`gateway_ping_*` in the status): a quick cable check.
- Unplugging and plugging the cable is handled: link and DHCP come back by
  themselves.
- Keep the component's `idf_component.yml`: it fetches the PHY driver
  `espressif/ip101`.
