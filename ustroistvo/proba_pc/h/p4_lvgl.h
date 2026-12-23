#pragma once
#include "rtos.h"
#ifdef S_EKRAN
#include "lvgl.h"
typedef void *p4_lvgl_handle_t; int p4_lvgl_start(i2c_master_bus_handle_t, p4_lvgl_handle_t *); bool p4_lvgl_lock(p4_lvgl_handle_t, uint32_t); void p4_lvgl_unlock(p4_lvgl_handle_t); int p4_lvgl_set_backlight(p4_lvgl_handle_t, int);
#endif
#define P4_LVGL_DEFAULT_ROTATION LV_DISPLAY_ROTATION_270
#define P4_LVGL_FLIPPED_ROTATION LV_DISPLAY_ROTATION_90
