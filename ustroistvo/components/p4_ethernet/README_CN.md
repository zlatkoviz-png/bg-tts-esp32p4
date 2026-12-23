# p4_ethernet

[English](README.md) | 中文

RJ45 口的 10/100 Mbit/s 以太网：启动 ESP32-P4 的 EMAC 和板上 PHY，通过 DHCP 获取地址。
之后像平常一样用 socket、HTTP 或 MQTT（lwIP / `esp_netif`）。

## 硬件

三块板相同。

| 项目 | 值 |
| --- | --- |
| PHY | IC+ IP101GRI，RMII，PHY 地址 1 |
| MDC / MDIO | GPIO31 / GPIO52 |
| PHY 复位（低电平复位） | GPIO51 |
| RMII REF_CLK（50 MHz 输入） | GPIO50 |
| TX_EN、TXD0、TXD1 | GPIO49、GPIO34、GPIO35 |
| CRS_DV、RXD0、RXD1 | GPIO28、GPIO29、GPIO30 |

## API

| 函数 | 作用 |
| --- | --- |
| `p4_ethernet_start()` | 启动以太网和 DHCP（只调用一次，一直运行到重启） |
| `p4_ethernet_get_status(&status)` | 链路、速率、双工、IP/掩码/网关、MAC |

## 示例

`CMakeLists.txt`：`REQUIRES p4_ethernet`。`sdkconfig.defaults`：`CONFIG_ETH_USE_ESP32_EMAC=y`。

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
// 从这里开始可以用 socket、esp_http_client、MQTT 等。
```

## 注意

- `p4_ethernet_start()` 需要时会自己调用 `esp_netif_init()` 并创建默认事件循环，和 Wi-Fi、4G 一起用也没问题。
  它只能调用一次，再调用返回 `ESP_ERR_INVALID_STATE`；以太网启动后一直运行到重启，没有停止函数。
- 除了轮询 `p4_ethernet_get_status()`，也可以注册 `IP_EVENT_ETH_GOT_IP` 事件，拿到地址时就会收到通知。
  状态里的 IP 地址是网络字节序，和 `esp_netif_ip_info_t` 一样，可以直接用 `IP2STR` 打印。
- 拿到地址后组件会 ping 网关 5 次并把结果写进日志和状态（`gateway_ping_*`），用来快速确认网线和交换机是通的。
- 拔插网线不需要处理，链路和 DHCP 由 ESP-IDF 自己恢复。
- 保留组件里的 `idf_component.yml`：它会下载 PHY 驱动 `espressif/ip101`。
