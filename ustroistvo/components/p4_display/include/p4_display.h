#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "esp_lcd_panel_ops.h"
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The panel's native scan size. The EPC-ESP32P4-050 (720 x 1280) and AIO-ESP32P4-101 (800 x 1280)
 * panels scan in portrait; p4_lvgl rotates the UI to landscape with the PPA.
 * The EPC-ESP32P4-070 panel is natively landscape (1024 x 600).
 */
#if CONFIG_P4_BOARD_050
#define P4_DISPLAY_NATIVE_H_RES 720
#define P4_DISPLAY_NATIVE_V_RES 1280
#elif CONFIG_P4_BOARD_070
#define P4_DISPLAY_NATIVE_H_RES 1024
#define P4_DISPLAY_NATIVE_V_RES 600
#else
#define P4_DISPLAY_NATIVE_H_RES 800
#define P4_DISPLAY_NATIVE_V_RES 1280
#endif
#if CONFIG_P4_BOARD_050
#define P4_DISPLAY_PANEL_NAME "ST7703"
#elif CONFIG_P4_BOARD_070 && CONFIG_P4_070_PANEL_JD9165
#define P4_DISPLAY_PANEL_NAME "JD9165"
#elif CONFIG_P4_BOARD_070
#define P4_DISPLAY_PANEL_NAME "EK79007"
#else
#define P4_DISPLAY_PANEL_NAME "JD9365"
#endif
#define P4_DISPLAY_H_RES P4_DISPLAY_NATIVE_H_RES
#define P4_DISPLAY_V_RES P4_DISPLAY_NATIVE_V_RES

typedef struct p4_display *p4_display_handle_t;

/**
 * @brief Initialize the board display with the backlight off.
 */
esp_err_t p4_display_new(p4_display_handle_t *ret_display);

/**
 * @brief Return the ESP LCD panel handle for pattern generation or LVGL.
 */
esp_lcd_panel_handle_t p4_display_get_panel(p4_display_handle_t display);

/**
 * @brief Set backlight brightness from 0 to 100 percent.
 */
esp_err_t p4_display_set_backlight(p4_display_handle_t display, uint8_t percent);

/**
 * @brief Return the brightness last set with p4_display_set_backlight().
 */
uint8_t p4_display_get_backlight(p4_display_handle_t display);

/**
 * @brief Rebuild the DSI bus and the panel, and restart the video stream.
 *
 * Light sleep stops the clocks of the DSI link in the middle of a frame;
 * afterwards the stream no longer starts at the top of the panel (the picture
 * is shifted) or the panel stays dark. This repeats the power-up sequence.
 * The backlight is not touched. The frame buffer is allocated again: fetch it
 * and register the panel callbacks again. Nothing may draw meanwhile.
 */
esp_err_t p4_display_restart(p4_display_handle_t display);

/**
 * @brief Release all resources owned by the display component.
 */
esp_err_t p4_display_del(p4_display_handle_t display);

#ifdef __cplusplus
}
#endif
