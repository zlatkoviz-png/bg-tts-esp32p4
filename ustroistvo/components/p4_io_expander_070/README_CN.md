# p4_io_expander_070

[English](README.md) | 中文

EPC-ESP32P4-070（7 寸）上的 PCA9535 16 位 IO 扩展芯片。这块板把触摸复位、蜂鸣器、状态灯、喇叭使能、
隔离 IO 都接在了它上面，所以 7 寸板上要先调用一次 `p4_io_expander_init()`，其他组件才能工作
（`p4_lvgl_start()` 会自己调用）。整个程序共用一个实例，组件之间不用传句柄。

## 硬件

| 项目 | 值 | 宏 |
| --- | --- | --- |
| 芯片 | NXP PCA9535 | |
| I2C 总线 | I2C0，SDA GPIO7，SCL GPIO8 | |
| I2C 地址 | 0x21（初始化时在 0x20-0x27 里搜索） | |
| /INT（输入变化） | GPIO20 | `P4_EXIO_INT_GPIO` |

| 引脚 | 网络名 | 宏 | 用途 |
| --- | --- | --- | --- |
| P00-P03 | GP0-GP3 | `P4_EXIO_GP0`-`P4_EXIO_GP3` | 隔离输入（`p4_isolated_io_070`） |
| P04-P07 | GP4-GP7 | `P4_EXIO_GP4`-`P4_EXIO_GP7` | 隔离输出（`p4_isolated_io_070`） |
| P10 | LCD_RST | `P4_EXIO_LCD_RST` | LCD 复位，装了 R134 时才连接（`p4_display`） |
| P11 | TP_RST | `P4_EXIO_TP_RST` | 触摸复位（`p4_touch`） |
| P12 | SPK_EN | `P4_EXIO_SPK_EN` | 喇叭功放（`p4_audio`） |
| P13 | USB_HUB_RST | `P4_EXIO_USB_HUB_RST` | USB Hub 复位（组件没有使用） |
| P14 | GRO_INT | `P4_EXIO_GYRO_INT` | 陀螺仪中断（`p4_gyro`） |
| P15 | BUZZER | `P4_EXIO_BUZZER` | 蜂鸣器（`p4_buzzer`） |
| P16 | LED_Activity | `P4_EXIO_LED_ACTIVITY` | 状态灯（`p4_status_led`） |
| P17 | LTE_RESET | `P4_EXIO_LTE_RESET` | 4G 模块复位（组件没有使用） |

## API

| 函数 | 作用 |
| --- | --- |
| `p4_io_expander_init(bus)` | 找到芯片，设成板子的默认状态，启动 /INT 中断；重复调用直接返回 `ESP_OK` |
| `p4_io_expander_set_output(pin, level)` | 把引脚设为输出（先写电平再切方向，不会输出旧电平的毛刺） |
| `p4_io_expander_set_input(pin)` | 把引脚设回输入（高阻） |
| `p4_io_expander_get_level(pin, &level)` | 读一个引脚 |
| `p4_io_expander_get_levels(&levels)` | 一次读出 16 个引脚（bit n = 引脚 n） |
| `p4_io_expander_add_input_callback(cb, arg)` | 输入变化时调用 `cb`，最多 4 个回调 |
| `p4_io_expander_get_interrupt_count()` | /INT 中断次数，用来检查 INT 线是否正常 |

## 示例

`CMakeLists.txt`：`REQUIRES p4_io_expander_070`

```c
#include "driver/i2c_master.h"
#include "p4_io_expander_070.h"

// 在扩展芯片自己的任务里运行，要尽量短。
static void inputs_cb(uint16_t levels, uint16_t changed, void *arg)
{
    printf("levels 0x%04X, changed 0x%04X\n", levels, changed);
}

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

ESP_ERROR_CHECK(p4_io_expander_init(bus));
ESP_ERROR_CHECK(p4_io_expander_add_input_callback(inputs_cb, NULL));
```

## 注意

- **默认状态。** PCA9535 不会跟着 P4 一起复位，软件重启后可能还保留着上次的输出。所以初始化时会重新设定：
  除 SPK_EN 外全部设为输入（和上电状态一样），SPK_EN 输出低电平，因为它没有上下拉电阻，设成输入会让功放使能悬空。
  如果发现有引脚被之前的程序设成了输出，会在日志里提示。
- **中断。** 任何一个输入脚和上次读到的值不同时，PCA9535 就把 /INT 拉低，读一次输入后释放。组件在 GPIO20 上开了
  低电平中断，中断里唤醒 `exio_int` 任务去读输入，再调用回调。因为每次读输入都会释放 /INT，
  `p4_io_expander_get_level()` 读到的变化也会报告给回调，不会漏掉。
- **不锁存。** 输入变回原来的电平后 /INT 就自己恢复了，所以短于几毫秒的脉冲可能读不到。
- 一般不需要自己操作这些引脚，上表里的组件会去控制。输出和方向寄存器有缓存，每次修改都在互斥锁里完成，
  多个组件在不同任务里同时用也没问题。
