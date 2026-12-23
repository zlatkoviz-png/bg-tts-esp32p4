#include "sdkconfig.h"

#if CONFIG_P4_BOARD_070 && CONFIG_P4_070_PANEL_JD9165

#include <stdint.h>
#include <string.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/mipi_dsi_host_ll.h"
#include "hal/mipi_dsi_types.h"

#include "jd9165_boe_init_070.h"

/*
 * JD9165BA with the BOE TV070WSQ-N11 7" IPS panel, 1024 x 600, from the panel
 * vendor's sequence (MTK_JD9165BA_BOE7.0_IPS..._20240514_andy.txt: IOVCC
 * 1.8/3.3 V, AVDD 9.8 V, VGH 20 V, VGL -8 V, VCOM 3.5 V, 1+2 dot inversion,
 * gamma 2.2). That file drives 4 DSI lanes at 307 Mbps; the ESP32-P4 has 2:
 * the only change is the lane setting in page 1 (0x0B, 0x20). Register 0x30
 * selects the page.
 *
 * The panel takes these vendor registers only as generic packets: sent as DCS
 * writes (all esp_lcd_panel_io_tx_param() can send) they are ignored and the
 * screen stays black. Only sleep-out, COLMOD and display-on are DCS commands.
 */
#define REG_MAX_LEN 14

typedef struct {
    uint8_t reg;
    uint8_t len;
    uint8_t data[REG_MAX_LEN];
} jd9165_reg_t;

static const jd9165_reg_t s_vendor_regs[] = {
    // Page 0
    {0x30, 1, {0x00}},
    {0xF7, 4, {0x49, 0x61, 0x02, 0x00}},

    // Page 1: DSI interface
    {0x30, 1, {0x01}},
    {0x04, 1, {0x0C}},
    {0x05, 1, {0x08}},
    // Lanes: 0x11 = 2, 0x12 = 3, 0x13 = 4 (the vendor file has 0x10, which
    // works with 4 lanes). 0x20 = 0x04 (r_lansel_sel_reg, commented out in the
    // vendor file) makes the panel take the lane count from 0x0B.
    {0x0B, 1, {0x11}},
    {0x20, 1, {0x04}},
    {0x1F, 1, {0x05}},  // MIPI HS settle
    {0x23, 1, {0x38}},
    {0x28, 1, {0x18}},
    {0x29, 1, {0x29}},
    {0x2A, 1, {0x01}},
    {0x2B, 1, {0x29}},
    {0x2C, 1, {0x01}},

    // Page 2: panel timing and gate signals
    {0x30, 1, {0x02}},
    {0x00, 1, {0x05}},
    {0x01, 1, {0x22}},
    {0x02, 1, {0x08}},
    {0x03, 1, {0x12}},
    {0x04, 1, {0x16}},
    {0x05, 1, {0x64}},
    {0x06, 1, {0x00}},
    {0x07, 1, {0x00}},
    {0x08, 1, {0x78}},
    {0x09, 1, {0x00}},
    {0x0A, 1, {0x04}},
    {0x0B, 11, {0x16, 0x17, 0x0B, 0x0D, 0x0D, 0x0D, 0x11, 0x10, 0x07, 0x07, 0x09}},
    {0x0C, 11, {0x09, 0x1E, 0x1E, 0x1C, 0x1C, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D}},
    {0x0D, 11, {0x0A, 0x05, 0x0B, 0x0D, 0x0D, 0x0D, 0x11, 0x10, 0x06, 0x06, 0x08}},
    {0x0E, 11, {0x08, 0x1F, 0x1F, 0x1D, 0x1D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D}},
    {0x0F, 11, {0x0A, 0x05, 0x0D, 0x0B, 0x0D, 0x0D, 0x11, 0x10, 0x1D, 0x1D, 0x1F}},
    {0x10, 11, {0x1F, 0x08, 0x08, 0x06, 0x06, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D}},
    {0x11, 11, {0x16, 0x17, 0x0D, 0x0B, 0x0D, 0x0D, 0x11, 0x10, 0x1C, 0x1C, 0x1E}},
    {0x12, 11, {0x1E, 0x09, 0x09, 0x07, 0x07, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D}},
    {0x13, 4, {0x00, 0x00, 0x00, 0x00}},
    {0x14, 4, {0x00, 0x00, 0x41, 0x41}},
    {0x15, 4, {0x00, 0x00, 0x00, 0x00}},
    {0x17, 1, {0x00}},
    {0x18, 1, {0x85}},
    {0x19, 2, {0x06, 0x09}},
    {0x1A, 2, {0x05, 0x08}},
    {0x1B, 2, {0x0A, 0x04}},
    {0x26, 1, {0x00}},
    {0x27, 1, {0x00}},

    // Page 6: gamma
    {0x30, 1, {0x06}},
    {0x12, 14, {0x3F, 0x25, 0x27, 0x35, 0x1D, 0x1B, 0x1B, 0x1A, 0x18, 0x0A, 0x2A, 0x21, 0x19, 0x30}},
    {0x13, 14, {0x3F, 0x26, 0x27, 0x35, 0x1E, 0x1C, 0x1C, 0x1A, 0x18, 0x0B, 0x2A, 0x21, 0x19, 0x30}},

    // Page 10
    {0x30, 1, {0x0A}},
    {0x02, 1, {0x4F}},
    {0x0B, 1, {0x40}},

    // Page 13
    {0x30, 1, {0x0D}},
    {0x0D, 1, {0x04}},
    {0x10, 1, {0x05}},
    {0x11, 1, {0x0C}},
    {0x12, 1, {0x05}},
    {0x13, 1, {0x0C}},

    // Back to page 0 for the DCS commands
    {0x30, 1, {0x00}},
};

#define FIFO_TIMEOUT_US 100000

/* Wait for room in the DSI host's command or payload FIFO; never hang. */
static bool wait_fifo(dsi_host_dev_t *host, bool payload)
{
    const int64_t deadline = esp_timer_get_time() + FIFO_TIMEOUT_US;
    while (payload ? mipi_dsi_host_ll_gen_is_write_fifo_full(host)
                   : mipi_dsi_host_ll_gen_is_cmd_fifo_full(host)) {
        if (esp_timer_get_time() > deadline) {
            return false;
        }
    }
    return true;
}

/* One vendor register as a generic write, in low power like the DCS commands. */
static esp_err_t write_generic(dsi_host_dev_t *host, const jd9165_reg_t *reg)
{
    if (reg->len == 1) {
        // Register and value in the packet header. Data type 0x13 as tested on
        // the board (the MIPI type for two bytes would be 0x23).
        if (!wait_fifo(host, false)) {
            return ESP_ERR_TIMEOUT;
        }
        mipi_dsi_host_ll_gen_set_packet_header(host, 0, MIPI_DSI_DT_GENERIC_SHORT_WRITE_1,
                                               reg->data[0], reg->reg);
        return ESP_OK;
    }

    uint8_t bytes[1 + REG_MAX_LEN];
    const size_t size = 1 + reg->len;
    bytes[0] = reg->reg;
    memcpy(&bytes[1], reg->data, reg->len);
    for (size_t offset = 0; offset < size; offset += 4) {
        uint32_t word = 0;
        memcpy(&word, &bytes[offset], size - offset < 4 ? size - offset : 4);
        if (!wait_fifo(host, true)) {
            return ESP_ERR_TIMEOUT;
        }
        mipi_dsi_host_ll_gen_write_payload_fifo(host, word);
    }
    if (!wait_fifo(host, false)) {
        return ESP_ERR_TIMEOUT;
    }
    mipi_dsi_host_ll_gen_set_packet_header(host, 0, MIPI_DSI_DT_GENERIC_LONG_WRITE, 0,
                                           (uint8_t)size);
    return ESP_OK;
}

esp_err_t jd9165_boe_init_070(esp_lcd_panel_io_handle_t io)
{
    dsi_host_dev_t *host = MIPI_DSI_LL_GET_HOST(0);
    // esp_lcd_new_panel_io_dbi() turns on the command ACK request. The panel
    // does not acknowledge, and the command FIFO then stalls after a few writes.
    mipi_dsi_host_ll_enable_cmd_ack(host, false);
    vTaskDelay(pdMS_TO_TICKS(100));  // let the DSI link settle, as tested

    for (size_t i = 0; i < sizeof(s_vendor_regs) / sizeof(s_vendor_regs[0]); i++) {
        esp_err_t ret = write_generic(host, &s_vendor_regs[i]);
        if (ret != ESP_OK) {
            return ret;
        }
        vTaskDelay(pdMS_TO_TICKS(1));  // a gap between the commands, as tested
    }

    esp_err_t ret = esp_lcd_panel_io_tx_param(io, 0x11, NULL, 0);  // sleep out
    if (ret != ESP_OK) {
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(120));
    ret = esp_lcd_panel_io_tx_param(io, 0x3A, (uint8_t[]){0x77}, 1);  // COLMOD: RGB888
    if (ret != ESP_OK) {
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(1));
    ret = esp_lcd_panel_io_tx_param(io, 0x29, NULL, 0);  // display on
    vTaskDelay(pdMS_TO_TICKS(20));
    return ret;
}

#endif  /* CONFIG_P4_BOARD_070 && CONFIG_P4_070_PANEL_JD9165 */
