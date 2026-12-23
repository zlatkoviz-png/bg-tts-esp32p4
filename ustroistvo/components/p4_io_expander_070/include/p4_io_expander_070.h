#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PCA9535 pin numbers. Port 0 (P00-P07) is 0-7, port 1 (P10-P17) is 8-15.
 * The names follow the EPC-ESP32P4-070 schematic nets.
 */
#define P4_EXIO_GP0          0  /* P00-P03: isolated digital inputs */
#define P4_EXIO_GP1          1
#define P4_EXIO_GP2          2
#define P4_EXIO_GP3          3
#define P4_EXIO_GP4          4  /* P04-P07: isolated digital outputs */
#define P4_EXIO_GP5          5
#define P4_EXIO_GP6          6
#define P4_EXIO_GP7          7
#define P4_EXIO_LCD_RST      8  /* P10, only when R134 is fitted */
#define P4_EXIO_TP_RST       9  /* P11, GT911 reset, active low */
#define P4_EXIO_SPK_EN       10 /* P12 */
#define P4_EXIO_USB_HUB_RST  11 /* P13 */
#define P4_EXIO_GYRO_INT     12 /* P14 */
#define P4_EXIO_BUZZER       13 /* P15 */
#define P4_EXIO_LED_ACTIVITY 14 /* P16 */
#define P4_EXIO_LTE_RESET    15 /* P17 */

#define P4_EXIO_PIN_COUNT    16

/* PCA9535 /INT on the ESP32-P4: open-drain, low while an input pin differs
 * from the value last read. Reading the inputs releases it. */
#define P4_EXIO_INT_GPIO     20

/**
 * @brief Called when input pins changed: bit n = pin n.
 *
 * Runs in the driver's interrupt task, after the inputs were read. Keep it
 * short; it may call the other p4_io_expander functions.
 */
typedef void (*p4_io_expander_input_cb_t)(uint16_t levels, uint16_t changed, void *arg);

/**
 * @brief Find the PCA9535 on the shared I2C bus (0x20-0x27) and attach to it.
 *
 * Applies the board defaults, also after a software reset that left the chip
 * configured: every pin an input (the power-on state) except SPK_EN, which is
 * driven low because it has no pull resistor. Pins then stay that way until a
 * component configures them.
 * Also starts the interrupt on P4_EXIO_INT_GPIO (pull-up, low level) and a
 * task that reads the inputs when it fires; if that fails, a warning is
 * logged and the pins still work, without input callbacks.
 * Calling it again after a successful start returns ESP_OK. The I2C bus
 * remains owned by the caller.
 */
esp_err_t p4_io_expander_init(i2c_master_bus_handle_t i2c_bus);

/** @brief Return the 7-bit I2C address found by init, or 0 before init. */
uint8_t p4_io_expander_get_address(void);

/** @brief Drive a pin as an output. The level is written before the direction. */
esp_err_t p4_io_expander_set_output(uint8_t pin, bool level);

/** @brief Release a pin to input (high impedance). */
esp_err_t p4_io_expander_set_input(uint8_t pin);

/** @brief Read the current level of a pin (input or output). */
esp_err_t p4_io_expander_get_level(uint8_t pin, bool *level);

/** @brief Read all 16 pin levels in one transfer: bit n = pin n. */
esp_err_t p4_io_expander_get_levels(uint16_t *levels);

/**
 * @brief Call cb whenever input pins change (up to 4 callbacks).
 *
 * Every read of the inputs releases INT, also those of the get functions
 * above, so changes they see are reported here as well.
 */
esp_err_t p4_io_expander_add_input_callback(p4_io_expander_input_cb_t cb, void *arg);

/** @brief Number of INT interrupts since init, to check the INT line. */
uint32_t p4_io_expander_get_interrupt_count(void);

#ifdef __cplusplus
}
#endif
