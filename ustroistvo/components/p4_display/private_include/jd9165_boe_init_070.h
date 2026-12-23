#pragma once

#include "esp_err.h"
#include "esp_lcd_panel_io.h"

/*
 * Configure the JD9165 panel over the DSI command channel: vendor registers,
 * sleep out, RGB888, display on. Call before the video stream starts.
 */
esp_err_t jd9165_boe_init_070(esp_lcd_panel_io_handle_t io);
