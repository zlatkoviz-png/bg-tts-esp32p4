#pragma once

/*
 * What differs between the Chipsee ESP32-P4 boards, selected in menuconfig
 * (Chipsee ESP32-P4 board > Board). Everything else (Wi-Fi/BLE through the
 * ESP32-C6, Ethernet, RS232, SD card, audio codec, I2C bus...) is the same on
 * all of them.
 *
 * A GPIO of -1 means the line is not on an ESP32-P4 pin: on the EPC-ESP32P4-070 these
 * lines go through the PCA9535 I/O expander (p4_io_expander_070).
 *
 * Boards, with their menuconfig option and file name suffix:
 *   EPC-ESP32P4-050  5"     CONFIG_P4_BOARD_050  _050
 *   EPC-ESP32P4-070  7"     CONFIG_P4_BOARD_070  _070
 *   AIO-ESP32P4-101  10.1"  CONFIG_P4_BOARD_101  _101
 */

#include <stddef.h>
#include <stdint.h>

#include "sdkconfig.h"

/* 1 for the selected board, 0 otherwise; usable in C expressions. */
#if CONFIG_P4_BOARD_050
#define P4_BOARD_IS_050 1
#else
#define P4_BOARD_IS_050 0
#endif
#if CONFIG_P4_BOARD_070
#define P4_BOARD_IS_070 1
#else
#define P4_BOARD_IS_070 0
#endif
#if CONFIG_P4_BOARD_101
#define P4_BOARD_IS_101 1
#else
#define P4_BOARD_IS_101 0
#endif

#if CONFIG_P4_BOARD_050

#define P4_BOARD_MODEL            "EPC-ESP32P4-050"
#define P4_BOARD_BLE_NAME         "CHIPSEE-ESP32P4-050"
#define P4_BOARD_BLE_SHORT_NAME   "CHIPSEE-050"
#define P4_BOARD_ID               50         /* Modbus / RS485 board id */
#define P4_BOARD_TITLE            "Chipsee " P4_BOARD_MODEL
#define P4_BOARD_SIZE_INCH        "5\""
#define P4_BOARD_HAS_IO_EXPANDER  0
#define P4_BOARD_LCD_RESET_GPIO   (-1)  /* RC reset only */
#define P4_BOARD_TOUCH_RESET_GPIO 23
#define P4_BOARD_TOUCH_INT_GPIO   33
#define P4_BOARD_TOUCH_MAX_POINTS 5
#define P4_BOARD_BUZZER_GPIO      46
#define P4_BOARD_SPEAKER_GPIO     53
#define P4_BOARD_SPEAKERS         1     /* one amplifier, left channel */
#define P4_BOARD_HAS_MIC1         0     /* no onboard microphone */
#define P4_BOARD_GYRO_INT_GPIO    20
#define P4_BOARD_RTC_INT_GPIO     0
#define P4_BOARD_RS485_CHANNELS   2
#define P4_BOARD_HAS_CAN          1
#define P4_BOARD_HAS_DIO          0
#define P4_BOARD_EXT_GPIO_COUNT   0
#define P4_BOARD_HAS_ISOLATED_IO  0
#define P4_BOARD_HAS_I2C_HEADER   1     /* 4-pin header on the shared I2C bus */
#define P4_BOARD_HAS_CAMERA       1     /* MIPI-CSI 2-lane, 15-pin connector */
#define P4_BOARD_HAS_RELAY        0
#define P4_BOARD_STATUS_LED_GPIO  32    /* second colour of the status LED, low = on */
#define P4_BOARD_KEY_GPIO         (-1)

#elif CONFIG_P4_BOARD_070

#define P4_BOARD_MODEL            "EPC-ESP32P4-070"
#define P4_BOARD_BLE_NAME         "CHIPSEE-ESP32P4-070"
#define P4_BOARD_BLE_SHORT_NAME   "CHIPSEE-070"
#define P4_BOARD_ID               70
#define P4_BOARD_TITLE            "Chipsee " P4_BOARD_MODEL
#define P4_BOARD_SIZE_INCH        "7\""
#define P4_BOARD_HAS_IO_EXPANDER  1
#define P4_BOARD_LCD_RESET_GPIO   (-1)  /* RC reset; optional expander line */
#define P4_BOARD_TOUCH_RESET_GPIO (-1)  /* expander */
#define P4_BOARD_TOUCH_INT_GPIO   33
#define P4_BOARD_TOUCH_MAX_POINTS 5
#define P4_BOARD_BUZZER_GPIO      (-1)  /* expander */
#define P4_BOARD_SPEAKER_GPIO     (-1)  /* expander */
#define P4_BOARD_SPEAKERS         1
#define P4_BOARD_HAS_MIC1         0
#define P4_BOARD_GYRO_INT_GPIO    (-1)  /* expander */
#define P4_BOARD_RTC_INT_GPIO     0
#define P4_BOARD_RS485_CHANNELS   2
#define P4_BOARD_HAS_CAN          1
#define P4_BOARD_HAS_DIO          1     /* isolated I/O and direct GPIO */
#define P4_BOARD_EXT_GPIO_COUNT   4     /* GPIO23, 27, 32, 1 on the main connector */
#define P4_BOARD_HAS_ISOLATED_IO  1
#define P4_BOARD_HAS_I2C_HEADER   0
#define P4_BOARD_HAS_CAMERA       1     /* MIPI-CSI 2-lane, 15-pin connector */
#define P4_BOARD_HAS_RELAY        0
#define P4_BOARD_STATUS_LED_GPIO  (-1)  /* expander P16, low = on */
#define P4_BOARD_KEY_GPIO         (-1)

#elif CONFIG_P4_BOARD_101

#define P4_BOARD_MODEL            "AIO-ESP32P4-101"
#define P4_BOARD_BLE_NAME         "CHIPSEE-ESP32P4-101A"
#define P4_BOARD_BLE_SHORT_NAME   "CHIPSEE-101"
#define P4_BOARD_ID               101
#define P4_BOARD_TITLE            "Chipsee " P4_BOARD_MODEL
#define P4_BOARD_SIZE_INCH        "10.1\""
#define P4_BOARD_HAS_IO_EXPANDER  0
#define P4_BOARD_LCD_RESET_GPIO   27
#define P4_BOARD_TOUCH_RESET_GPIO 23
#define P4_BOARD_TOUCH_INT_GPIO   33
#define P4_BOARD_TOUCH_MAX_POINTS 10
#define P4_BOARD_BUZZER_GPIO      46
#define P4_BOARD_SPEAKER_GPIO     53
#define P4_BOARD_SPEAKERS         2     /* two amplifiers */
#define P4_BOARD_HAS_MIC1         1     /* second microphone input */
#define P4_BOARD_GYRO_INT_GPIO    48
#define P4_BOARD_RTC_INT_GPIO     0
#define P4_BOARD_RS485_CHANNELS   1
#define P4_BOARD_HAS_CAN          1     /* GPIO22/21, as the other boards */
#define P4_BOARD_HAS_DIO          0
#define P4_BOARD_EXT_GPIO_COUNT   0
#define P4_BOARD_HAS_ISOLATED_IO  0
#define P4_BOARD_HAS_I2C_HEADER   0
#define P4_BOARD_HAS_CAMERA       1     /* MIPI-CSI 2-lane, 15-pin connector */
#define P4_BOARD_HAS_RELAY        1
#define P4_BOARD_STATUS_LED_GPIO  32
#define P4_BOARD_KEY_GPIO         1     /* Button_GPIO1, KEY BOARD P16 pin 4: R6 10K pull-up, low = pressed */

#else
#error "Select the board in menuconfig: Chipsee ESP32-P4 board > Board"
#endif

/*
 * Model of a board from its id (P4_BOARD_ID: 50, 70, 101), e.g. for a peer
 * that reports its id over RS485 or Modbus; NULL for an unknown id.
 */
static inline const char *p4_board_model_from_id(uint32_t id)
{
    switch (id) {
    case 50: return "EPC-ESP32P4-050";
    case 70: return "EPC-ESP32P4-070";
    case 101: return "AIO-ESP32P4-101";
    default: return NULL;
    }
}
