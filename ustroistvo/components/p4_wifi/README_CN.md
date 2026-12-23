# p4_wifi

[English](README.md) | 中文

通过板上 ESP32-C6 实现的 2.4 GHz Wi-Fi 客户端（Station）。C6 运行 ESP-Hosted，通过 SDIO 和 P4 相连。
连上之后，标准的 `esp_wifi` / `esp_netif` / lwIP API 和在普通 ESP32 上一样使用。

## 硬件

三块板相同。C6 必须运行 ESP-Hosted 3.0.7 （记录日为2026年11月4日）协处理器固件（`c6_firmware/`，只需烧一次）。

| 信号 | ESP32-P4 | ESP32-C6 |
| --- | --- | --- |
| SDIO CLK | GPIO18 | GPIO19 |
| SDIO CMD | GPIO19 | GPIO18 |
| SDIO D0-D3 | GPIO14-GPIO17 | GPIO20-GPIO23 |
| C6 复位（低电平复位） | GPIO54 | EN |
| SDIO 控制器 | 槽 1（槽 0 是 SD 卡） | |

## API

| 函数 | 作用 |
| --- | --- |
| `p4_wifi_connect(ssid, password)` | 连接并等待 DHCP（30 秒，重试 5 次） |
| `p4_wifi_connect_with_config(&config, &ip_info)` | 同上，可设超时和重试次数，并返回 IP |
| `p4_wifi_scan(records, &count)` | 扫描热点（阻塞） |
| `p4_wifi_disconnect()` | 断开热点（驱动保持就绪） |

## 示例

`CMakeLists.txt`：`REQUIRES p4_wifi`。第一次编译前，把 ESP-Hosted 的配置加到你的项目里：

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

## 注意

- 只支持 2.4 GHz（ESP32-C6 没有 5 GHz）。
- **连接和重连。** `p4_wifi_connect_with_config()` 一直等到 DHCP 拿到地址才返回 `ESP_OK`；超过 `timeout_ms`
  返回 `ESP_ERR_TIMEOUT`（0 表示一直等），连续重试 `max_retries` 次还连不上返回 `ESP_FAIL`。
  连上以后如果掉线，组件也会自动重连，同样最多连续重试 `max_retries` 次，每次拿到地址后计数清零；
  重试用完就停下，要再调用一次连接函数。`p4_wifi_connect()` 等于 30 秒超时、重试 5 次。
- 第一次调用时组件会初始化 `esp_netif`、默认事件循环和 Wi-Fi 驱动，并启动 Station。扫描也会做这一步，
  所以扫描完马上连接不用重新初始化。
- 密码只放在 C6 的 RAM 里（`WIFI_STORAGE_RAM`），组件不保存。需要记住的话请自己存（例如加密的 NVS）。
- 已经连着的时候再连接，会先断开当前热点，再按新设置连接。`p4_wifi_disconnect()` 只断开热点，驱动保持运行。
  组件成功启动 Wi-Fi 后不会再反初始化它，因为 ESP-Hosted 后面的 C6 在 `esp_wifi_deinit()` 之后不能可靠地恢复。
- `idf_component.yml` 会下载 ESP-Hosted。已经有 `sdkconfig` 的项目，要用 `idf.py menuconfig`
  或删掉 `sdkconfig` 重新生成，配置片段才会生效。
- 出现 SDIO 错误或重试时，把 `CONFIG_ESP_HOSTED_HOST_SDIO_CLK_KHZ` 从 40000 降到 20000。
