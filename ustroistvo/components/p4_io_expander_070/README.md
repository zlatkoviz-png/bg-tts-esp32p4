# p4_io_expander_070

English | [中文](README_CN.md)

The PCA9535 16-bit I/O expander of the EPC-ESP32P4-070 (7") only. This
board's touch reset, buzzer, status LED, speaker enable and isolated I/O go
through it, so call `p4_io_expander_init()` once before those components
(`p4_lvgl_start()` does it itself). There is one shared instance: no handle
is passed between components.

## Hardware

| Item | Value | Macro |
| --- | --- | --- |
| Chip | NXP PCA9535 | |
| I2C bus | I2C0, SDA GPIO7, SCL GPIO8 | |
| I2C address | 0x21 (init searches 0x20-0x27) | |
| /INT (input changed) | GPIO20 | `P4_EXIO_INT_GPIO` |

| Pin | Net | Macro | Used by |
| --- | --- | --- | --- |
| P00-P03 | GP0-GP3 | `P4_EXIO_GP0`-`P4_EXIO_GP3` | Isolated inputs (`p4_isolated_io_070`) |
| P04-P07 | GP4-GP7 | `P4_EXIO_GP4`-`P4_EXIO_GP7` | Isolated outputs (`p4_isolated_io_070`) |
| P10 | LCD_RST | `P4_EXIO_LCD_RST` | LCD reset, if the board has R134 fitted (`p4_display`) |
| P11 | TP_RST | `P4_EXIO_TP_RST` | Touch reset (`p4_touch`) |
| P12 | SPK_EN | `P4_EXIO_SPK_EN` | Speaker amplifier (`p4_audio`) |
| P13 | USB_HUB_RST | `P4_EXIO_USB_HUB_RST` | USB hub reset (not used by the components) |
| P14 | GRO_INT | `P4_EXIO_GYRO_INT` | Gyroscope interrupt (`p4_gyro`) |
| P15 | BUZZER | `P4_EXIO_BUZZER` | Buzzer (`p4_buzzer`) |
| P16 | LED_Activity | `P4_EXIO_LED_ACTIVITY` | Status LED (`p4_status_led`) |
| P17 | LTE_RESET | `P4_EXIO_LTE_RESET` | 4G module reset (not used by the components) |

## API

| Function | Purpose |
| --- | --- |
| `p4_io_expander_init(bus)` | Find the chip, apply the board defaults, start the /INT interrupt; `ESP_OK` again on later calls |
| `p4_io_expander_set_output(pin, level)` | Drive a pin (level written before the direction: no glitch of an old level) |
| `p4_io_expander_set_input(pin)` | Release a pin to input (high impedance) |
| `p4_io_expander_get_level(pin, &level)` | Read one pin |
| `p4_io_expander_get_levels(&levels)` | Read all 16 pins (bit n = pin n) |
| `p4_io_expander_add_input_callback(cb, arg)` | Call `cb` when inputs change; up to 4 callbacks |
| `p4_io_expander_get_interrupt_count()` | /INT interrupts so far, to check the INT line |

## Example

`CMakeLists.txt`: `REQUIRES p4_io_expander_070`

```c
#include "driver/i2c_master.h"
#include "p4_io_expander_070.h"

// Runs in the expander task: keep it short.
static void inputs_cb(uint16_t levels, uint16_t changed, void *arg)
{
    printf("levels 0x%04X, changed 0x%04X\n", levels, changed);
}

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

ESP_ERROR_CHECK(p4_io_expander_init(bus));
ESP_ERROR_CHECK(p4_io_expander_add_input_callback(inputs_cb, NULL));
```

## Notes

- **Defaults.** The PCA9535 is not reset together with the P4, so after a
  software restart it may still drive old outputs. Init therefore applies
  the defaults again: every pin an input (the power-on state) except
  SPK_EN, which is driven low because it has no pull resistor and would
  leave the amplifier enable floating. Pins a previous firmware left as
  outputs are logged.
- **Interrupt.** The PCA9535 pulls /INT low while an input differs from the
  value last read; reading the inputs releases it. The component enables a
  low-level interrupt on GPIO20 that wakes the `exio_int` task, which reads
  the inputs and calls the callbacks. Since every read releases /INT,
  changes seen by `p4_io_expander_get_level()` are reported to the callbacks
  too, so none is lost.
- **No latch.** /INT goes high again when the input returns to its old
  level: a pulse shorter than a few milliseconds can be missed.
- Normally you do not drive these pins yourself: the components in the
  table do. Output and direction registers are cached and every change runs
  under a mutex, so components on different tasks can share the chip.
