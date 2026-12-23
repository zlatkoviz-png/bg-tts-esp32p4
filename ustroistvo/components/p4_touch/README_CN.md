# p4_touch

[English](README.md) | 中文

电容触摸控制器 Goodix GT911，挂在共用的 I2C 总线上。组件负责复位芯片、确定 I2C 地址，然后交给你一个
`esp_lcd_touch` 句柄；读出来的坐标是屏幕原始方向的坐标，和 `p4_display` 一致。做界面时一般不直接用它，
`p4_lvgl` 会创建触摸输入，并随界面方向换算坐标。

## 硬件

所有板子：I2C0（SDA GPIO7，SCL GPIO8）。

GT911 在复位脚拉高的那一刻读取 INT 脚的电平来决定 I2C 地址：组件复位时把 INT 拉低，所以地址应该是 0x5D；
之后再依次探测 0x5D 和 0x14，用应答的那个。即使 INT 没接好，触摸也能工作。组件用轮询方式读取，
复位完成后 INT 交还给 GT911，触摸时它会输出低电平，可以用来把 P4 从浅睡眠唤醒。

### EPC-ESP32P4-050（5 寸）

| 信号 | 引脚 | 宏 |
| --- | --- | --- |
| 复位（低电平复位） | GPIO23 | `P4_BOARD_TOUCH_RESET_GPIO` |
| INT | GPIO33 | `P4_BOARD_TOUCH_INT_GPIO` |
| 原始坐标范围 | 720 x 1280 | |
| 触摸点数 | 5 | `P4_TOUCH_MAX_POINTS` |

### EPC-ESP32P4-070（7 寸）

| 信号 | 引脚 | 宏 |
| --- | --- | --- |
| 复位（低电平复位） | PCA9535 IO 扩展芯片 P11 | `P4_EXIO_TP_RST` |
| INT | GPIO33 | `P4_BOARD_TOUCH_INT_GPIO` |
| 原始坐标范围 | 1024 x 600 | |
| 触摸点数 | 5 | `P4_TOUCH_MAX_POINTS` |

先调用 `p4_io_expander_init()`，再调用 `p4_touch_new()`。

### AIO-ESP32P4-101（10.1 寸）

| 信号 | 引脚 | 宏 |
| --- | --- | --- |
| 复位（低电平复位） | GPIO23 | `P4_BOARD_TOUCH_RESET_GPIO` |
| INT | GPIO33 | `P4_BOARD_TOUCH_INT_GPIO` |
| 原始坐标范围 | 800 x 1280 | |
| 触摸点数 | 10 | `P4_TOUCH_MAX_POINTS` |

## API

| 函数 | 作用 |
| --- | --- |
| `p4_touch_new(bus, &touch)` | 复位 GT911，找到地址并启动；没有应答时返回 `ESP_ERR_NOT_FOUND` |
| `p4_touch_get_handle(touch)` | 返回 `esp_lcd_touch_handle_t`，用 `esp_lcd_touch_*` 函数读点 |
| `p4_touch_get_address(touch)` | 实际使用的 I2C 地址（0x5D 或 0x14） |
| `p4_touch_del(touch)` | 释放控制器和它的 GPIO |

## 示例

`CMakeLists.txt`：`REQUIRES p4_touch`

```c
#include "driver/i2c_master.h"
#include "p4_touch.h"

// 应用程序里只需创建一次 I2C 总线，再传给所有用到它的组件。
const i2c_master_bus_config_t bus_config = {
    .i2c_port = I2C_NUM_0,
    .sda_io_num = GPIO_NUM_7,
    .scl_io_num = GPIO_NUM_8,
    .clk_source = I2C_CLK_SRC_DEFAULT,
    .glitch_ignore_cnt = 7,
    .flags.enable_internal_pullup = true,
};
i2c_master_bus_handle_t bus;
ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));

p4_touch_handle_t touch;
ESP_ERROR_CHECK(p4_touch_new(bus, &touch));
esp_lcd_touch_handle_t tp = p4_touch_get_handle(touch);

// 每 20 ms 读一次：先从芯片读数据，再取出触摸点。
while (true) {
    esp_lcd_touch_point_data_t points[P4_TOUCH_MAX_POINTS];
    uint8_t count = 0;
    esp_lcd_touch_read_data(tp);
    esp_lcd_touch_get_data(tp, points, &count, P4_TOUCH_MAX_POINTS);
    for (int i = 0; i < count; i++) {
        printf("point %d: x=%u y=%u\n", i, points[i].x, points[i].y);
    }
    vTaskDelay(pdMS_TO_TICKS(20));
}
```

## 注意

- `CONFIG_ESP_LCD_TOUCH_MAX_POINTS` 至少要设成 `P4_TOUCH_MAX_POINTS`（本项目设的是 10），
  否则 10.1 寸上多出来的点会被丢掉。
- 组件用自己的读取函数替换了上游驱动的：一次读出状态和全部触摸点，支持 10 点（上游最多 5 点），
  并丢掉 ID 无效、ID 重复或坐标超出范围的数据。
- 启动时会读取 GT911 里配置的分辨率并打印到日志。如果配置的方向和屏幕相反（比如 800 x 1280 的屏报 1280 x 800），
  组件会自动换算成屏幕的原始方向。
