# p4_wifi

English | [中文](README_CN.md)

2.4 GHz Wi-Fi station through the onboard ESP32-C6, which runs ESP-Hosted
and is connected to the P4 by SDIO. After connecting, the standard
`esp_wifi` / `esp_netif` / lwIP APIs work as on any ESP32.

## Hardware

Same on all three boards. The C6 must run the ESP-Hosted 3.0.7 (as of Nov 4th, 2026) coprocessor
firmware (`c6_firmware/`, flashed once).

| Signal | ESP32-P4 | ESP32-C6 |
| --- | --- | --- |
| SDIO CLK | GPIO18 | GPIO19 |
| SDIO CMD | GPIO19 | GPIO18 |
| SDIO D0-D3 | GPIO14-GPIO17 | GPIO20-GPIO23 |
| C6 reset (low = reset) | GPIO54 | EN |
| SDIO controller | Slot 1 (slot 0 is the SD card) | |

## API

| Function | Purpose |
| --- | --- |
| `p4_wifi_connect(ssid, password)` | Connect and wait for DHCP (30 s, 5 retries) |
| `p4_wifi_connect_with_config(&config, &ip_info)` | Same with your timeout / retries; returns the IP |
| `p4_wifi_scan(records, &count)` | Scan for access points (blocking) |
| `p4_wifi_disconnect()` | Leave the access point (driver stays ready) |

## Example

`CMakeLists.txt`: `REQUIRES p4_wifi`. Before the first build, add the
ESP-Hosted settings to your project:

```bash
cat components/p4_wifi/sdkconfig.defaults.fragment >> sdkconfig.defaults
```

```c
#include "p4_wifi.h"

wifi_ap_record_t aps[20];
uint16_t count = 20;
ESP_ERROR_CHECK(p4_wifi_scan(aps, &count));
for (uint16_t i = 0; i < count; i++) {
    printf("%s  ch %u  %d dBm\n", (char *)aps[i].ssid, aps[i].primary, aps[i].rssi);
}

const p4_wifi_config_t config = {
    .ssid = "my-ssid", .password = "my-password",
    .timeout_ms = 30000, .max_retries = 5,
};
esp_netif_ip_info_t ip;
ESP_ERROR_CHECK(p4_wifi_connect_with_config(&config, &ip));
printf("IP " IPSTR "\n", IP2STR(&ip.ip));
```

## Notes

- 2.4 GHz only (the ESP32-C6 has no 5 GHz).
- **Connecting and reconnecting.** `p4_wifi_connect_with_config()` returns
  `ESP_OK` once DHCP gave an address, `ESP_ERR_TIMEOUT` after `timeout_ms`
  (0 waits forever), `ESP_FAIL` after `max_retries` failed attempts in a
  row. If the link drops later, the component reconnects by itself, again
  up to `max_retries` attempts in a row (the count restarts with every
  address); after that it stops until you connect again.
  `p4_wifi_connect()` uses 30 s and 5 retries.
- The first call initializes `esp_netif`, the default event loop and the
  Wi-Fi driver and starts the station. A scan does the same, so connecting
  right after a scan needs no new initialization.
- Credentials stay in the C6's RAM (`WIFI_STORAGE_RAM`); the component does
  not store them. Keep them yourself if needed (e.g. encrypted NVS).
- Connecting while connected first leaves the current access point.
  `p4_wifi_disconnect()` only leaves the AP; the driver keeps running. Wi-Fi
  is never deinitialized after a successful start, because the C6 behind
  ESP-Hosted does not recover reliably from `esp_wifi_deinit()`.
- `idf_component.yml` fetches ESP-Hosted. A project with an existing
  `sdkconfig` must apply the fragment with `idf.py menuconfig` or by
  deleting `sdkconfig`.
- SDIO errors or retries: lower `CONFIG_ESP_HOSTED_HOST_SDIO_CLK_KHZ` from
  40000 to 20000.
