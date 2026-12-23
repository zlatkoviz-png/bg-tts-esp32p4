#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "p4_board.h"
#include "p4_display.h"
#include "p4_io_expander_070.h"
#include "p4_touch.h"

/* Points are reported in the panel's native frame, like the display. */
#define TOUCH_NATIVE_X_RES   P4_DISPLAY_NATIVE_H_RES
#define TOUCH_NATIVE_Y_RES   P4_DISPLAY_NATIVE_V_RES
#define TOUCH_INTERRUPT_GPIO ((gpio_num_t)P4_BOARD_TOUCH_INT_GPIO)
#define TOUCH_STATUS_REG     0x814E
#define TOUCH_RESOLUTION_REG 0x8048  /* X max (2 bytes), Y max (2 bytes) */
#define TOUCH_MAX_TOUCH_REG  0x804C
#define TOUCH_POINT_BYTES    8
#define TOUCH_PROBE_TIMEOUT  50

/*
 * The touch controller reports in its own frame, configured in its firmware;
 * p4_touch_new() reads which from the chip. A landscape report on a portrait
 * panel (EPC-ESP32P4-050, AIO-ESP32P4-101) is turned into the panel's frame; a report matching
 * the panel (EPC-ESP32P4-070) is used as it is. If a panel variant shows mirrored
 * axes, change these.
 */
#define TOUCH_MIRROR_X       0
#define TOUCH_MIRROR_Y       0

_Static_assert(CONFIG_ESP_LCD_TOUCH_MAX_POINTS >= P4_TOUCH_MAX_POINTS,
               "ESP LCD touch storage must hold all board touch points");

static const char *TAG = "p4_touch";

struct p4_touch {
    esp_lcd_panel_io_handle_t io;
    esp_lcd_touch_handle_t touch;
    esp_lcd_touch_io_gt911_config_t driver_config;
};

// Raw frame reported by the GT911 (read once in p4_touch_new()). Until then,
// assume the usual landscape report.
#define TOUCH_NATIVE_LANDSCAPE (TOUCH_NATIVE_X_RES > TOUCH_NATIVE_Y_RES)
static uint16_t s_raw_x_res = TOUCH_NATIVE_LANDSCAPE ? TOUCH_NATIVE_X_RES : TOUCH_NATIVE_Y_RES;
static uint16_t s_raw_y_res = TOUCH_NATIVE_LANDSCAPE ? TOUCH_NATIVE_Y_RES : TOUCH_NATIVE_X_RES;


static esp_err_t p4_touch_read_data(esp_lcd_touch_handle_t touch)
{
    uint8_t status = 0;
    esp_err_t ret = esp_lcd_panel_io_rx_param(touch->io, TOUCH_STATUS_REG,
                                               &status, sizeof(status));
    if (ret != ESP_OK) {
        return ret;
    }

    uint8_t clear = 0;
    if ((status & 0x80) == 0) {
        return ESP_OK;
    }

    uint8_t point_count = status & 0x0f;
    if (point_count > P4_TOUCH_MAX_POINTS) {
        ret = esp_lcd_panel_io_tx_param(touch->io, TOUCH_STATUS_REG,
                                        &clear, sizeof(clear));
        if (ret == ESP_OK) {
            portENTER_CRITICAL(&touch->data.lock);
            touch->data.points = 0;
            portEXIT_CRITICAL(&touch->data.lock);
        }
        return ret;
    }

    uint8_t data[P4_TOUCH_MAX_POINTS * TOUCH_POINT_BYTES];
    if (point_count > 0) {
        ret = esp_lcd_panel_io_rx_param(touch->io, TOUCH_STATUS_REG + 1,
                                        data, point_count * TOUCH_POINT_BYTES);
        if (ret != ESP_OK) {
            return ret;
        }
    }
    ret = esp_lcd_panel_io_tx_param(touch->io, TOUCH_STATUS_REG,
                                    &clear, sizeof(clear));
    if (ret != ESP_OK) {
        return ret;
    }

    uint8_t valid_count = 0;
    uint16_t used_ids = 0;
    esp_lcd_touch_point_data_t points[P4_TOUCH_MAX_POINTS];
    for (uint8_t i = 0; i < point_count; i++) {
        const uint8_t *point = &data[i * TOUCH_POINT_BYTES];
        uint8_t track_id = point[0] & 0x0f;
        uint16_t raw_x = ((uint16_t)point[2] << 8) | point[1];
        uint16_t raw_y = ((uint16_t)point[4] << 8) | point[3];
        uint16_t id_mask = (uint16_t)(1U << track_id);
        if (track_id >= P4_TOUCH_MAX_POINTS || (used_ids & id_mask) != 0 ||
                raw_x >= s_raw_x_res || raw_y >= s_raw_y_res) {
            continue;
        }
        uint16_t x = raw_x;
        uint16_t y = raw_y;
        if ((s_raw_x_res > s_raw_y_res) != TOUCH_NATIVE_LANDSCAPE) {
            // Report turned by 90 degrees against the panel (a landscape
            // report on the EPC-ESP32P4-050 and AIO-ESP32P4-101 portrait panels): turn it back.
            x = (uint16_t)((uint32_t)(s_raw_y_res - 1 - raw_y) * TOUCH_NATIVE_X_RES / s_raw_y_res);
            y = (uint16_t)((uint32_t)raw_x * TOUCH_NATIVE_Y_RES / s_raw_x_res);
        } else if (s_raw_x_res != TOUCH_NATIVE_X_RES || s_raw_y_res != TOUCH_NATIVE_Y_RES) {
            x = (uint16_t)((uint32_t)raw_x * TOUCH_NATIVE_X_RES / s_raw_x_res);
            y = (uint16_t)((uint32_t)raw_y * TOUCH_NATIVE_Y_RES / s_raw_y_res);
        }
#if TOUCH_MIRROR_X
        x = TOUCH_NATIVE_X_RES - 1 - x;
#endif
#if TOUCH_MIRROR_Y
        y = TOUCH_NATIVE_Y_RES - 1 - y;
#endif
        used_ids |= id_mask;
        points[valid_count].track_id = track_id;
        points[valid_count].x = x;
        points[valid_count].y = y;
        points[valid_count].strength = ((uint16_t)point[6] << 8) | point[5];
        valid_count++;
    }

    portENTER_CRITICAL(&touch->data.lock);
    memcpy(touch->data.coords, points, valid_count * sizeof(points[0]));
    touch->data.points = valid_count;
    portEXIT_CRITICAL(&touch->data.lock);
    return ESP_OK;
}

/* Touch RESET, active low: a GPIO, or on the EPC-ESP32P4-070 a PCA9535 line. */
static esp_err_t set_reset(bool level)
{
#if P4_BOARD_TOUCH_RESET_GPIO >= 0
    return gpio_set_level(P4_BOARD_TOUCH_RESET_GPIO, level ? 1 : 0);
#else
    return p4_io_expander_set_output(P4_EXIO_TP_RST, level);
#endif
}

/*
 * The GT9xx latches its I2C address from INT at the rising edge of RESET:
 * INT low selects 0x5D, INT high selects 0x14. The touch is polled, so INT is
 * only used here; find_gt911() still tries both addresses.
 */
static esp_err_t reset_gt911(void)
{
    uint64_t pins = 1ULL << TOUCH_INTERRUPT_GPIO;
#if P4_BOARD_TOUCH_RESET_GPIO >= 0
    pins |= 1ULL << P4_BOARD_TOUCH_RESET_GPIO;
#endif
    const gpio_config_t outputs = {
        .pin_bit_mask = pins,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_set_level(TOUCH_INTERRUPT_GPIO, 0);
    esp_err_t ret = set_reset(false);
    if (ret == ESP_OK) {
        ret = gpio_config(&outputs);
    }
    if (ret == ESP_OK) {
        ret = set_reset(false);  // a GPIO only drives once configured
    }
    if (ret != ESP_OK) {
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
    ret = set_reset(true);
    if (ret != ESP_OK) {
        return ret;
    }
    // Hold INT low after reset, then hand it back to the GT911 as its output.
    vTaskDelay(pdMS_TO_TICKS(50));

    // gpio_set_direction() instead of a second gpio_config(), which would log
    // "conflict found for GPIO[n]" because the pin is already reserved.
    ret = gpio_set_direction(TOUCH_INTERRUPT_GPIO, GPIO_MODE_INPUT);
    vTaskDelay(pdMS_TO_TICKS(50));
    return ret;
}

static uint8_t find_gt911(i2c_master_bus_handle_t i2c_bus)
{
    static const uint8_t addresses[] = {
        ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS,
        ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP,
    };
    for (size_t i = 0; i < sizeof(addresses); i++) {
        if (i2c_master_probe(i2c_bus, addresses[i], TOUCH_PROBE_TIMEOUT) == ESP_OK) {
            return addresses[i];
        }
    }
    return 0;
}

esp_lcd_touch_handle_t p4_touch_get_handle(p4_touch_handle_t touch)
{
    return touch ? touch->touch : NULL;
}

uint8_t p4_touch_get_address(p4_touch_handle_t touch)
{
    return touch ? (uint8_t)touch->driver_config.dev_addr : 0;
}

esp_err_t p4_touch_del(p4_touch_handle_t touch)
{
    if (!touch) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t first_error = ESP_OK;
    esp_err_t ret;

    if (touch->touch) {
        ret = esp_lcd_touch_del(touch->touch);
        if (ret != ESP_OK) {
            first_error = ret;
        }
    }
    if (touch->io) {
        ret = esp_lcd_panel_io_del(touch->io);
        if (first_error == ESP_OK && ret != ESP_OK) {
            first_error = ret;
        }
    }

    free(touch);
    return first_error;
}

esp_err_t p4_touch_new(i2c_master_bus_handle_t i2c_bus, p4_touch_handle_t *ret_touch)
{
    if (!i2c_bus || !ret_touch) {
        return ESP_ERR_INVALID_ARG;
    }
    *ret_touch = NULL;

    esp_err_t ret = reset_gt911();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "GT911 reset failed: %s", esp_err_to_name(ret));
        return ret;
    }
    uint8_t address = find_gt911(i2c_bus);
    if (address == 0) {
        ESP_LOGE(TAG, "GT911 not found at 0x%02X or 0x%02X",
                 ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP);
        return ESP_ERR_NOT_FOUND;
    }

    p4_touch_handle_t touch = calloc(1, sizeof(*touch));
    if (!touch) {
        return ESP_ERR_NO_MEM;
    }

    esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    io_config.dev_addr = address;
    ret = esp_lcd_new_panel_io_i2c(i2c_bus, &io_config, &touch->io);
    if (ret != ESP_OK) {
        goto fail;
    }

    touch->driver_config.dev_addr = address;
    esp_lcd_touch_config_t touch_config = {
        .x_max = TOUCH_NATIVE_X_RES,
        .y_max = TOUCH_NATIVE_Y_RES,
        // Reset is done above and the touch is polled, so the driver owns no GPIO.
        .rst_gpio_num = GPIO_NUM_NC,
        .int_gpio_num = GPIO_NUM_NC,
        .driver_data = &touch->driver_config,
    };
    ret = esp_lcd_touch_new_i2c_gt911(touch->io, &touch_config, &touch->touch);
    if (ret != ESP_OK) {
        goto fail;
    }
    // Faster board callback: one status read, bounds and ID checks.
    touch->touch->read_data = p4_touch_read_data;

    uint8_t resolution[4] = {0};
    if (esp_lcd_panel_io_rx_param(touch->io, TOUCH_RESOLUTION_REG, resolution,
                                  sizeof(resolution)) == ESP_OK) {
        uint16_t x_res = ((uint16_t)resolution[1] << 8) | resolution[0];
        uint16_t y_res = ((uint16_t)resolution[3] << 8) | resolution[2];
        if (x_res > 0 && y_res > 0) {
            s_raw_x_res = x_res;
            s_raw_y_res = y_res;
        }
    }
    uint8_t max_touch = 0;
    if (esp_lcd_panel_io_rx_param(touch->io, TOUCH_MAX_TOUCH_REG, &max_touch, 1) == ESP_OK) {
        ESP_LOGI(TAG, "GT911 at 0x%02X, reports %ux%u, configured for %u touch points",
                 address, s_raw_x_res, s_raw_y_res, max_touch & 0x0f);
    }

    *ret_touch = touch;
    return ESP_OK;

fail:
    p4_touch_del(touch);
    return ret;
}
