#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_attr.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "p4_board.h"
#include "p4_display.h"
#include "p4_io_expander_070.h"
#if CONFIG_P4_BOARD_050
#include "esp_lcd_st7703.h"
#include "st7703_panel_init_050.h"
#elif CONFIG_P4_BOARD_070 && CONFIG_P4_070_PANEL_JD9165
#include "jd9165_boe_init_070.h"
#elif CONFIG_P4_BOARD_070
#include "esp_lcd_ek79007.h"
#else
#include "esp_lcd_jd9365.h"
#include "jd9365_boe_init_101.h"
#endif

// LCD_PWM_GPIO26 drives the CTRL (PWM dimming) input of the TPS61169 LED driver
// on every board.
#define LCD_BACKLIGHT_GPIO         GPIO_NUM_26
#define LCD_DSI_LANE_NUM           2

/*
 * Panel and timing per board (menuconfig: Chipsee ESP32-P4 board):
 *   EPC-ESP32P4-050: ST7703 720 x 1280, the panel's own init table, RGB888 on the link.
 *   EPC-ESP32P4-070: EK79007 1024 x 600, the driver's built-in init table; or
 *           JD9165 (BOE TV070WSQ-N11) 1024 x 600, the panel's own init table
 *           sent by jd9165_boe_init_070.c, RGB888 on the link.
 *   AIO-ESP32P4-101: JD9365 (BOE) 800 x 1280, the panel's own init table.
 * LCD_LINK_BPP is the pixel size on the DSI link; the framebuffer is always
 * RGB565. Sync pulse width, back porch, front porch in pixels / lines.
 */
#if CONFIG_P4_BOARD_050
#define LCD_DSI_LANE_RATE_MBPS     900
#define LCD_PIXEL_CLOCK_MHZ        58
#define LCD_LINK_BPP               24
#define LCD_H_TIMING               4, 40, 40
#define LCD_V_TIMING               4, 12, 16
#elif CONFIG_P4_BOARD_070 && CONFIG_P4_070_PANEL_JD9165
// From the panel vendor's file (51.2 MHz, 60 Hz). 51.2 MHz x 24 bit over two
// lanes needs 614 Mbps each; 750 as in Espressif's esp_lcd_jd9165.
#define LCD_DSI_LANE_RATE_MBPS     750
#define LCD_PIXEL_CLOCK_MHZ        51.2f
#define LCD_LINK_BPP               24
#define LCD_H_TIMING               24, 136, 160
#define LCD_V_TIMING               2, 21, 12
#elif CONFIG_P4_BOARD_070
#define LCD_DSI_LANE_RATE_MBPS     900
#define LCD_PIXEL_CLOCK_MHZ        52
#define LCD_LINK_BPP               16
#define LCD_H_TIMING               10, 160, 160
#define LCD_V_TIMING               1, 23, 12
#else
#define LCD_DSI_LANE_RATE_MBPS     800
#define LCD_PIXEL_CLOCK_MHZ        70.22f
#define LCD_LINK_BPP               16
#define LCD_H_TIMING               20, 20, 40
#define LCD_V_TIMING               4, 20, 20
#endif

typedef struct {
    uint16_t pulse;
    uint16_t back_porch;
    uint16_t front_porch;
} sync_timing_t;

static const sync_timing_t s_h_timing = {LCD_H_TIMING};
static const sync_timing_t s_v_timing = {LCD_V_TIMING};

#define LCD_DPHY_LDO_CHANNEL       3
#define LCD_DPHY_VOLTAGE_MV        2500

#define BACKLIGHT_LEDC_MODE        LEDC_LOW_SPEED_MODE
#define BACKLIGHT_LEDC_TIMER       LEDC_TIMER_0
#define BACKLIGHT_LEDC_CHANNEL     LEDC_CHANNEL_0
#define BACKLIGHT_LEDC_RESOLUTION  LEDC_TIMER_10_BIT
#define BACKLIGHT_LEDC_FREQUENCY   20000
#define BACKLIGHT_MAX_DUTY         ((1U << BACKLIGHT_LEDC_RESOLUTION) - 1U)

static const char *TAG = "p4_display";

struct p4_display {
    esp_ldo_channel_handle_t dphy_ldo;
    esp_lcd_dsi_bus_handle_t dsi_bus;
    esp_lcd_panel_io_handle_t dbi_io;
    esp_lcd_panel_handle_t panel;
    bool backlight_initialized;
    uint8_t backlight_percent;
    bool dma2d_enabled;
};

static esp_err_t backlight_init(p4_display_handle_t display)
{
    ledc_timer_config_t timer_config = {
        .speed_mode = BACKLIGHT_LEDC_MODE,
        .duty_resolution = BACKLIGHT_LEDC_RESOLUTION,
        .timer_num = BACKLIGHT_LEDC_TIMER,
        .freq_hz = BACKLIGHT_LEDC_FREQUENCY,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t ret = ledc_timer_config(&timer_config);
    if (ret != ESP_OK) {
        return ret;
    }

    ledc_channel_config_t channel_config = {
        .gpio_num = LCD_BACKLIGHT_GPIO,
        .speed_mode = BACKLIGHT_LEDC_MODE,
        .channel = BACKLIGHT_LEDC_CHANNEL,
        .timer_sel = BACKLIGHT_LEDC_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    ret = ledc_channel_config(&channel_config);
    if (ret == ESP_OK) {
        display->backlight_initialized = true;
    }
    return ret;
}

esp_err_t p4_display_set_backlight(p4_display_handle_t display, uint8_t percent)
{
    if (!display || !display->backlight_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (percent > 100) {
        percent = 100;
    }

    uint32_t duty = BACKLIGHT_MAX_DUTY * percent / 100;
    esp_err_t ret = ledc_set_duty(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL, duty);
    if (ret == ESP_OK) {
        ret = ledc_update_duty(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL);
    }
    if (ret == ESP_OK) {
        display->backlight_percent = percent;
    }
    return ret;
}

uint8_t p4_display_get_backlight(p4_display_handle_t display)
{
    return display ? display->backlight_percent : 0;
}

esp_lcd_panel_handle_t p4_display_get_panel(p4_display_handle_t display)
{
    return display ? display->panel : NULL;
}

/* Delete the DSI bus, the DBI command channel and the DPI panel (with its
 * frame buffer and video stream). The backlight and the PHY supply stay. */
static esp_err_t stop_pipeline(p4_display_handle_t display)
{
    esp_err_t first_error = ESP_OK;
    esp_err_t ret;

    if (display->panel && display->dma2d_enabled) {
        ret = esp_lcd_dpi_panel_disable_dma2d(display->panel);
        if (ret != ESP_OK) {
            return ret;
        }
        display->dma2d_enabled = false;
    }
    if (display->panel) {
        ret = esp_lcd_panel_del(display->panel);
        if (first_error == ESP_OK && ret != ESP_OK) {
            first_error = ret;
        }
        display->panel = NULL;
    }
    if (display->dbi_io) {
        ret = esp_lcd_panel_io_del(display->dbi_io);
        if (first_error == ESP_OK && ret != ESP_OK) {
            first_error = ret;
        }
        display->dbi_io = NULL;
    }
    if (display->dsi_bus) {
        ret = esp_lcd_del_dsi_bus(display->dsi_bus);
        if (first_error == ESP_OK && ret != ESP_OK) {
            first_error = ret;
        }
        display->dsi_bus = NULL;
    }
    return first_error;
}

esp_err_t p4_display_del(p4_display_handle_t display)
{
    if (!display) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t first_error = stop_pipeline(display);
    esp_err_t ret;

    if (display->backlight_initialized) {
        ret = p4_display_set_backlight(display, 0);
        if (first_error == ESP_OK && ret != ESP_OK) {
            first_error = ret;
        }
        ret = ledc_stop(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL, 0);
        if (first_error == ESP_OK && ret != ESP_OK) {
            first_error = ret;
        }
        ledc_channel_config_t channel_config = {
            .speed_mode = BACKLIGHT_LEDC_MODE,
            .channel = BACKLIGHT_LEDC_CHANNEL,
            .deconfigure = true,
        };
        ret = ledc_channel_config(&channel_config);
        if (first_error == ESP_OK && ret != ESP_OK) {
            first_error = ret;
        }
        ret = ledc_timer_rst(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_TIMER);
        if (first_error == ESP_OK && ret != ESP_OK) {
            first_error = ret;
        }
    }

    if (display->dphy_ldo) {
        ret = esp_ldo_release_channel(display->dphy_ldo);
        if (first_error == ESP_OK && ret != ESP_OK) {
            first_error = ret;
        }
    }

    free(display);
    return first_error;
}

/* Settle the panel rails, and pulse the optional reset line where there is one. */
static void before_init(void)
{
#if CONFIG_P4_BOARD_070
    // LCD_RST has its own pull-up and RC delay; the optional link to a PCA9535
    // line is normally not fitted, so this pulse usually does nothing.
    if (p4_io_expander_get_address() != 0) {
        p4_io_expander_set_output(P4_EXIO_LCD_RST, false);
        vTaskDelay(pdMS_TO_TICKS(10));
        p4_io_expander_set_input(P4_EXIO_LCD_RST);
    }
#endif
    // EPC-ESP32P4-050 and EPC-ESP32P4-070: RC reset only. AIO-ESP32P4-101: the
    // driver pulses LCD_RST below.
    vTaskDelay(pdMS_TO_TICKS(40));
}

static esp_err_t new_panel(p4_display_handle_t display)
{
    esp_lcd_dpi_panel_config_t dpi_config = {
        .virtual_channel = 0,
        .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz = LCD_PIXEL_CLOCK_MHZ,
        .in_color_format = LCD_COLOR_FMT_RGB565,
#if LCD_LINK_BPP == 24
        // The framebuffer stays RGB565; the DSI host sends 24-bit RGB888
        // packets (ST7703 and JD9165 panels are driven with these).
        .out_color_format = LCD_COLOR_FMT_RGB888,
#else
        .out_color_format = LCD_COLOR_FMT_RGB565,
#endif
        .num_fbs = 1,
        .video_timing = {
            .h_size = P4_DISPLAY_NATIVE_H_RES,
            .v_size = P4_DISPLAY_NATIVE_V_RES,
            .hsync_pulse_width = s_h_timing.pulse,
            .hsync_back_porch = s_h_timing.back_porch,
            .hsync_front_porch = s_h_timing.front_porch,
            .vsync_pulse_width = s_v_timing.pulse,
            .vsync_back_porch = s_v_timing.back_porch,
            .vsync_front_porch = s_v_timing.front_porch,
        },
    };

#if CONFIG_P4_BOARD_050
    st7703_vendor_config_t vendor_config = {
        // The panel's own sequence (st7703_panel_init_050.c); the driver's
        // built-in one is for a different panel and leaves stripes.
        .init_cmds = st7703_panel_init_cmds,
        .init_cmds_size = st7703_panel_init_cmds_count,
        // Send the sequence before the video stream starts: with video already
        // running the panel stays black.
        .init_in_command_mode = true,
        .mipi_config = {
            .dsi_bus = display->dsi_bus,
            .dpi_config = &dpi_config,
        },
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = -1,  // RC reset only: the driver sends SWRESET
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 24,  // COLMOD 0x77, matches the RGB888 packets
        .vendor_config = &vendor_config,
    };
    return esp_lcd_new_panel_st7703(display->dbi_io, &panel_config, &display->panel);
#elif CONFIG_P4_BOARD_070 && CONFIG_P4_070_PANEL_JD9165
    // A plain DPI panel: start_pipeline() configures the panel itself
    // (jd9165_boe_init_070.c). espressif/esp_lcd_jd9165 is not used: it sends
    // the vendor registers as DCS writes, which this panel ignores.
    return esp_lcd_new_panel_dpi(display->dsi_bus, &dpi_config, &display->panel);
#elif CONFIG_P4_BOARD_070
    ek79007_vendor_config_t vendor_config = {
        // NULL selects the driver's built-in EK79007 initialization sequence.
        .init_cmds = NULL,
        .init_cmds_size = 0,
        .mipi_config = {
            .dsi_bus = display->dsi_bus,
            .dpi_config = &dpi_config,
            .lane_num = LCD_DSI_LANE_NUM,
        },
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = -1,  // RC reset only: the driver sends SWRESET
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor_config,
    };
    return esp_lcd_new_panel_ek79007(display->dbi_io, &panel_config, &display->panel);
#else
    jd9365_vendor_config_t vendor_config = {
        .init_cmds = jd9365_boe_init_cmds,
        .init_cmds_size = jd9365_boe_init_cmds_count,
        .mipi_config = {
            .dsi_bus = display->dsi_bus,
            .dpi_config = &dpi_config,
            .lane_num = LCD_DSI_LANE_NUM,
        },
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = P4_BOARD_LCD_RESET_GPIO,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor_config,
        // The reset GPIO high turns on an NMOS that pulls the panel RESET low.
        .flags.reset_active_high = true,
    };
    return esp_lcd_new_panel_jd9365(display->dbi_io, &panel_config, &display->panel);
#endif
}

/* ------------------------------ Diagnostics ------------------------------ */

#if CONFIG_P4_DISPLAY_DIAGNOSTICS
#define DIAG_FRAME_COUNT_MS 500
#define DIAG_COLOR_BAR_MS   1500  /* each of the two patterns */

/* Settings and the bandwidth they need; integer maths, no float printf. */
static void diag_log_config(void)
{
    const uint32_t pclk_khz = (uint32_t)(LCD_PIXEL_CLOCK_MHZ * 1000);
    const uint32_t h_total = P4_DISPLAY_NATIVE_H_RES + s_h_timing.pulse + s_h_timing.back_porch +
                             s_h_timing.front_porch;
    const uint32_t v_total = P4_DISPLAY_NATIVE_V_RES + s_v_timing.pulse + s_v_timing.back_porch +
                             s_v_timing.front_porch;
    const uint32_t refresh_x10 = (uint32_t)((uint64_t)pclk_khz * 10000 / (h_total * v_total));
    const uint32_t need_mbps = pclk_khz * LCD_LINK_BPP / LCD_DSI_LANE_NUM / 1000;
    ESP_LOGI(TAG, "[diag] %s %dx%d, %d lanes x %d Mbps, pixel clock %lu.%03lu MHz, "
             "%d-bit pixels on the link",
             P4_DISPLAY_PANEL_NAME, P4_DISPLAY_NATIVE_H_RES, P4_DISPLAY_NATIVE_V_RES,
             LCD_DSI_LANE_NUM, LCD_DSI_LANE_RATE_MBPS, (unsigned long)(pclk_khz / 1000),
             (unsigned long)(pclk_khz % 1000), LCD_LINK_BPP);
    ESP_LOGI(TAG, "[diag] H sync/back/front %u/%u/%u (total %lu), V %u/%u/%u (total %lu): "
             "%lu.%lu Hz",
             s_h_timing.pulse, s_h_timing.back_porch, s_h_timing.front_porch,
             (unsigned long)h_total, s_v_timing.pulse, s_v_timing.back_porch,
             s_v_timing.front_porch, (unsigned long)v_total, (unsigned long)(refresh_x10 / 10),
             (unsigned long)(refresh_x10 % 10));
    if (need_mbps * 10 > LCD_DSI_LANE_RATE_MBPS * 9) {
        ESP_LOGW(TAG, "[diag] the video needs %lu Mbps per lane: too close to the %d set",
                 (unsigned long)need_mbps, LCD_DSI_LANE_RATE_MBPS);
    } else {
        ESP_LOGI(TAG, "[diag] the video needs %lu Mbps per lane of the %d set",
                 (unsigned long)need_mbps, LCD_DSI_LANE_RATE_MBPS);
    }
}

static IRAM_ATTR bool diag_vsync_cb(esp_lcd_panel_handle_t panel,
                                    esp_lcd_dpi_panel_event_data_t *edata, void *user_ctx)
{
    (void)panel;
    (void)edata;
    (*(volatile uint32_t *)user_ctx)++;
    return false;
}

/* Frames the DSI host sends: shows the video stream runs, not that the panel shows it. */
static void diag_frame_rate(p4_display_handle_t display)
{
    static volatile uint32_t frames;
    esp_lcd_dpi_panel_event_callbacks_t callbacks = {
        .on_vsync = diag_vsync_cb,
    };
    frames = 0;
    if (esp_lcd_dpi_panel_register_event_callbacks(display->panel, &callbacks,
                                                   (void *)&frames) != ESP_OK) {
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(DIAG_FRAME_COUNT_MS));
    const uint32_t counted = frames;
    const esp_lcd_dpi_panel_event_callbacks_t none = {0};
    esp_lcd_dpi_panel_register_event_callbacks(display->panel, &none, NULL);
    if (counted == 0) {
        ESP_LOGE(TAG, "[diag] no frame sent in %d ms: the DSI video stream does not run",
                 DIAG_FRAME_COUNT_MS);
    } else {
        ESP_LOGI(TAG, "[diag] DSI host sends %lu frames per second",
                 (unsigned long)(counted * 1000 / DIAG_FRAME_COUNT_MS));
    }
}

/* The DSI host's own test patterns, independent of the framebuffer and LVGL. */
static void diag_color_bars(p4_display_handle_t display)
{
    ESP_LOGI(TAG, "[diag] colour bars from the DSI host: vertical, then horizontal, %d ms each. "
             "Visible bars: link and panel work. Bars but no UI later: framebuffer side. "
             "Black: check the log above", DIAG_COLOR_BAR_MS);
    p4_display_set_backlight(display, 100);
    esp_lcd_dpi_panel_set_pattern(display->panel, MIPI_DSI_PATTERN_BAR_VERTICAL);
    vTaskDelay(pdMS_TO_TICKS(DIAG_COLOR_BAR_MS));
    esp_lcd_dpi_panel_set_pattern(display->panel, MIPI_DSI_PATTERN_BAR_HORIZONTAL);
    vTaskDelay(pdMS_TO_TICKS(DIAG_COLOR_BAR_MS));
    esp_lcd_dpi_panel_set_pattern(display->panel, MIPI_DSI_PATTERN_NONE);
    p4_display_set_backlight(display, 0);
}

#endif  /* CONFIG_P4_DISPLAY_DIAGNOSTICS */

/* A start-up step: failures always logged, with diagnostics also the time. */
static esp_err_t check_step(esp_err_t ret, const char *step, const char *hint, int64_t start_us)
{
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "%s failed: %s%s%s", step, esp_err_to_name(ret), hint ? ". " : "",
                 hint ? hint : "");
    } else {
#if CONFIG_P4_DISPLAY_DIAGNOSTICS
        ESP_LOGI(TAG, "[diag] %s: OK, %lld ms", step,
                 (long long)((esp_timer_get_time() - start_us) / 1000));
#else
        (void)start_us;
#endif
    }
    return ret;
}

/* Create the DSI bus and the panel, send the panel's init sequence and start
 * the video stream, as at power-up. */
static esp_err_t start_pipeline(p4_display_handle_t display, bool diagnose)
{
    (void)diagnose;
    before_init();

    esp_lcd_dsi_bus_config_t dsi_bus_config = {
        .bus_id = 0,
        .num_data_lanes = LCD_DSI_LANE_NUM,
        .lane_bit_rate_mbps = LCD_DSI_LANE_RATE_MBPS,
#if CONFIG_P4_BOARD_070 && CONFIG_P4_070_PANEL_JD9165
        // The JD9165 needs a continuous DSI clock (as on the i.MX that first
        // drove this panel).
        .flags.clock_lane_force_hs = true,
#endif
    };
    int64_t start_us = esp_timer_get_time();
    esp_err_t ret = esp_lcd_new_dsi_bus(&dsi_bus_config, &display->dsi_bus);
    if (check_step(ret, "DSI bus", NULL, start_us) != ESP_OK) {
        return ret;
    }

    esp_lcd_dbi_io_config_t dbi_config = {
        .virtual_channel = 0,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    start_us = esp_timer_get_time();
    ret = esp_lcd_new_panel_io_dbi(display->dsi_bus, &dbi_config, &display->dbi_io);
    if (check_step(ret, "DSI command channel", NULL, start_us) != ESP_OK) {
        return ret;
    }
    start_us = esp_timer_get_time();
    ret = new_panel(display);
    if (check_step(ret, "Panel driver", NULL, start_us) != ESP_OK) {
        return ret;
    }
    ret = esp_lcd_dpi_panel_enable_dma2d(display->panel);
    if (check_step(ret, "DMA2D", NULL, start_us) != ESP_OK) {
        return ret;
    }
    display->dma2d_enabled = true;

#if CONFIG_P4_BOARD_070 && CONFIG_P4_070_PANEL_JD9165
    // No software reset: the panel's sequence relies on the reset at power-up.
    start_us = esp_timer_get_time();
    ret = jd9165_boe_init_070(display->dbi_io);
    if (check_step(ret, "Panel init sequence", NULL, start_us) != ESP_OK) {
        return ret;
    }
#else
    start_us = esp_timer_get_time();
    ret = esp_lcd_panel_reset(display->panel);
    if (check_step(ret, "Panel reset", NULL, start_us) != ESP_OK) {
        return ret;
    }
#endif
    start_us = esp_timer_get_time();
    ret = esp_lcd_panel_init(display->panel);
    if (check_step(ret, "Panel init",
                   "The panel did not take the init sequence: check the FPC cable and the "
                   "panel supply, and that menuconfig selects the panel fitted ("
                   P4_DISPLAY_PANEL_NAME ")",
                   start_us) != ESP_OK) {
        return ret;
    }
#if CONFIG_P4_BOARD_070 && CONFIG_P4_070_PANEL_JD9165
    // Display on once more with the video stream running, as in the tested code.
    ret = esp_lcd_panel_io_tx_param(display->dbi_io, 0x29, NULL, 0);
    if (check_step(ret, "Display on", NULL, start_us) != ESP_OK) {
        return ret;
    }
#endif
#if CONFIG_P4_DISPLAY_DIAGNOSTICS
    if (diagnose) {
        diag_frame_rate(display);
    }
#endif
    return ESP_OK;
}

esp_err_t p4_display_new(p4_display_handle_t *ret_display)
{
    if (!ret_display) {
        return ESP_ERR_INVALID_ARG;
    }
    *ret_display = NULL;

    p4_display_handle_t display = calloc(1, sizeof(*display));
    if (!display) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t ret = backlight_init(display);
    if (ret != ESP_OK) {
        goto fail;
    }

    esp_ldo_channel_config_t ldo_config = {
        .chan_id = LCD_DPHY_LDO_CHANNEL,
        .voltage_mv = LCD_DPHY_VOLTAGE_MV,
    };
    ret = esp_ldo_acquire_channel(&ldo_config, &display->dphy_ldo);
    if (ret != ESP_OK) {
        goto fail;
    }
    ESP_LOGI(TAG, "MIPI D-PHY powered at 2.5V");
#if CONFIG_P4_DISPLAY_DIAGNOSTICS
    diag_log_config();
#endif
    ret = start_pipeline(display, true);
    if (ret != ESP_OK) {
        goto fail;
    }
#if CONFIG_P4_DISPLAY_DIAGNOSTICS
    diag_color_bars(display);
#endif

    *ret_display = display;
    ESP_LOGI(TAG, "%s display initialized: %dx%d, %d lanes at %d Mbps", P4_DISPLAY_PANEL_NAME,
             P4_DISPLAY_NATIVE_H_RES, P4_DISPLAY_NATIVE_V_RES, LCD_DSI_LANE_NUM,
             LCD_DSI_LANE_RATE_MBPS);
    return ESP_OK;

fail:
    p4_display_del(display);
    return ret;
}

esp_err_t p4_display_restart(p4_display_handle_t display)
{
    if (!display) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t ret = stop_pipeline(display);
    if (ret == ESP_OK) {
        ret = start_pipeline(display, false);
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Display restart failed: %s", esp_err_to_name(ret));
    }
    return ret;
}

