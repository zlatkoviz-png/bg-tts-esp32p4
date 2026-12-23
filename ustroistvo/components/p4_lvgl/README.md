# p4_lvgl

English | [中文](README_CN.md)

LVGL 9 on the board's display and touch panel. One call to
`p4_lvgl_start()` does the following, in this order:

1. On the 7", it starts the PCA9535 I/O expander, which carries the touch
   reset;
2. starts the display (`p4_display`), then tries the touch controller
   (`p4_touch`). Without one it logs a warning and the addresses found on
   the I2C bus, and the UI starts anyway;
3. creates the LVGL display and touch input device, and allocates two draw
   buffers in internal RAM;
4. feeds the LVGL tick from an `esp_timer` every 2 ms and creates the `lvgl`
   task, which calls `lv_timer_handler()` in a loop.

After that you build screens and callbacks with the normal LVGL API.

## Depends on

`p4_display`, `p4_touch` (and `p4_io_expander_070` on the 7"), the shared I2C
bus, PSRAM (the frame buffer is in PSRAM).

The 5" and 10.1" panels are portrait. LVGL renders the UI in landscape, and
the PPA (the P4's 2D accelerator) rotates each refreshed area and writes it
straight into the panel's frame buffer. The 7" panel is landscape already
and needs no rotation by default.

### EPC-ESP32P4-050 (5")

| Item | Value |
| --- | --- |
| Native panel | 720 x 1280 portrait |
| UI size | 1280 x 720 |
| `P4_LVGL_DEFAULT_ROTATION` | `LV_DISPLAY_ROTATION_90`, upside down: 270 |

### EPC-ESP32P4-070 (7")

| Item | Value |
| --- | --- |
| Native panel | 1024 x 600 landscape |
| UI size | 1024 x 600 |
| `P4_LVGL_DEFAULT_ROTATION` | `LV_DISPLAY_ROTATION_0`, upside down: 180 |

### AIO-ESP32P4-101 (10.1")

| Item | Value |
| --- | --- |
| Native panel | 800 x 1280 portrait |
| UI size | 1280 x 800 |
| `P4_LVGL_DEFAULT_ROTATION` | `LV_DISPLAY_ROTATION_270`, upside down: 90 |

## API

| Function | Purpose |
| --- | --- |
| `p4_lvgl_start(bus, &gui)` | Start with the board's default rotation; runs for the application lifetime, there is no stop |
| `p4_lvgl_start_with_config(bus, &config, &gui)` | Start with `config.rotation`, e.g. for a device mounted upside down |
| `p4_lvgl_lock(gui, timeout_ms)` / `p4_lvgl_unlock(gui)` | Required around LVGL calls from any task other than `lvgl` |
| `p4_lvgl_set_backlight(gui, percent)` | Backlight 0-100 % |
| `p4_lvgl_set_rotation(gui, rotation)` | Turn the UI upside down at run time, or back |
| `p4_lvgl_has_touch(gui)` | Whether a touch controller was found at start |
| `p4_lvgl_get_touch_points(gui, pts, &n, max)` | All touch points (multi-touch), in UI coordinates |
| `p4_lvgl_direct_begin/draw/end(gui, ...)` | Pause LVGL and copy your own RGB565 pictures to the screen (video, camera) |
| `p4_lvgl_restart_display(gui)` | Rebuild the DSI link after light sleep; call it in direct mode |

## Example

`CMakeLists.txt`: `REQUIRES p4_lvgl`. `sdkconfig.defaults`: `CONFIG_SPIRAM=y`,
`CONFIG_LV_USE_CLIB_MALLOC=y` (LVGL objects come from the system heap, not
from LVGL's default 64 KB pool).

```c
#include "driver/i2c_master.h"
#include "p4_lvgl.h"

// Runs in the lvgl task, which holds the lock: widgets can be changed directly.
static void clicked_cb(lv_event_t *e)
{
    lv_label_set_text(lv_event_get_user_data(e), "Clicked!");
}

void app_main(void)
{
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

    p4_lvgl_handle_t gui;
    ESP_ERROR_CHECK(p4_lvgl_start(bus, &gui));

    // app_main is not the lvgl task: take the lock before creating widgets.
    p4_lvgl_lock(gui, UINT32_MAX);
    lv_obj_t *button = lv_button_create(lv_screen_active());
    lv_obj_center(button);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, "Press me");
    lv_obj_add_event_cb(button, clicked_cb, LV_EVENT_CLICKED, label);
    p4_lvgl_unlock(gui);

    // The backlight is off at start: switch it on once there is a picture.
    p4_lvgl_set_backlight(gui, 80);
}
```

### Upside down at run time

```c
lv_display_rotation_t r = p4_lvgl_get_rotation(gui);
p4_lvgl_set_rotation(gui, r == P4_LVGL_DEFAULT_ROTATION ? P4_LVGL_FLIPPED_ROTATION
                                                        : P4_LVGL_DEFAULT_ROTATION);
```

Only 180° turns are supported. The UI size stays the same, so existing
screens and widgets need no rebuild, and touch follows the rotation by
itself. A switch between landscape and portrait would change the size and
returns `ESP_ERR_INVALID_ARG`.

## Notes

- **Lock.** It is a recursive lock, held by the `lvgl` task during every
  `lv_timer_handler()`. LVGL callbacks can therefore call LVGL directly, and
  also functions that lock, such as `p4_lvgl_set_rotation()`. Other tasks
  must wrap every LVGL call in `p4_lvgl_lock()` / `p4_lvgl_unlock()`, and
  must not hold the lock during slow work, or the UI stalls.
- **Touch.** The LVGL input device uses the first touch point only (one
  finger operates the widgets). For multi-touch read all points with
  `p4_lvgl_get_touch_points()`, already converted to UI coordinates for the
  current rotation. Without a touch panel it always reports 0 points.
- **Refresh.** The two draw buffers are 32 full-width rows each, in internal
  RAM; LVGL works in partial refresh mode. When rotating, every refreshed
  area is enlarged to multiples of 64 x 32 before it goes to the PPA, which
  keeps the PPA reliable. If a PPA rotation does not finish within 200 ms,
  an error is logged and the CPU rotates for the rest of that boot.
- **Direct drawing.** `p4_lvgl_direct_begin()` first finishes what LVGL has
  pending, then pauses LVGL and clears the screen to black. Each
  `p4_lvgl_direct_draw()` copies one picture to the screen with the PPA,
  rotated as the UI, and returns when done. Coordinates are UI coordinates;
  the source must be DMA-capable; positions and sizes on 64 x 32 blocks are
  fastest, the CPU fills the unaligned edges. Touch points can still be
  read, but do not reach the hidden widgets. `p4_lvgl_direct_end()` resumes
  LVGL and redraws the active screen. See `p4_camera` for a full example.
- **Stack.** `p4_lvgl_direct_begin()` renders LVGL's pending content in the
  calling task, so that task needs a stack like the `lvgl` task's, at least
  8 KB.
- **Flash encryption.** With flash encryption enabled, the PPA cannot work
  on PSRAM buffers: use rotation 0 (no rotation) there.
