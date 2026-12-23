# p4_lvgl

[English](README.md) | 中文

把 LVGL 9 接到板子的屏幕和触摸上。调用一次 `p4_lvgl_start()`，组件就会依次完成下面这些事：

1. 7 寸板先启动 PCA9535 IO 扩展芯片，因为触摸复位接在它上面；
2. 启动屏幕（`p4_display`），再尝试启动触摸（`p4_touch`）。找不到触摸控制器时只打印警告和
   I2C 总线上的设备地址，界面照常启动；
3. 创建 LVGL 显示和触摸输入设备，在内部 RAM 里分配两块绘制缓冲；
4. 用 `esp_timer` 每 2 ms 给 LVGL 提供时基，再创建一个 `lvgl` 任务循环调用 `lv_timer_handler()`。

之后你只需要用 LVGL 自己的 API 创建控件、写回调。

## 依赖

`p4_display`、`p4_touch`（7 寸还需要 `p4_io_expander_070`）、共用的 I2C 总线、PSRAM（帧缓冲在 PSRAM 里）。

5 寸和 10.1 寸的屏幕本身是竖屏，界面要横过来显示，所以 LVGL 按横屏渲染，再由 PPA（P4 的 2D 加速器）
把每块刷新区域旋转后直接写进屏幕的帧缓冲。7 寸屏本来就是横屏，默认不需要旋转。

### EPC-ESP32P4-050（5 寸）

| 项目 | 值 |
| --- | --- |
| 屏幕原始方向 | 720 x 1280 竖屏 |
| 界面尺寸 | 1280 x 720 |
| `P4_LVGL_DEFAULT_ROTATION` | `LV_DISPLAY_ROTATION_90`，倒过来是 270 |

### EPC-ESP32P4-070（7 寸）

| 项目 | 值 |
| --- | --- |
| 屏幕原始方向 | 1024 x 600 横屏 |
| 界面尺寸 | 1024 x 600 |
| `P4_LVGL_DEFAULT_ROTATION` | `LV_DISPLAY_ROTATION_0`，倒过来是 180 |

### AIO-ESP32P4-101（10.1 寸）

| 项目 | 值 |
| --- | --- |
| 屏幕原始方向 | 800 x 1280 竖屏 |
| 界面尺寸 | 1280 x 800 |
| `P4_LVGL_DEFAULT_ROTATION` | `LV_DISPLAY_ROTATION_270`，倒过来是 90 |

## API

| 函数 | 作用 |
| --- | --- |
| `p4_lvgl_start(bus, &gui)` | 按板子的默认方向启动；启动后一直运行，没有停止函数 |
| `p4_lvgl_start_with_config(bus, &config, &gui)` | 用 `config.rotation` 指定启动方向，例如设备是倒着装的 |
| `p4_lvgl_lock(gui, timeout_ms)` / `p4_lvgl_unlock(gui)` | 在 `lvgl` 任务以外调用 LVGL 时必须先拿锁 |
| `p4_lvgl_set_backlight(gui, percent)` | 背光亮度 0-100 % |
| `p4_lvgl_set_rotation(gui, rotation)` | 运行时把界面倒过来，或者转回来 |
| `p4_lvgl_has_touch(gui)` | 启动时有没有找到触摸控制器 |
| `p4_lvgl_get_touch_points(gui, pts, &n, max)` | 读取所有触摸点（多点触摸），已经换算成界面坐标 |
| `p4_lvgl_direct_begin/draw/end(gui, ...)` | 暂停 LVGL，把应用自己的 RGB565 图像直接拷到屏幕上（视频、摄像头） |
| `p4_lvgl_restart_display(gui)` | 浅睡眠后重建 DSI 链路，在直接绘制模式下调用 |

## 示例

`CMakeLists.txt`：`REQUIRES p4_lvgl`。`sdkconfig.defaults`：`CONFIG_SPIRAM=y`、
`CONFIG_LV_USE_CLIB_MALLOC=y`（LVGL 的对象从系统堆分配，不受 LVGL 默认 64 KB 内存池的限制）。

```c
#include "driver/i2c_master.h"
#include "p4_lvgl.h"

// 按钮回调在 lvgl 任务里执行，这时已经持有锁，可以直接改控件。
static void clicked_cb(lv_event_t *e)
{
    lv_label_set_text(lv_event_get_user_data(e), "Clicked!");
}

void app_main(void)
{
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

    p4_lvgl_handle_t gui;
    ESP_ERROR_CHECK(p4_lvgl_start(bus, &gui));

    // app_main 不是 lvgl 任务，创建控件前要拿锁。
    p4_lvgl_lock(gui, UINT32_MAX);
    lv_obj_t *button = lv_button_create(lv_screen_active());
    lv_obj_center(button);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, "Press me");
    lv_obj_add_event_cb(button, clicked_cb, LV_EVENT_CLICKED, label);
    p4_lvgl_unlock(gui);

    // 屏幕启动时背光是关的，画面准备好之后再打开，避免看到花屏。
    p4_lvgl_set_backlight(gui, 80);
}
```

### 运行时把界面倒过来

```c
lv_display_rotation_t r = p4_lvgl_get_rotation(gui);
p4_lvgl_set_rotation(gui, r == P4_LVGL_DEFAULT_ROTATION ? P4_LVGL_FLIPPED_ROTATION
                                                        : P4_LVGL_DEFAULT_ROTATION);
```

只能转 180°。这样界面的宽高不变，已经建好的屏幕和控件都不用重建，触摸坐标也会自动跟着转。
如果要在横屏和竖屏之间切换，宽高会变，函数返回 `ESP_ERR_INVALID_ARG`。

## 注意

- **锁。** 锁是递归锁，`lvgl` 任务每次调用 `lv_timer_handler()` 时都会持有它。所以在 LVGL 回调里
  可以直接调用 LVGL，也可以再调用 `p4_lvgl_set_rotation()` 这类会加锁的函数；在其他任务里，
  每次调用 LVGL 前后都要 `p4_lvgl_lock()` / `p4_lvgl_unlock()`，而且不要拿着锁做耗时的事，
  否则界面会卡住。
- **触摸。** LVGL 的输入设备只用第一个触摸点（单指操作控件）。要做多点触摸，用
  `p4_lvgl_get_touch_points()` 读全部的点，这些点已经按当前方向换算成界面坐标。
  没有触摸屏时，`p4_lvgl_get_touch_points()` 一直返回 0 个点。
- **刷新。** 两块绘制缓冲各是 32 行、整屏宽，在内部 RAM 里，LVGL 按局部刷新模式工作。
  需要旋转时，组件会把每块刷新区域扩大到 64 x 32 的整数倍，再交给 PPA，这样 PPA 处理起来最可靠。
  如果某次 PPA 旋转 200 ms 内没有完成，组件会打印错误，这次开机剩下的时间改用 CPU 旋转。
- **直接绘制。** `p4_lvgl_direct_begin()` 会先把 LVGL 还没画完的内容画完，然后暂停 LVGL，把屏幕清成黑色。
  之后每调用一次 `p4_lvgl_direct_draw()`，PPA 就把一张图按界面方向拷到屏幕上，拷完才返回。
  坐标用界面坐标；源缓冲区必须支持 DMA；位置和尺寸按 64 x 32 对齐时最快，不对齐的边缘由 CPU 补。
  这期间触摸点照样能读，但不会传给被隐藏的控件。`p4_lvgl_direct_end()` 恢复 LVGL 并重画当前屏幕。
  完整示例见 `p4_camera`。
- **栈大小。** `p4_lvgl_direct_begin()` 会在调用它的任务里渲染 LVGL 剩下的内容，所以这个任务的栈
  要和 `lvgl` 任务一样，至少 8 KB。
- **Flash 加密。** 开启 Flash 加密后，PPA 不能处理 PSRAM 里的缓冲区，这时只能用方向 0（不旋转）。
