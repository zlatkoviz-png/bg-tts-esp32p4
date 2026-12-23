# p4_board

[English](README.md) | 中文

选择板子，并给每个引脚和板上功能定义一个宏，让同一份代码能在三块板上编译。其他所有组件都包含
`p4_board.h`。

## 选择板子

menuconfig：**Chipsee ESP32-P4 board → Board**，或者用项目里对应的默认配置文件
（`sdkconfig.defaults.p4_050`、`_070`、`_101`）。

| 板子 | 屏幕 | Kconfig 选项 |
| --- | --- | --- |
| EPC-ESP32P4-050 | 5 寸，界面 1280 x 720 | `CONFIG_P4_BOARD_050` |
| EPC-ESP32P4-070 | 7 寸，界面 1024 x 600 | `CONFIG_P4_BOARD_070` |
| AIO-ESP32P4-101 | 10.1 寸，界面 1280 x 800 | `CONFIG_P4_BOARD_101` |

## 宏

```c
#include "p4_board.h"

#if P4_BOARD_HAS_RELAY
    p4_relay_init();
#endif
printf("%s, buzzer on GPIO%d\n", P4_BOARD_MODEL, P4_BOARD_BUZZER_GPIO);
```

| 宏 | 含义 |
| --- | --- |
| `P4_BOARD_IS_050`、`_IS_070`、`_IS_101` | 所选板子为 1 |
| `P4_BOARD_MODEL`、`P4_BOARD_TITLE`、`P4_BOARD_SIZE_INCH` | 名称，例如 "EPC-ESP32P4-050" |
| `P4_BOARD_*_GPIO` | 某个功能的引脚；在 7 寸的 IO 扩展芯片上或没有这个功能时为 -1 |
| `P4_BOARD_HAS_*` | 板子有这个功能时为 1（CAN、继电器、摄像头、隔离 IO 等） |
| `P4_BOARD_RS485_CHANNELS`、`P4_BOARD_EXT_GPIO_COUNT`、`P4_BOARD_SPEAKERS`、`P4_BOARD_TOUCH_MAX_POINTS` | 数量 |
| `P4_BOARD_ID` | 50、70 或 101（Modbus / RS485 演示用） |

## 三块板相同的引脚

| 功能 | 引脚 | 组件 |
| --- | --- | --- |
| I2C0（共用总线） | SDA GPIO7，SCL GPIO8 | 地址见下表 |
| 屏幕背光 PWM | GPIO26 | `p4_display` |
| RTC /INT | GPIO0 | `p4_rtc` |
| 音频 I2S | MCLK 13，SCLK 12，LRCK 10，DSDIN 9，ASDOUT 11 | `p4_audio` |
| CAN | TX GPIO22，RX GPIO21 | `p4_can` |
| RS232-0 / RS232-2 | TX 37 / RX 38，TX 3 / RX 2 | `p4_rs232` |
| RS485_3 | TX GPIO5，RX GPIO4 | `p4_rs485`、`p4_modbus` |
| microSD（SDMMC 槽 0） | CLK 43，CMD 44，D0-D3 39-42 | `p4_sdcard` |
| ESP32-C6（SDIO 槽 1） | CLK 18，CMD 19，D0-D3 14-17，复位 GPIO54 | `p4_wifi`、`p4_ble` |
| 以太网 RMII | MDC 31，MDIO 52，复位 51，REF_CLK 50，TX_EN 49，TXD0/1 34/35，CRS_DV 28，RXD0/1 29/30 | `p4_ethernet` |
| USB 2.0 高速主机 | 专用引脚 → USB2514B Hub | `p4_usb_host`、`p4_4g` |
| MIPI-DSI 屏幕、MIPI-CSI 摄像头 | 专用引脚 | `p4_display`、`p4_camera` |

| I2C 器件 | 地址 | 组件 |
| --- | --- | --- |
| 音频编解码 ES8389 | 0x10 | `p4_audio` |
| 触摸 GT911 | 0x5D（或 0x14） | `p4_touch` |
| RTC RX-8025T | 0x32 | `p4_rtc` |
| 摄像头 OV5647（选配，不提供） | 0x36 | `p4_camera` |
| FRAM FM24W256 | 0x50 | `p4_fram` |
| IMU LSM6DS3TR-C | 0x6A | `p4_gyro` |
| IO 扩展芯片 PCA9535（只有 7 寸） | 0x21 | `p4_io_expander_070` |

## EPC-ESP32P4-050（5 寸）

| 功能 | 引脚 | 宏 |
| --- | --- | --- |
| 触摸复位 / INT | GPIO23 / GPIO33 | `P4_BOARD_TOUCH_RESET_GPIO`、`P4_BOARD_TOUCH_INT_GPIO` |
| 蜂鸣器 | GPIO46 | `P4_BOARD_BUZZER_GPIO` |
| 喇叭功放使能 | GPIO53 | `P4_BOARD_SPEAKER_GPIO` |
| IMU INT1 | GPIO20 | `P4_BOARD_GYRO_INT_GPIO` |
| 状态灯（红，低电平亮） | GPIO32 | `P4_BOARD_STATUS_LED_GPIO` |
| RS485_4 | TX GPIO48，RX GPIO47 | |
| I2C 排针 | 共用的 I2C0 总线 | `P4_BOARD_HAS_I2C_HEADER` |

## EPC-ESP32P4-070（7 寸）

| 功能 | 引脚 | 宏 |
| --- | --- | --- |
| 触摸 INT | GPIO33 | `P4_BOARD_TOUCH_INT_GPIO` |
| IO 扩展芯片 /INT | GPIO20 | `P4_EXIO_INT_GPIO` |
| RS485_4 | TX GPIO48，RX GPIO47 | |
| 主接口 GPIO | GPIO23（13）、GPIO27（14）、GPIO32（15）、GPIO1（16） | `p4_ext_gpio` |
| 触摸复位、蜂鸣器、喇叭使能、IMU INT、状态灯、隔离 IO | PCA9535 引脚 | 见 `p4_io_expander_070` |

## AIO-ESP32P4-101（10.1 寸）

| 功能 | 引脚 | 宏 |
| --- | --- | --- |
| LCD 复位 | GPIO27 | `P4_BOARD_LCD_RESET_GPIO` |
| 触摸复位 / INT | GPIO23 / GPIO33 | `P4_BOARD_TOUCH_RESET_GPIO`、`P4_BOARD_TOUCH_INT_GPIO` |
| 蜂鸣器 | GPIO46 | `P4_BOARD_BUZZER_GPIO` |
| 喇叭功放使能 | GPIO53 | `P4_BOARD_SPEAKER_GPIO` |
| IMU INT1 | GPIO48 | `P4_BOARD_GYRO_INT_GPIO` |
| 状态灯（红，低电平亮） | GPIO32 | `P4_BOARD_STATUS_LED_GPIO` |
| 继电器线圈 | GPIO20 | `p4_relay_101` |
| 按键（KEYBOARD，低电平按下） | GPIO1 | `P4_BOARD_KEY_GPIO` |
| BOOT 键 | GPIO35（也是以太网 TXD1：只用于下载模式） | |
| EN 键 | ESP32-P4 复位 | |
