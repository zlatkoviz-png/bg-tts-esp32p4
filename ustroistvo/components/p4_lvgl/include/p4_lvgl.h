#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_lcd_touch.h"
#include "lvgl.h"
#include "p4_board.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct p4_lvgl *p4_lvgl_handle_t;

#define P4_LVGL_MAX_TOUCH_POINTS P4_BOARD_TOUCH_MAX_POINTS

typedef struct {
    lv_display_rotation_t rotation;
} p4_lvgl_config_t;

/*
 * Default orientation, relative to the panel's native scan direction. The
 * EPC-ESP32P4-050 and AIO-ESP32P4-101 panels are portrait and are turned to landscape (which
 * of the two landscape rotations is upright depends on how the panel is
 * mounted); the EPC-ESP32P4-070 panel is natively landscape.
 *
 *   EPC-ESP32P4-050: LV_DISPLAY_ROTATION_90   1280 x 720
 *   EPC-ESP32P4-070: LV_DISPLAY_ROTATION_0    1024 x 600
 *   AIO-ESP32P4-101: LV_DISPLAY_ROTATION_270  1280 x 800
 *
 * The opposite rotation (+180 degrees) turns the UI upside down at runtime,
 * see p4_lvgl_set_rotation().
 */
#if CONFIG_P4_BOARD_050
#define P4_LVGL_DEFAULT_ROTATION LV_DISPLAY_ROTATION_90
#elif CONFIG_P4_BOARD_070
#define P4_LVGL_DEFAULT_ROTATION LV_DISPLAY_ROTATION_0
#else
#define P4_LVGL_DEFAULT_ROTATION LV_DISPLAY_ROTATION_270
#endif
/* The default turned by 180 degrees (upside down). */
#define P4_LVGL_FLIPPED_ROTATION \
    ((lv_display_rotation_t)((P4_LVGL_DEFAULT_ROTATION + 2) % 4))

#define P4_LVGL_CONFIG_DEFAULT()                    \
    {                                                   \
        .rotation = P4_LVGL_DEFAULT_ROTATION,       \
    }

/**
 * @brief Initialize the display, touch controller, LVGL timer, and LVGL task.
 *
 * On the EPC-ESP32P4-070 it starts the PCA9535 I/O expander first (it carries the touch
 * reset and other board lines). The I2C bus remains owned by the caller. This is a one-shot board service and
 * is intended to remain active for the application lifetime.
 */
esp_err_t p4_lvgl_start(i2c_master_bus_handle_t i2c_bus,
                             p4_lvgl_handle_t *ret_gui);

/** Initialize LVGL with an explicit logical display orientation. */
esp_err_t p4_lvgl_start_with_config(
    i2c_master_bus_handle_t i2c_bus,
    const p4_lvgl_config_t *config,
    p4_lvgl_handle_t *ret_gui);

/** @brief Lock LVGL before accessing it from a task other than its own task. */
bool p4_lvgl_lock(p4_lvgl_handle_t gui, uint32_t timeout_ms);

/** @brief Release a lock acquired with p4_lvgl_lock(). */
void p4_lvgl_unlock(p4_lvgl_handle_t gui);

/** @brief Return the board's LVGL display object. */
lv_display_t *p4_lvgl_get_display(p4_lvgl_handle_t gui);

/** @brief Return the current display rotation. */
lv_display_rotation_t p4_lvgl_get_rotation(p4_lvgl_handle_t gui);

/**
 * @brief Turn the UI upside down (or back) at runtime.
 *
 * Accepts the start rotation or the one 180 degrees from it, so the logical
 * size stays the same and existing screens remain valid; touch input
 * follows automatically. Safe to call from LVGL callbacks (the lock is
 * recursive).
 *
 * @return ESP_OK; ESP_ERR_INVALID_ARG for a rotation that would change the
 *         logical size (portrait vs landscape).
 */
esp_err_t p4_lvgl_set_rotation(p4_lvgl_handle_t gui,
                               lv_display_rotation_t rotation);

/**
 * @brief Whether a touch controller was found at start.
 *
 * The touch panel is optional: without it p4_lvgl_start() still succeeds,
 * and p4_lvgl_get_touch_points() always reports no points.
 */
bool p4_lvgl_has_touch(p4_lvgl_handle_t gui);

/** Copy the latest touch points in the current LVGL logical coordinates. */
esp_err_t p4_lvgl_get_touch_points(
    p4_lvgl_handle_t gui,
    esp_lcd_touch_point_data_t *points,
    uint8_t *point_count,
    uint8_t max_point_count);

/** @brief Set panel backlight brightness from 0 to 100 percent. */
esp_err_t p4_lvgl_set_backlight(p4_lvgl_handle_t gui, uint8_t percent);

/** @brief Brightness last set with p4_lvgl_set_backlight(), 0 to 100. */
uint8_t p4_lvgl_get_backlight(p4_lvgl_handle_t gui);

/*
 * Direct drawing, for video or a camera preview: LVGL stops drawing and the
 * application writes RGB565 pixels straight to the screen.
 *
 *   p4_lvgl_direct_begin()  finish LVGL's current frame, pause it, clear
 *                               the screen to black
 *   p4_lvgl_direct_draw()   copy one picture to the panel with the PPA,
 *                               rotated as the UI is; returns when done
 *   p4_lvgl_direct_end()    resume LVGL and redraw the active screen
 *
 * p4_lvgl_direct_begin() renders LVGL's pending frame in the calling task, so
 * that task needs a stack like the LVGL task's (8 KB).
 *
 * Coordinates are UI coordinates (the current rotation applies). Touch keeps
 * working through p4_lvgl_get_touch_points(), but does not reach the hidden
 * widgets. The PPA copies whole 64 x 32 blocks; for other positions and
 * sizes the CPU copies the thin edges around the aligned core (a full
 * 1280 x 720 or 1024 x 600 screen has a short bottom edge, since 720 and 600
 * are not multiples of 32).
 */
esp_err_t p4_lvgl_direct_begin(p4_lvgl_handle_t gui);
esp_err_t p4_lvgl_direct_draw(p4_lvgl_handle_t gui, int32_t x, int32_t y, int32_t width,
                              int32_t height, const uint16_t *pixels);
esp_err_t p4_lvgl_direct_end(p4_lvgl_handle_t gui);
bool p4_lvgl_is_direct(p4_lvgl_handle_t gui);

/**
 * @brief Rebuild the display link and restart the panel (p4_display_restart()).
 *
 * After light sleep the MIPI DSI stream is out of step with the panel. Call
 * this in direct mode, before p4_lvgl_direct_end() redraws the UI. Takes a few
 * hundred milliseconds (the panel's init sequence); the backlight is not
 * touched, so switch it off first.
 */
esp_err_t p4_lvgl_restart_display(p4_lvgl_handle_t gui);

#ifdef __cplusplus
}
#endif
