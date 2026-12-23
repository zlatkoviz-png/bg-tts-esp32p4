# p4_display

[English](README.md) | 中文

MIPI-DSI 液晶屏和背光。`p4_display_new()` 按 menuconfig 里选的板子初始化对应的屏幕（时序、初始化序列、复位方式），
在 PSRAM 里分配一整屏的 RGB565 帧缓冲，然后返回一个 `esp_lcd` 面板句柄；之后 DSI 控制器会不停地把帧缓冲送到屏幕上，
你往帧缓冲里画什么，屏幕上就显示什么。做界面请用 `p4_lvgl`，它基于本组件，还会处理旋转和触摸。

## 硬件

所有板子：MIPI-DSI 2 lane，RGB565 帧缓冲放在 PSRAM，背光 PWM 在 GPIO26（20 kHz）。
屏幕型号由 menuconfig 里选的板子决定。

### EPC-ESP32P4-050（5 寸）

| 项目 | 值 | 宏 |
| --- | --- | --- |
| 屏幕控制器 | ST7703 | `P4_DISPLAY_PANEL_NAME` |
| 原始分辨率 | 720 x 1280（竖屏） | `P4_DISPLAY_NATIVE_H_RES`、`_V_RES` |
| LCD 复位 | 没有（RC 复位） | |

### EPC-ESP32P4-070（7 寸）

| 项目 | 值 | 宏 |
| --- | --- | --- |
| 屏幕控制器 | EK79007 或 JD9165（menuconfig：Chipsee ESP32-P4 board → EPC-ESP32P4-070 panel） | `P4_DISPLAY_PANEL_NAME` |
| 原始分辨率 | 1024 x 600（横屏） | `P4_DISPLAY_NATIVE_H_RES`、`_V_RES` |
| LCD 复位 | 没有（RC 复位） | |

先调用 `p4_io_expander_init()`，再调用 `p4_display_new()`。

### AIO-ESP32P4-101（10.1 寸）

| 项目 | 值 | 宏 |
| --- | --- | --- |
| 屏幕控制器 | JD9365 | `P4_DISPLAY_PANEL_NAME` |
| 原始分辨率 | 800 x 1280（竖屏） | `P4_DISPLAY_NATIVE_H_RES`、`_V_RES` |
| LCD 复位 | GPIO27 | `P4_BOARD_LCD_RESET_GPIO` |

## API

| 函数 | 作用 |
| --- | --- |
| `p4_display_new(&display)` | 启动屏幕，背光关闭 |
| `p4_display_get_panel(display)` | 返回用来画图的 `esp_lcd_panel_handle_t` |
| `p4_display_set_backlight(display, percent)` | 背光亮度 0-100 % |
| `p4_display_get_backlight(display)` | 最后一次设置的亮度 |
| `p4_display_restart(display)` | 重启 DSI 链路，例如浅睡眠之后 |
| `p4_display_del(display)` | 释放所有资源 |

## 示例

`CMakeLists.txt`：`REQUIRES p4_display`

```c
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "p4_display.h"

p4_display_handle_t display;
ESP_ERROR_CHECK(p4_display_new(&display));
esp_lcd_panel_handle_t panel = p4_display_get_panel(display);

// 把屏幕填成蓝色，每次 40 行。
const int w = P4_DISPLAY_NATIVE_H_RES, rows = 40;
uint16_t *buf = heap_caps_malloc(w * rows * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA);
for (int i = 0; i < w * rows; i++) {
    buf[i] = 0x001F;  // RGB565 蓝色
}
for (int y = 0; y < P4_DISPLAY_NATIVE_V_RES; y += rows) {
    esp_lcd_panel_draw_bitmap(panel, 0, y, w, y + rows, buf);
}

ESP_ERROR_CHECK(p4_display_set_backlight(display, 80));  // 有画面后再开背光
```

## 注意

- 需要 PSRAM：`CONFIG_SPIRAM=y`。帧缓冲有 1.2-2 MB（7 寸最小，10.1 寸最大），放不进内部 RAM。
- 初始化完成时背光是关的，屏幕上可能还是上电时的乱码。先画好一帧，再调用 `p4_display_set_backlight()`。
  背光用 LEDC 输出 20 kHz PWM，亮度 0 就是关背光。
- 坐标是屏幕的原始方向：5 寸和 10.1 寸是竖屏。横屏界面由 `p4_lvgl` 用 PPA 旋转实现，本组件不改屏幕时序。
- 浅睡眠会在一帧的中间停掉 DSI 的时钟，醒来后画面会错位或者黑屏。这时调用 `p4_display_restart()` 重新走一遍上电流程
  （帧缓冲会重新分配，之前拿到的指针和注册的回调要重新获取）。
- 屏幕一直黑时，打开 `CONFIG_P4_DISPLAY_DIAGNOSTICS`（menuconfig：Chipsee ESP32-P4 board）：日志会打印 DSI 参数和
  每个启动步骤，并在应用程序画图前显示 3 秒 DSI 控制器自己的彩条。能看到彩条说明链路和屏幕都正常。
