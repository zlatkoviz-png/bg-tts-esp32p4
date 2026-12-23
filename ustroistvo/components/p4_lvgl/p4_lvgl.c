#include "p4_lvgl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/ppa.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "p4_board.h"
#include "p4_display.h"
#include "p4_io_expander_070.h"
#include "p4_touch.h"

#define LVGL_TICK_PERIOD_MS    2
#define LVGL_TASK_STACK_SIZE   8192
#define LVGL_TASK_PRIORITY     3
#define LVGL_TASK_MIN_DELAY_MS 2
#define LVGL_TASK_MAX_DELAY_MS 20

// Two draw buffers of 32 full-width rows each in internal RAM (64 KB each at
// 1024 or 1280 px wide). More rows cost internal RAM that the SD card, Wi-Fi
// and USB need for DMA. Rotated orientations use the PPA: invalidated areas
// are grown to 64 x 32 blocks, so with exactly 32 rows every PPA transaction
// covers only whole SRM macro blocks (see round_area_cb()). The EPC-ESP32P4-070 can be
// flipped at runtime, so it needs the same 32 rows at rotation 0 as well.
#define LVGL_DRAW_BUFFER_LINES 32
#define LVGL_PPA_ALIGN_X          64
#define LVGL_PPA_ALIGN_Y          32
// Upper bound for one PPA transaction before it is treated as stalled.
#define LVGL_PPA_TIMEOUT_MS       200

static const char *TAG = "p4_lvgl";

struct p4_lvgl {
    p4_display_handle_t display;
    p4_touch_handle_t touch;
    lv_display_t *lv_display;
    lv_indev_t *lv_touch;
    esp_lcd_touch_point_data_t touch_points[P4_LVGL_MAX_TOUCH_POINTS];
    uint8_t touch_point_count;
    int64_t last_touch_error_log_us;
    void *draw_buffer_1;
    void *draw_buffer_2;
    ppa_client_handle_t ppa_srm;
    SemaphoreHandle_t flush_done;
    void *framebuffer;
    bool ppa_disabled;
    bool direct_mode;     // LVGL paused, the application draws (e.g. video)
    // A PPA/CPU copy was started and its flush_done not yet taken. LVGL does
    // not wait after the last area of a frame, so this can stay set after a
    // refresh; flush_wait_cb() uses it to wait exactly once per copy.
    volatile bool flush_pending;
    esp_timer_handle_t tick_timer;
    SemaphoreHandle_t mutex;
    TaskHandle_t task;
};

static ppa_srm_rotation_angle_t ppa_angle(lv_display_rotation_t rotation)
{
    // PPA angles are counterclockwise. LV_DISPLAY_ROTATION_n needs the rendered
    // area turned n degrees counterclockwise to land in the native framebuffer.
    switch (rotation) {
    case LV_DISPLAY_ROTATION_90:
        return PPA_SRM_ROTATION_ANGLE_90;
    case LV_DISPLAY_ROTATION_180:
        return PPA_SRM_ROTATION_ANGLE_180;
    case LV_DISPLAY_ROTATION_270:
        return PPA_SRM_ROTATION_ANGLE_270;
    default:
        return PPA_SRM_ROTATION_ANGLE_0;
    }
}

/*
 * The PPA SRM engine processes pictures in macro blocks. With many small, oddly
 * sized areas (fast multi-point touch drawing reproduces it) an SRM transaction
 * can stall forever; ESP-IDF already carries a partial-macro-block workaround
 * for ESP32-P4 (DIG-734). Growing every invalidated area to whole 64 x 32 blocks
 * avoids odd partial blocks.
 *
 * 720 and 600 (the EPC-ESP32P4-050 and EPC-ESP32P4-070 UI heights) are not multiples of 32. An
 * area in the bottom band must not shrink below 32 rows when clipped to the
 * screen: LVGL's get_max_row()
 * cannot fit such an area into 32-row rounding, returns 0 rows, and then
 * flushes empty areas that the PPA rejects ("block_w/h ... does not fit").
 * So an area that runs past the edge keeps its whole-block size and is moved
 * back inside the screen instead.
 */
static void round_axis(int32_t *start, int32_t *end, int32_t align, int32_t max)
{
    int32_t first = *start / align * align;
    int32_t last = (*end / align + 1) * align - 1;
    if (last > max) {
        const int32_t size = last - first + 1;  // whole blocks
        last = max;
        first = LV_MAX(0, max + 1 - size);
    }
    *start = first;
    *end = last;
}

static void round_area_cb(lv_event_t *event)
{
    lv_display_t *display = lv_event_get_current_target(event);
    lv_area_t *area = lv_event_get_param(event);
    if (lv_display_get_rotation(display) == LV_DISPLAY_ROTATION_0) {
        return;  // not rotated: flushed with the DPI DMA2D copy, any size works
    }
    round_axis(&area->x1, &area->x2, LVGL_PPA_ALIGN_X,
               lv_display_get_horizontal_resolution(display) - 1);
    round_axis(&area->y1, &area->y2, LVGL_PPA_ALIGN_Y,
               lv_display_get_vertical_resolution(display) - 1);
}

/*
 * CPU rotation of one area straight into the framebuffer, with cache write
 * back. Slow (the writes go down PSRAM columns), so it is used only after a
 * PPA transaction has stalled, and for the thin edges of direct-mode pictures.
 */
static void rotate_cpu(p4_lvgl_handle_t gui, lv_display_t *display, const lv_area_t *area,
                       const uint8_t *pixel_map, uint32_t stride_px)
{
    lv_area_t native_area = *area;
    lv_display_rotate_area(display, &native_area);
    lv_display_rotation_t rotation = lv_display_get_rotation(display);
    int32_t width = lv_area_get_width(area);
    int32_t height = lv_area_get_height(area);
    const uint16_t *src = (const uint16_t *)pixel_map;
    uint16_t *fb = gui->framebuffer;

    for (int32_t y = 0; y < height; y++) {
        for (int32_t x = 0; x < width; x++) {
            int32_t col;
            int32_t row;
            if (rotation == LV_DISPLAY_ROTATION_0) {
                col = x;
                row = y;
            } else if (rotation == LV_DISPLAY_ROTATION_90) {
                col = y;
                row = width - 1 - x;
            } else if (rotation == LV_DISPLAY_ROTATION_180) {
                col = width - 1 - x;
                row = height - 1 - y;
            } else {
                col = height - 1 - y;
                row = x;
            }
            fb[(native_area.y1 + row) * P4_DISPLAY_NATIVE_H_RES + native_area.x1 + col] =
                src[y * stride_px + x];
        }
    }
    uint8_t *start = (uint8_t *)(fb + native_area.y1 * P4_DISPLAY_NATIVE_H_RES);
    size_t size = (size_t)lv_area_get_height(&native_area) * P4_DISPLAY_NATIVE_H_RES *
                  sizeof(uint16_t);
    esp_cache_msync(start, size, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
}

/* Fallback after a PPA stall: rotate on the CPU and report the flush done. */
static void flush_rotated_cpu(p4_lvgl_handle_t gui, lv_display_t *display,
                              const lv_area_t *area, const uint8_t *pixel_map,
                              uint32_t stride_px)
{
    rotate_cpu(gui, display, area, pixel_map, stride_px);
    xSemaphoreGive(gui->flush_done);
}

/*
 * Rotated orientations: the PPA (Pixel-Processing Accelerator) rotates the
 * rendered area and writes it straight into the DSI framebuffer. The driver
 * writes the input cache back and invalidates the output window itself; the
 * output buffer and size must be cache-line aligned, which the DPI framebuffer
 * already is. Completion is signalled from ppa_done_cb().
 */
/* stride_px: pixels per source row; the caller waits on flush_done. */
static void flush_rotated(p4_lvgl_handle_t gui, lv_display_t *display,
                          const lv_area_t *area, const uint8_t *pixel_map, uint32_t stride_px)
{
    if (gui->ppa_disabled) {
        flush_rotated_cpu(gui, display, area, pixel_map, stride_px);
        return;
    }
    lv_area_t native_area = *area;
    lv_display_rotate_area(display, &native_area);

    uint32_t width = (uint32_t)lv_area_get_width(area);
    uint32_t height = (uint32_t)lv_area_get_height(area);
    const ppa_srm_oper_config_t config = {
        .in = {
            .buffer = (void *)pixel_map,
            .pic_w = stride_px,
            .pic_h = height,
            .block_w = width,
            .block_h = height,
            .srm_cm = PPA_SRM_COLOR_MODE_RGB565,
        },
        .out = {
            .buffer = gui->framebuffer,
            .buffer_size = P4_DISPLAY_NATIVE_H_RES * P4_DISPLAY_NATIVE_V_RES *
                           sizeof(lv_color16_t),
            .pic_w = P4_DISPLAY_NATIVE_H_RES,
            .pic_h = P4_DISPLAY_NATIVE_V_RES,
            .block_offset_x = (uint32_t)native_area.x1,
            .block_offset_y = (uint32_t)native_area.y1,
            .srm_cm = PPA_SRM_COLOR_MODE_RGB565,
        },
        .rotation_angle = ppa_angle(lv_display_get_rotation(display)),
        .scale_x = 1.0f,
        .scale_y = 1.0f,
        .mode = PPA_TRANS_MODE_NON_BLOCKING,
        .user_data = gui,
    };
    esp_err_t err = ppa_do_scale_rotate_mirror(gui->ppa_srm, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "PPA rotation failed: %s", esp_err_to_name(err));
        xSemaphoreGive(gui->flush_done);
    }
}

static void flush_cb(lv_display_t *display, const lv_area_t *area,
                     uint8_t *pixel_map)
{
    p4_lvgl_handle_t gui = lv_display_get_user_data(display);
    if (lv_display_get_rotation(display) != LV_DISPLAY_ROTATION_0) {
        gui->flush_pending = true;
        const uint32_t stride_px =
            lv_draw_buf_width_to_stride(lv_area_get_width(area), LV_COLOR_FORMAT_RGB565) /
            sizeof(lv_color16_t);
        flush_rotated(gui, display, area, pixel_map, stride_px);
        return;
    }

    esp_lcd_panel_handle_t panel = p4_display_get_panel(gui->display);
    esp_err_t err = esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1,
                                               area->x2 + 1, area->y2 + 1,
                                               pixel_map);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD flush failed: %s", esp_err_to_name(err));
        lv_display_flush_ready(display);
    }
}

static bool ppa_done_cb(ppa_client_handle_t client, ppa_event_data_t *event_data,
                        void *user_data)
{
    (void)client;
    (void)event_data;
    p4_lvgl_handle_t gui = user_data;
    BaseType_t need_yield = pdFALSE;
    xSemaphoreGiveFromISR(gui->flush_done, &need_yield);
    return need_yield == pdTRUE;
}

static void flush_wait_cb(lv_display_t *display)
{
    // Block the LVGL task (instead of spinning) until the PPA finishes.
    p4_lvgl_handle_t gui = lv_display_get_user_data(display);
    if (!gui->flush_pending) {
        return;  // already waited for (e.g. by direct mode)
    }
    const bool done = xSemaphoreTake(gui->flush_done, pdMS_TO_TICKS(LVGL_PPA_TIMEOUT_MS)) == pdTRUE;
    gui->flush_pending = false;
    if (!done) {
        // A stalled transaction never frees its slot and the PPA driver cannot
        // cancel it, so every later call would fail with ESP_FAIL. Switch to CPU
        // rotation for the rest of this boot.
        gui->ppa_disabled = true;
        ESP_LOGE(TAG, "PPA rotation did not finish within %d ms; using CPU rotation",
                 LVGL_PPA_TIMEOUT_MS);
    }
}

static esp_err_t init_ppa_rotation(p4_lvgl_handle_t gui)
{
    esp_err_t err = esp_lcd_dpi_panel_get_frame_buffer(
        p4_display_get_panel(gui->display), 1, &gui->framebuffer);
    if (err != ESP_OK) {
        return err;
    }
    gui->flush_done = xSemaphoreCreateBinary();
    if (gui->flush_done == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const ppa_client_config_t ppa_config = {
        .oper_type = PPA_OPERATION_SRM,
        .max_pending_trans_num = 1,
    };
    err = ppa_register_client(&ppa_config, &gui->ppa_srm);
    if (err != ESP_OK) {
        return err;
    }
    const ppa_event_callbacks_t ppa_callbacks = {
        .on_trans_done = ppa_done_cb,
    };
    err = ppa_client_register_event_callbacks(gui->ppa_srm, &ppa_callbacks);
    if (err != ESP_OK) {
        return err;
    }
    lv_display_set_flush_wait_cb(gui->lv_display, flush_wait_cb);
    lv_display_add_event_cb(gui->lv_display, round_area_cb, LV_EVENT_INVALIDATE_AREA, NULL);
    return ESP_OK;
}

static bool flush_done_cb(esp_lcd_panel_handle_t panel,
                          esp_lcd_dpi_panel_event_data_t *event_data,
                          void *user_ctx)
{
    (void)panel;
    (void)event_data;
    lv_display_t *display = user_ctx;
    lv_display_flush_ready(display);
    return false;
}

static void touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    p4_lvgl_handle_t gui = lv_indev_get_user_data(indev);
    if (gui->touch == NULL) {  // not fitted
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    esp_lcd_touch_handle_t touch = p4_touch_get_handle(gui->touch);

    esp_err_t err = esp_lcd_touch_read_data(touch);
    gui->touch_point_count = 0;
    if (err == ESP_OK) {
        err = esp_lcd_touch_get_data(touch,
                                     gui->touch_points,
                                     &gui->touch_point_count,
                                     P4_LVGL_MAX_TOUCH_POINTS);
    }
    if (err != ESP_OK) {
        int64_t now = esp_timer_get_time();
        if (now - gui->last_touch_error_log_us >= 1000000) {
            ESP_LOGW(TAG, "Touch read failed: %s", esp_err_to_name(err));
            gui->last_touch_error_log_us = now;
        }
    }
    // In direct mode the screen shows the application's pixels, not the
    // widgets: keep the points for p4_lvgl_get_touch_points(), but do not
    // press buttons that are not visible.
    if (err == ESP_OK && gui->touch_point_count > 0 && !gui->direct_mode) {
        data->point.x = gui->touch_points[0].x;
        data->point.y = gui->touch_points[0].y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static void tick_cb(void *arg)
{
    (void)arg;
    lv_tick_inc(LVGL_TICK_PERIOD_MS);
}

static void lvgl_task(void *arg)
{
    p4_lvgl_handle_t gui = (p4_lvgl_handle_t)arg;
    esp_err_t wdt_err = esp_task_wdt_add(NULL);
    if (wdt_err != ESP_OK) {
        ESP_LOGW(TAG, "Unable to watch LVGL task: %s", esp_err_to_name(wdt_err));
    }

    while (true) {
        if (wdt_err == ESP_OK) {
            esp_task_wdt_reset();
        }
        uint32_t delay_ms = LVGL_TASK_MAX_DELAY_MS;
        if (xSemaphoreTakeRecursive(gui->mutex, portMAX_DELAY) == pdTRUE) {
            delay_ms = lv_timer_handler();
            xSemaphoreGiveRecursive(gui->mutex);
        }
        if (delay_ms < LVGL_TASK_MIN_DELAY_MS) {
            delay_ms = LVGL_TASK_MIN_DELAY_MS;
        } else if (delay_ms > LVGL_TASK_MAX_DELAY_MS) {
            delay_ms = LVGL_TASK_MAX_DELAY_MS;
        }
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}

/* Without the GT911: list what answers on the bus, to identify another touch
 * controller (for example on a different panel). */
static void log_i2c_devices(i2c_master_bus_handle_t i2c_bus)
{
    char found[128] = "";
    size_t used = 0;
    for (uint16_t address = 0x08; address < 0x78; address++) {
        if (i2c_master_probe(i2c_bus, address, 20) == ESP_OK && used + 6 < sizeof(found)) {
            used += snprintf(found + used, sizeof(found) - used, " 0x%02X", address);
        }
    }
    ESP_LOGW(TAG, "I2C devices on the bus:%s (GT911 is 0x5D or 0x14)",
             used > 0 ? found : " none");
}

esp_err_t p4_lvgl_start_with_config(
    i2c_master_bus_handle_t i2c_bus,
    const p4_lvgl_config_t *config,
    p4_lvgl_handle_t *ret_gui)
{
    if (i2c_bus == NULL || config == NULL || ret_gui == NULL ||
            config->rotation > LV_DISPLAY_ROTATION_270) {
        return ESP_ERR_INVALID_ARG;
    }
    *ret_gui = NULL;

#if P4_BOARD_HAS_IO_EXPANDER
    // EPC-ESP32P4-070: the PCA9535 carries the touch reset (and optional LCD reset) lines.
    esp_err_t expander_err = p4_io_expander_init(i2c_bus);
    if (expander_err != ESP_OK) {
        return expander_err;
    }
#endif

    p4_lvgl_handle_t gui = calloc(1, sizeof(*gui));
    if (gui == NULL) {
        return ESP_ERR_NO_MEM;
    }

    gui->mutex = xSemaphoreCreateRecursiveMutex();
    if (gui->mutex == NULL) {
        free(gui);
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = p4_display_new(&gui->display);
    if (err != ESP_OK) {
        goto fail;
    }
    // The touch panel is an assembly option: without it the UI still starts,
    // it only cannot be operated (p4_lvgl_has_touch()).
    err = p4_touch_new(i2c_bus, &gui->touch);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "No touch controller (%s): the UI starts without touch input",
                 esp_err_to_name(err));
        gui->touch = NULL;
        log_i2c_devices(i2c_bus);
    }

    lv_init();
    gui->lv_display = lv_display_create(P4_DISPLAY_NATIVE_H_RES,
                                         P4_DISPLAY_NATIVE_V_RES);
    if (gui->lv_display == NULL) {
        err = ESP_ERR_NO_MEM;
        goto fail;
    }
    lv_display_set_color_format(gui->lv_display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_rotation(gui->lv_display, config->rotation);
    lv_display_set_user_data(gui->lv_display, gui);
    lv_display_set_flush_cb(gui->lv_display, flush_cb);

    const size_t draw_buffer_size =
        (size_t)lv_display_get_horizontal_resolution(gui->lv_display) *
        LVGL_DRAW_BUFFER_LINES * sizeof(lv_color16_t);
    gui->draw_buffer_1 = heap_caps_aligned_calloc(
        64, 1, draw_buffer_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); /* govori: 160 KB internal RAM go to Wi-Fi DMA and speech */
    gui->draw_buffer_2 = heap_caps_aligned_calloc(
        64, 1, draw_buffer_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); /* govori: 160 KB internal RAM go to Wi-Fi DMA and speech */
    if (gui->draw_buffer_1 == NULL || gui->draw_buffer_2 == NULL) {
        err = ESP_ERR_NO_MEM;
        goto fail;
    }
    lv_display_set_buffers(gui->lv_display, gui->draw_buffer_1,
                           gui->draw_buffer_2, draw_buffer_size,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    esp_lcd_dpi_panel_event_callbacks_t panel_callbacks = {
        .on_color_trans_done = flush_done_cb,
    };
    err = esp_lcd_dpi_panel_register_event_callbacks(
        p4_display_get_panel(gui->display), &panel_callbacks,
        gui->lv_display);
    if (err != ESP_OK) {
        goto fail;
    }
    // The PPA is set up for every start rotation: a rotated UI uses it for
    // every flush; a UI started at 0 degrees (EPC-ESP32P4-070) uses it once turned
    // upside down, and for direct drawing.
    err = init_ppa_rotation(gui);
    if (err != ESP_OK) {
        goto fail;
    }

    gui->lv_touch = lv_indev_create();
    if (gui->lv_touch == NULL) {
        err = ESP_ERR_NO_MEM;
        goto fail;
    }
    lv_indev_set_type(gui->lv_touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(gui->lv_touch, gui->lv_display);
    lv_indev_set_user_data(gui->lv_touch, gui);
    lv_indev_set_read_cb(gui->lv_touch, touch_read_cb);

    const esp_timer_create_args_t timer_args = {
        .callback = tick_cb,
        .name = "lvgl_tick",
    };
    err = esp_timer_create(&timer_args, &gui->tick_timer);
    if (err != ESP_OK) {
        goto fail;
    }
    err = esp_timer_start_periodic(gui->tick_timer,
                                   LVGL_TICK_PERIOD_MS * 1000U);
    if (err != ESP_OK) {
        goto fail;
    }

    BaseType_t created = xTaskCreate(lvgl_task, "lvgl", LVGL_TASK_STACK_SIZE,
                                     gui, LVGL_TASK_PRIORITY, &gui->task);
    if (created != pdPASS) {
        err = ESP_ERR_NO_MEM;
        goto fail;
    }
    *ret_gui = gui;
    ESP_LOGI(TAG, "LVGL ready: %ldx%ld RGB565, rotation=%d, two %u-line buffers",
             (long)lv_display_get_horizontal_resolution(gui->lv_display),
             (long)lv_display_get_vertical_resolution(gui->lv_display),
             (int)config->rotation, LVGL_DRAW_BUFFER_LINES);
    return ESP_OK;

fail:
    if (gui->tick_timer != NULL) {
        esp_timer_stop(gui->tick_timer);
        esp_timer_delete(gui->tick_timer);
    }
    if (gui->lv_touch != NULL) {
        lv_indev_delete(gui->lv_touch);
    }
    if (gui->lv_display != NULL) {
        lv_display_delete(gui->lv_display);
    }
    free(gui->draw_buffer_1);
    free(gui->draw_buffer_2);
    if (gui->ppa_srm != NULL) {
        ppa_unregister_client(gui->ppa_srm);
    }
    if (gui->flush_done != NULL) {
        vSemaphoreDelete(gui->flush_done);
    }
    if (gui->touch != NULL) {
        p4_touch_del(gui->touch);
    }
    if (gui->display != NULL) {
        p4_display_del(gui->display);
    }
    vSemaphoreDelete(gui->mutex);
    free(gui);
    return err;
}

esp_err_t p4_lvgl_start(i2c_master_bus_handle_t i2c_bus,
                        p4_lvgl_handle_t *ret_gui)
{
    const p4_lvgl_config_t config = P4_LVGL_CONFIG_DEFAULT();
    return p4_lvgl_start_with_config(i2c_bus, &config, ret_gui);
}

bool p4_lvgl_lock(p4_lvgl_handle_t gui, uint32_t timeout_ms)
{
    if (gui == NULL) {
        return false;
    }
    TickType_t ticks = timeout_ms == UINT32_MAX
                           ? portMAX_DELAY
                           : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(gui->mutex, ticks) == pdTRUE;
}

void p4_lvgl_unlock(p4_lvgl_handle_t gui)
{
    if (gui != NULL) {
        xSemaphoreGiveRecursive(gui->mutex);
    }
}

lv_display_t *p4_lvgl_get_display(p4_lvgl_handle_t gui)
{
    return gui != NULL ? gui->lv_display : NULL;
}

lv_display_rotation_t p4_lvgl_get_rotation(p4_lvgl_handle_t gui)
{
    return gui != NULL ? lv_display_get_rotation(gui->lv_display)
                       : LV_DISPLAY_ROTATION_0;
}

esp_err_t p4_lvgl_set_rotation(p4_lvgl_handle_t gui,
                               lv_display_rotation_t rotation)
{
    // Only a turn by 0 or 180 degrees: the logical size stays the same, so
    // every screen and its layout stay valid; only the PPA angle and the touch
    // mapping change, and both follow lv_display_get_rotation() on every use.
    if (gui == NULL || rotation > LV_DISPLAY_ROTATION_270 ||
            ((rotation ^ lv_display_get_rotation(gui->lv_display)) & 1) != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!p4_lvgl_lock(gui, UINT32_MAX)) {
        return ESP_ERR_TIMEOUT;
    }
    if (lv_display_get_rotation(gui->lv_display) != rotation) {
        lv_display_set_rotation(gui->lv_display, rotation);
        lv_obj_invalidate(lv_display_get_screen_active(gui->lv_display));
        ESP_LOGI(TAG, "Display rotation set to %d degrees", (int)rotation * 90);
    }
    p4_lvgl_unlock(gui);
    return ESP_OK;
}

bool p4_lvgl_has_touch(p4_lvgl_handle_t gui)
{
    return gui != NULL && gui->touch != NULL;
}

esp_err_t p4_lvgl_get_touch_points(
    p4_lvgl_handle_t gui,
    esp_lcd_touch_point_data_t *points,
    uint8_t *point_count,
    uint8_t max_point_count)
{
    if (gui == NULL || points == NULL || point_count == NULL || max_point_count == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!p4_lvgl_lock(gui, UINT32_MAX)) {
        return ESP_ERR_TIMEOUT;
    }
    uint8_t source_count = gui->touch_point_count;
    uint8_t count = 0;
    int32_t logical_width = lv_display_get_horizontal_resolution(gui->lv_display);
    int32_t logical_height = lv_display_get_vertical_resolution(gui->lv_display);
    for (uint8_t i = 0; i < source_count && count < max_point_count; i++) {
        if (gui->touch_points[i].x >= P4_DISPLAY_NATIVE_H_RES ||
                gui->touch_points[i].y >= P4_DISPLAY_NATIVE_V_RES) {
            continue;
        }
        points[count] = gui->touch_points[i];
        lv_point_t point = {
            .x = points[count].x,
            .y = points[count].y,
        };
        lv_display_rotate_point(gui->lv_display, &point);
        if (point.x < 0 || point.y < 0 ||
                point.x >= logical_width || point.y >= logical_height) {
            continue;
        }
        points[count].x = (uint16_t)point.x;
        points[count].y = (uint16_t)point.y;
        count++;
    }
    *point_count = count;
    p4_lvgl_unlock(gui);
    return ESP_OK;
}

esp_err_t p4_lvgl_set_backlight(p4_lvgl_handle_t gui, uint8_t percent)
{
    if (gui == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    return p4_display_set_backlight(gui->display, percent);
}

uint8_t p4_lvgl_get_backlight(p4_lvgl_handle_t gui)
{
    return gui != NULL ? p4_display_get_backlight(gui->display) : 0;
}

/*
 * Direct drawing: pause LVGL and let the application put pixels straight into
 * the framebuffer (video, camera). The PPA copies each picture to the panel,
 * rotated exactly as it does for LVGL's own areas.
 */
#define FRAMEBUFFER_BYTES \
    (P4_DISPLAY_NATIVE_H_RES * P4_DISPLAY_NATIVE_V_RES * sizeof(uint16_t))

esp_err_t p4_lvgl_direct_begin(p4_lvgl_handle_t gui)
{
    if (gui == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (gui->ppa_srm == NULL) {
        return ESP_ERR_NOT_SUPPORTED;  // the PPA client failed to start
    }
    if (!p4_lvgl_lock(gui, UINT32_MAX)) {
        return ESP_ERR_TIMEOUT;
    }
    if (!gui->direct_mode) {
        lv_refr_now(gui->lv_display);     // render what LVGL has pending
        flush_wait_cb(gui->lv_display);   // and wait for its last area, which LVGL does not
        lv_display_enable_invalidation(gui->lv_display, false);
        gui->direct_mode = true;
        memset(gui->framebuffer, 0, FRAMEBUFFER_BYTES);  // black borders around the picture
        esp_cache_msync(gui->framebuffer, FRAMEBUFFER_BYTES, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    }
    p4_lvgl_unlock(gui);
    return ESP_OK;
}

esp_err_t p4_lvgl_direct_draw(p4_lvgl_handle_t gui, int32_t x, int32_t y, int32_t width,
                              int32_t height, const uint16_t *pixels)
{
    if (gui == NULL || pixels == NULL || width <= 0 || height <= 0 || x < 0 || y < 0 ||
        x + width > lv_display_get_horizontal_resolution(gui->lv_display) ||
        y + height > lv_display_get_vertical_resolution(gui->lv_display)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!gui->direct_mode) {
        return ESP_ERR_INVALID_STATE;
    }
    // The PPA takes only whole 64 x 32 blocks (see LVGL_PPA_ALIGN_*): it
    // rotates the aligned core of the picture, the CPU the thin edges around
    // it. A full-screen picture only has a short bottom edge where the UI height
    // is not a multiple of 32 (720, 600).
    lv_display_t *display = gui->lv_display;
    const uint16_t *src = pixels;
    const int32_t x_end = x + width;
    const int32_t y_end = y + height;
    const int32_t cx1 = (x + LVGL_PPA_ALIGN_X - 1) / LVGL_PPA_ALIGN_X * LVGL_PPA_ALIGN_X;
    const int32_t cy1 = (y + LVGL_PPA_ALIGN_Y - 1) / LVGL_PPA_ALIGN_Y * LVGL_PPA_ALIGN_Y;
    const int32_t cx2 = x_end / LVGL_PPA_ALIGN_X * LVGL_PPA_ALIGN_X;  // exclusive
    const int32_t cy2 = y_end / LVGL_PPA_ALIGN_Y * LVGL_PPA_ALIGN_Y;
    const bool core = !gui->ppa_disabled && cx2 > cx1 && cy2 > cy1;
    if (!core) {
        // All on the CPU (tiny picture, or the PPA stalled earlier): in bands,
        // with a tick of rest between them so lower-priority tasks still run.
        for (int32_t row = y; row < y_end; row += LVGL_PPA_ALIGN_Y) {
            const lv_area_t band = {.x1 = x, .y1 = row, .x2 = x_end - 1,
                                    .y2 = LV_MIN(row + LVGL_PPA_ALIGN_Y, y_end) - 1};
            rotate_cpu(gui, display, &band, (const uint8_t *)(src + (row - y) * width),
                       (uint32_t)width);
            vTaskDelay(1);
        }
        return ESP_OK;
    }
    const lv_area_t edges[] = {
        {.x1 = x, .y1 = y, .x2 = x_end - 1, .y2 = cy1 - 1},        // top
        {.x1 = x, .y1 = cy2, .x2 = x_end - 1, .y2 = y_end - 1},    // bottom
        {.x1 = x, .y1 = cy1, .x2 = cx1 - 1, .y2 = cy2 - 1},        // left
        {.x1 = cx2, .y1 = cy1, .x2 = x_end - 1, .y2 = cy2 - 1},    // right
    };
    for (size_t i = 0; i < sizeof(edges) / sizeof(edges[0]); i++) {
        const lv_area_t *e = &edges[i];
        if (e->x2 >= e->x1 && e->y2 >= e->y1) {
            rotate_cpu(gui, display, e,
                       (const uint8_t *)(src + (e->y1 - y) * width + (e->x1 - x)),
                       (uint32_t)width);
        }
    }
    // Then the core, after the edges: their cache write-back is done by now.
    const lv_area_t area = {.x1 = cx1, .y1 = cy1, .x2 = cx2 - 1, .y2 = cy2 - 1};
    gui->flush_pending = true;
    flush_rotated(gui, display, &area,
                  (const uint8_t *)(src + (cy1 - y) * width + (cx1 - x)), (uint32_t)width);
    flush_wait_cb(display);  // the copy is done when this returns
    return ESP_OK;
}

esp_err_t p4_lvgl_direct_end(p4_lvgl_handle_t gui)
{
    if (gui == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!p4_lvgl_lock(gui, UINT32_MAX)) {
        return ESP_ERR_TIMEOUT;
    }
    if (gui->direct_mode) {
        gui->direct_mode = false;
        lv_display_enable_invalidation(gui->lv_display, true);
        lv_obj_invalidate(lv_display_get_screen_active(gui->lv_display));  // redraw the UI
        // The tap that ended direct mode (stop a video, wake the screen) must
        // not also press the widget under the finger.
        lv_indev_wait_release(gui->lv_touch);
        // Direct mode had no LVGL input: count the end as user activity, so
        // an inactivity timer does not fire straight away.
        lv_display_trigger_activity(gui->lv_display);
    }
    p4_lvgl_unlock(gui);
    return ESP_OK;
}

esp_err_t p4_lvgl_restart_display(p4_lvgl_handle_t gui)
{
    if (gui == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!p4_lvgl_lock(gui, UINT32_MAX)) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (gui->direct_mode) {  // LVGL does not draw, the frame buffer is unused
        err = p4_display_restart(gui->display);
        esp_lcd_panel_handle_t panel = p4_display_get_panel(gui->display);
        if (err == ESP_OK) {
            const esp_lcd_dpi_panel_event_callbacks_t panel_callbacks = {
                .on_color_trans_done = flush_done_cb,
            };
            err = esp_lcd_dpi_panel_register_event_callbacks(panel, &panel_callbacks,
                                                             gui->lv_display);
        }
        if (err == ESP_OK) {
            err = esp_lcd_dpi_panel_get_frame_buffer(panel, 1, &gui->framebuffer);
        }
        if (err == ESP_OK) {
            memset(gui->framebuffer, 0, FRAMEBUFFER_BYTES);
            esp_cache_msync(gui->framebuffer, FRAMEBUFFER_BYTES, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
        }
    }
    p4_lvgl_unlock(gui);
    return err;
}

bool p4_lvgl_is_direct(p4_lvgl_handle_t gui)
{
    return gui != NULL && gui->direct_mode;
}
