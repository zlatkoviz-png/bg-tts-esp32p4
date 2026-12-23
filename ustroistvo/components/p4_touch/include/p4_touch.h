#pragma once

#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_lcd_touch.h"
#include "p4_board.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Simultaneous contacts: 5 on the EPC-ESP32P4-050 and EPC-ESP32P4-070 (GT911),
 * 10 on the AIO-ESP32P4-101.
 */
#define P4_TOUCH_MAX_POINTS P4_BOARD_TOUCH_MAX_POINTS

typedef struct p4_touch *p4_touch_handle_t;

/**
 * @brief Reset and initialize the GT9xx touch controller on an existing I2C bus.
 *
 * Reset and INT pins come from p4_board.h (on the EPC-ESP32P4-070 reset is a PCA9535
 * line: call p4_io_expander_init() first). Points are reported in the
 * panel's native frame (P4_DISPLAY_NATIVE_H_RES x P4_DISPLAY_NATIVE_V_RES).
 */
esp_err_t p4_touch_new(i2c_master_bus_handle_t i2c_bus, p4_touch_handle_t *ret_touch);

/**
 * @brief Return the ESP LCD touch handle for polling or LVGL integration.
 */
esp_lcd_touch_handle_t p4_touch_get_handle(p4_touch_handle_t touch);

/**
 * @brief Return the GT911 I2C address in use (0x5D or 0x14).
 */
uint8_t p4_touch_get_address(p4_touch_handle_t touch);

/**
 * @brief Release the GT911 and its I2C panel IO.
 *
 * The shared I2C bus remains owned by the caller.
 */
esp_err_t p4_touch_del(p4_touch_handle_t touch);

#ifdef __cplusplus
}
#endif
