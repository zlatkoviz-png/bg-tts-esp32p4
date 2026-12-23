# p4_display

English | [中文](README_CN.md)

The MIPI-DSI LCD with its backlight. Gives you an `esp_lcd` panel handle to
draw into. For a UI use `p4_lvgl`, which builds on this component and also
rotates the picture.

## Hardware

All boards: MIPI-DSI 2 lanes, RGB565 frame buffer in PSRAM, backlight PWM on
GPIO26 (20 kHz). The panel is chosen by the board selected in menuconfig.

### EPC-ESP32P4-050 (5")

| Item | Value | Macro |
| --- | --- | --- |
| Panel controller | ST7703 | `P4_DISPLAY_PANEL_NAME` |
| Native resolution | 720 x 1280 (portrait) | `P4_DISPLAY_NATIVE_H_RES`, `_V_RES` |
| LCD reset | none (RC reset) | |

### EPC-ESP32P4-070 (7")

| Item | Value | Macro |
| --- | --- | --- |
| Panel controller | EK79007 or JD9165 (menuconfig: Chipsee ESP32-P4 board → EPC-ESP32P4-070 panel) | `P4_DISPLAY_PANEL_NAME` |
| Native resolution | 1024 x 600 (landscape) | `P4_DISPLAY_NATIVE_H_RES`, `_V_RES` |
| LCD reset | none (RC reset) | |

Call `p4_io_expander_init()` before `p4_display_new()`.

### AIO-ESP32P4-101 (10.1")

| Item | Value | Macro |
| --- | --- | --- |
| Panel controller | JD9365 | `P4_DISPLAY_PANEL_NAME` |
| Native resolution | 800 x 1280 (portrait) | `P4_DISPLAY_NATIVE_H_RES`, `_V_RES` |
| LCD reset | GPIO27 | `P4_BOARD_LCD_RESET_GPIO` |

## API

| Function | Purpose |
| --- | --- |
| `p4_display_new(&display)` | Start the panel, backlight off |
| `p4_display_get_panel(display)` | `esp_lcd_panel_handle_t` to draw with |
| `p4_display_set_backlight(display, percent)` | Backlight 0-100 % |
| `p4_display_get_backlight(display)` | Last brightness set |
| `p4_display_restart(display)` | Restart the DSI link, e.g. after light sleep |
| `p4_display_del(display)` | Release everything |

## Example

`CMakeLists.txt`: `REQUIRES p4_display`

```c
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "p4_display.h"

p4_display_handle_t display;
ESP_ERROR_CHECK(p4_display_new(&display));
esp_lcd_panel_handle_t panel = p4_display_get_panel(display);

// Fill the screen blue, 40 rows at a time.
const int w = P4_DISPLAY_NATIVE_H_RES, rows = 40;
uint16_t *buf = heap_caps_malloc(w * rows * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA);
for (int i = 0; i < w * rows; i++) {
    buf[i] = 0x001F;  // RGB565 blue
}
for (int y = 0; y < P4_DISPLAY_NATIVE_V_RES; y += rows) {
    esp_lcd_panel_draw_bitmap(panel, 0, y, w, y + rows, buf);
}

ESP_ERROR_CHECK(p4_display_set_backlight(display, 80));  // on once there is a picture
```

## Notes

- Needs PSRAM (`CONFIG_SPIRAM=y`): the frame buffer is 1.2-2 MB.
- The backlight is off after `p4_display_new()` and the panel may still show
  noise: draw a frame first, then call `p4_display_set_backlight()` (LEDC,
  20 kHz; 0 switches it off).
- Coordinates are in the native orientation; the 5" and 10.1" panels are
  portrait. `p4_lvgl` rotates the UI to landscape with the PPA; the panel
  timing never changes.
- Light sleep stops the DSI clocks in the middle of a frame; afterwards the
  picture is shifted or black. Call `p4_display_restart()` (it allocates the
  frame buffer again: fetch it and register callbacks again).
- `CONFIG_P4_DISPLAY_DIAGNOSTICS` (menuconfig: Chipsee ESP32-P4 board) logs
  the DSI settings and start-up steps and shows the DSI host's colour bars
  for 3 s: if they appear, link and panel work.
