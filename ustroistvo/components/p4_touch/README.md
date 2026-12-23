# p4_touch

English | [中文](README_CN.md)

The capacitive touch controller (Goodix GT911) on the shared I2C bus. The
component resets the chip, finds its I2C address and gives you an
`esp_lcd_touch` handle; points are in the panel's native frame, the same as
`p4_display`. For a UI you normally do not use it directly: `p4_lvgl`
creates the touch input and converts the points to the UI orientation.

## Hardware

All boards: I2C0 (SDA GPIO7, SCL GPIO8).

The GT911 takes its I2C address from the INT level at the moment RESET
rises: the component holds INT low there, which selects 0x5D, then probes
0x5D and 0x14 and uses the one that answers, so touch works even if INT is
not connected. The controller is polled. After the reset INT is handed back
to the GT911, which drives it low while the panel is touched; it can wake
the P4 from light sleep.

### EPC-ESP32P4-050 (5")

| Signal | Pin | Macro |
| --- | --- | --- |
| Reset (low = reset) | GPIO23 | `P4_BOARD_TOUCH_RESET_GPIO` |
| INT | GPIO33 | `P4_BOARD_TOUCH_INT_GPIO` |
| Native frame | 720 x 1280 | |
| Contacts | 5 | `P4_TOUCH_MAX_POINTS` |

### EPC-ESP32P4-070 (7")

| Signal | Pin | Macro |
| --- | --- | --- |
| Reset (low = reset) | PCA9535 I/O expander, P11 | `P4_EXIO_TP_RST` |
| INT | GPIO33 | `P4_BOARD_TOUCH_INT_GPIO` |
| Native frame | 1024 x 600 | |
| Contacts | 5 | `P4_TOUCH_MAX_POINTS` |

Call `p4_io_expander_init()` before `p4_touch_new()`.

### AIO-ESP32P4-101 (10.1")

| Signal | Pin | Macro |
| --- | --- | --- |
| Reset (low = reset) | GPIO23 | `P4_BOARD_TOUCH_RESET_GPIO` |
| INT | GPIO33 | `P4_BOARD_TOUCH_INT_GPIO` |
| Native frame | 800 x 1280 | |
| Contacts | 10 | `P4_TOUCH_MAX_POINTS` |

## API

| Function | Purpose |
| --- | --- |
| `p4_touch_new(bus, &touch)` | Reset the GT911, find its address, start it; `ESP_ERR_NOT_FOUND` without an answer |
| `p4_touch_get_handle(touch)` | `esp_lcd_touch_handle_t`, for the `esp_lcd_touch_*` functions |
| `p4_touch_get_address(touch)` | I2C address in use (0x5D or 0x14) |
| `p4_touch_del(touch)` | Release the controller |

## Example

`CMakeLists.txt`: `REQUIRES p4_touch`

```c
#include "driver/i2c_master.h"
#include "p4_touch.h"

// Create the I2C bus once in your application and pass it to every component.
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

// Every 20 ms: read from the chip, then take the points.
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

## Notes

- Set `CONFIG_ESP_LCD_TOUCH_MAX_POINTS` to at least `P4_TOUCH_MAX_POINTS`
  (this project uses 10), or the extra points on the 10.1" are dropped.
- The component replaces the upstream read function: status and all points
  in one transfer, up to 10 points (upstream: 5), and reports with invalid
  or duplicate IDs or out-of-range coordinates are dropped.
- At start it reads and logs the resolution configured in the GT911. A
  configuration in the other orientation (e.g. 1280 x 800 on the 800 x 1280
  panel) is converted to the native frame.
