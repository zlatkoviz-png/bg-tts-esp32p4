#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "es8389_codec.h"
#include "p4_board.h"
#include "p4_io_expander_070.h"
#include "p4_audio.h"

#define AUDIO_I2S_PORT I2S_NUM_0

#define AUDIO_MCLK_GPIO GPIO_NUM_13
#define AUDIO_BCLK_GPIO GPIO_NUM_12
#define AUDIO_LRCK_GPIO GPIO_NUM_10
#define AUDIO_DOUT_GPIO GPIO_NUM_9
#define AUDIO_DIN_GPIO  GPIO_NUM_11

#define AUDIO_I2C_CLOCK_HZ 400000
#define AUDIO_DEFAULT_VOLUME 80
/*
 * govori: Volume 0-100 to DAC level, never above 0 dB. The vendor's curve rose to
 * +32 dB at 100, which clipped 68 % of our speech samples. Loudness comes from the
 * limiter in chip/sila.h instead.
 */
#define AUDIO_VOLUME_CURVE      {{0, -50.0f}, {50, -18.0f}, {100, 0.0f}}
static const esp_codec_dev_vol_map_t s_volume_map[] = AUDIO_VOLUME_CURVE;
#define VOLUME_MAP_COUNT (sizeof(s_volume_map) / sizeof(s_volume_map[0]))
#define AUDIO_DEFAULT_INPUT_GAIN_DB 12.0f
// ES8389 PGA input selector 1: differential MIC1P/N and MIC2P/N. The headset
// jack's microphone contact is on MIC2P; MIC2N is AC-coupled to analog ground.
#define AUDIO_DEFAULT_INPUT_SELECTOR 1

static const char *TAG = "p4_audio";

struct p4_audio {
    i2s_chan_handle_t tx_channel;
    i2s_chan_handle_t rx_channel;
    const audio_codec_data_if_t *data_if;
    const audio_codec_ctrl_if_t *ctrl_if;
    const audio_codec_if_t *codec_if;
    esp_codec_dev_handle_t codec_dev;
    bool opened;
    uint8_t input_selector;
};

typedef struct {
    uint8_t reg;
    uint8_t value;
} codec_reg_value_t;

/* govori: codec clock choice, read by p4_audio_new().
 * 1 (default) = the driver's own row for SCLK, 1.536 MHz.
 * 0 = the vendor's table: register 0x02 = 0x40 selects SCLK (Linux es8389.h: ES8389_MCLK_FROM_SCLK = 1 << 6,
 *     and esp_codec_dev agrees), but the dividers are those for 12.288 MHz. Speech sounded nasal and mumbled;
 *     measured above 2.5 kHz the output no longer followed the input (coherence 0.02-0.08, against 0.4-0.6 with 1).
 * 2 = MCLK pin (0x02 = 0x00) with the 12.288 MHz row: no usable sound on the AIO-ESP32P4-101. */
int p4_audio_chas = 1;

static esp_err_t configure_es8389_external_mclk(esp_codec_dev_handle_t codec_dev)
{
    // esp_codec_dev 1.6.2 selects SCLK and skips this coefficient table when
    // use_mclk is true. Apply the ES8389 12.288 MHz / 48 kHz row explicitly.
    static const codec_reg_value_t clock_config[] = {
        {0x02, 0x40},
        {0x04, 0x01},
        {0x05, 0x41},
        {0x06, 0x04},
        {0x07, 0xD0},
        {0x08, 0x10},
        {0x09, 0xD1},
        {0x0A, 0x80},
        {0x0F, 0x50},
        {0x11, 0x00},
        {0x16, 0x35},
        {0x18, 0x91},
        {0x19, 0x28},
        {0x21, 0x1F},
        {0x22, 0x7F},
        {0x26, 0xBF},
        {0x30, 0xF4},
        {0x41, 0x7F},
        {0x42, 0x7F},
        {0x43, 0x10},
        {0xF0, 0x12},
        {0xF1, 0x00},
    };

    for (size_t i = 0; i < sizeof(clock_config) / sizeof(clock_config[0]); i++) {
        int ret = esp_codec_dev_write_reg(codec_dev,
                                          clock_config[i].reg,
                                          i == 0 && p4_audio_chas == 2 ? 0x00 : clock_config[i].value);
        if (ret != ESP_CODEC_DEV_OK) {
            return (esp_err_t)ret;
        }

        if (clock_config[i].reg == 0xF1) {
            continue;
        }

        int value = 0;
        ret = esp_codec_dev_read_reg(codec_dev, clock_config[i].reg, &value);
        if (ret != ESP_CODEC_DEV_OK) {
            ESP_LOGW(TAG, "Unable to read ES8389 register 0x%02x after write",
                     clock_config[i].reg);
        } else if ((uint8_t)value != clock_config[i].value) {
            ESP_LOGW(TAG,
                     "ES8389 register 0x%02x read 0x%02x after writing 0x%02x",
                     clock_config[i].reg,
                     (unsigned)((uint8_t)value),
                     clock_config[i].value);
        }
    }
    return ESP_OK;
}

static esp_err_t apply_input_selector(p4_audio_handle_t audio)
{
    static const uint8_t pga_registers[] = {0x72, 0x73};
    for (size_t i = 0; i < sizeof(pga_registers); i++) {
        int value = 0;
        int ret = esp_codec_dev_read_reg(audio->codec_dev, pga_registers[i], &value);
        if (ret != ESP_CODEC_DEV_OK) {
            return (esp_err_t)ret;
        }
        value = (value & ~0x70) | (audio->input_selector << 4);
        ret = esp_codec_dev_write_reg(audio->codec_dev, pga_registers[i], value);
        if (ret != ESP_CODEC_DEV_OK) {
            return (esp_err_t)ret;
        }
    }

    int left = 0;
    int right = 0;
    int ret = esp_codec_dev_read_reg(audio->codec_dev, 0x72, &left);
    if (ret != ESP_CODEC_DEV_OK) {
        return (esp_err_t)ret;
    }
    ret = esp_codec_dev_read_reg(audio->codec_dev, 0x73, &right);
    if (ret != ESP_CODEC_DEV_OK) {
        return (esp_err_t)ret;
    }
    ESP_LOGI(TAG, "Input selector %u: PGA72=0x%02x PGA73=0x%02x",
             audio->input_selector,
             (unsigned)((uint8_t)left),
             (unsigned)((uint8_t)right));
    return ESP_OK;
}

static uint8_t input_gain_code(float gain_db)
{
    if (gain_db < 6.0f) return 1;
    if (gain_db < 9.0f) return 2;
    if (gain_db < 12.0f) return 3;
    if (gain_db < 15.0f) return 6;
    if (gain_db < 18.0f) return 7;
    if (gain_db < 21.0f) return 8;
    if (gain_db < 24.0f) return 9;
    if (gain_db < 27.0f) return 10;
    if (gain_db < 30.0f) return 11;
    if (gain_db < 33.0f) return 12;
    if (gain_db < 36.0f) return 13;
    return 14;
}

static void log_codec_diagnostics(esp_codec_dev_handle_t codec_dev)
{
    static const uint8_t registers[] = {
        0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
        0x20, 0x23, 0x24, 0x25, 0x2F, 0x31,
        0x40, 0x44, 0x4D,
        0x60, 0x61, 0x63, 0x64, 0x69, 0x6D, 0x72, 0x73,
        0xF0, 0xF1, 0xFD, 0xFE, 0xFF,
    };

    for (size_t offset = 0; offset < sizeof(registers); offset += 8) {
        char line[96];
        size_t used = 0;
        size_t count = sizeof(registers) - offset;
        if (count > 8) {
            count = 8;
        }
        for (size_t i = 0; i < count; i++) {
            int value = 0;
            int ret = esp_codec_dev_read_reg(codec_dev, registers[offset + i], &value);
            if (ret != ESP_CODEC_DEV_OK) {
                used += snprintf(line + used, sizeof(line) - used,
                                 "%02x=?? ", registers[offset + i]);
            } else {
                used += snprintf(line + used, sizeof(line) - used,
                                 "%02x=%02x ", registers[offset + i],
                                 (unsigned)((uint8_t)value));
            }
        }
        ESP_LOGI(TAG, "ES8389 regs: %s", line);
    }
}

static void keep_first_error(esp_err_t *first_error, int ret)
{
    if (*first_error == ESP_OK && ret != ESP_CODEC_DEV_OK) {
        *first_error = (esp_err_t)ret;
    }
}

static esp_err_t prepare_i2s_for_codec_open(p4_audio_handle_t audio)
{
    // esp_codec_dev reconfigures I2S by disabling both channels first. Start
    // them here so those transitions are valid instead of producing two
    // ESP_ERR_INVALID_STATE messages during the initial open.
    esp_err_t ret = i2s_channel_enable(audio->tx_channel);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = i2s_channel_enable(audio->rx_channel);
    if (ret != ESP_OK) {
        i2s_channel_disable(audio->tx_channel);
        return ret;
    }
    return ESP_OK;
}

/*
 * Speaker amplifier enable (SPK_EN), active high: a GPIO, or on the EPC-ESP32P4-070 a
 * PCA9535 line. The headset jack's detect switch keeps the amplifier off in
 * hardware while a plug is inserted.
 */
/* govori: counts DMA blocks the codec played as silence because nothing new was queued */
static volatile uint32_t s_prazni;
static bool prazen_cb(i2s_chan_handle_t h, i2s_event_data_t *e, void *x) { s_prazni = s_prazni + 1; return false; }
uint32_t p4_audio_prazni(void) { return s_prazni; }

static esp_err_t speaker_write(bool on)
{
#if P4_BOARD_SPEAKER_GPIO >= 0
    return gpio_set_level(P4_BOARD_SPEAKER_GPIO, on ? 1 : 0);
#else
    return p4_io_expander_set_output(P4_EXIO_SPK_EN, on);
#endif
}

esp_err_t p4_audio_del(p4_audio_handle_t audio)
{
    if (!audio) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t first_error = speaker_write(false);
#if P4_BOARD_SPEAKER_GPIO >= 0
    keep_first_error(&first_error, gpio_reset_pin(P4_BOARD_SPEAKER_GPIO));
#endif
    if (audio->opened) {
        keep_first_error(&first_error, esp_codec_dev_close(audio->codec_dev));
    }
    if (audio->codec_dev) {
        esp_codec_dev_delete(audio->codec_dev);
    }
    if (audio->codec_if) {
        keep_first_error(&first_error, audio_codec_delete_codec_if(audio->codec_if));
    }
    if (audio->ctrl_if) {
        keep_first_error(&first_error, audio_codec_delete_ctrl_if(audio->ctrl_if));
    }
    if (audio->data_if) {
        keep_first_error(&first_error, audio_codec_delete_data_if(audio->data_if));
    }
    if (audio->rx_channel) {
        esp_err_t ret = i2s_del_channel(audio->rx_channel);
        if (first_error == ESP_OK) {
            first_error = ret;
        }
    }
    if (audio->tx_channel) {
        esp_err_t ret = i2s_del_channel(audio->tx_channel);
        if (first_error == ESP_OK) {
            first_error = ret;
        }
    }

    free(audio);
    return first_error;
}

esp_err_t p4_audio_new(i2c_master_bus_handle_t i2c_bus,
                       p4_audio_handle_t *ret_audio)
{
    if (!i2c_bus || !ret_audio) {
        return ESP_ERR_INVALID_ARG;
    }
    *ret_audio = NULL;

    p4_audio_handle_t audio = calloc(1, sizeof(*audio));
    if (!audio) {
        return ESP_ERR_NO_MEM;
    }

    audio->input_selector = AUDIO_DEFAULT_INPUT_SELECTOR;

    // Keep SPK_EN driven low so the amplifier stays off until playback asks
    // for it.
    esp_err_t ret = speaker_write(false);
#if P4_BOARD_SPEAKER_GPIO >= 0
    const gpio_config_t spk_en_config = {
        .pin_bit_mask = 1ULL << P4_BOARD_SPEAKER_GPIO,
        .mode = GPIO_MODE_OUTPUT,
    };
    if (ret == ESP_OK) {
        ret = gpio_config(&spk_en_config);
    }
#endif
    if (ret != ESP_OK) {
        goto fail;
    }

    i2s_chan_config_t channel_config =
        I2S_CHANNEL_DEFAULT_CONFIG(AUDIO_I2S_PORT, I2S_ROLE_MASTER);
    // Send silence when no new PCM is queued instead of repeating the last
    // DMA buffer after playback ends.
    channel_config.auto_clear_after_cb = true;
    ret = i2s_new_channel(&channel_config,
                          &audio->tx_channel,
                          &audio->rx_channel);
    if (ret != ESP_OK) {
        goto fail;
    }

    const i2s_std_config_t std_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(P4_AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            P4_AUDIO_BITS_PER_SAMPLE, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = AUDIO_MCLK_GPIO,
            .bclk = AUDIO_BCLK_GPIO,
            .ws = AUDIO_LRCK_GPIO,
            .dout = AUDIO_DOUT_GPIO,
            .din = AUDIO_DIN_GPIO,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    ret = i2s_channel_init_std_mode(audio->tx_channel, &std_config);
    if (ret != ESP_OK) {
        goto fail;
    }
    ret = i2s_channel_register_event_callback(audio->tx_channel, &(i2s_event_callbacks_t){.on_send_q_ovf = prazen_cb}, NULL);
    if (ret != ESP_OK) {
        goto fail;
    }
    ret = i2s_channel_init_std_mode(audio->rx_channel, &std_config);
    if (ret != ESP_OK) {
        goto fail;
    }

    audio_codec_i2s_cfg_t i2s_config = {
        .port = AUDIO_I2S_PORT,
        .rx_handle = audio->rx_channel,
        .tx_handle = audio->tx_channel,
    };
    audio->data_if = audio_codec_new_i2s_data(&i2s_config);
    if (!audio->data_if) {
        ret = ESP_ERR_NO_MEM;
        goto fail;
    }

    audio_codec_i2c_cfg_t i2c_config = {
        .addr = ES8389_CODEC_DEFAULT_ADDR,
        .bus_handle = i2c_bus,
        .clock_speed_hz = AUDIO_I2C_CLOCK_HZ,
    };
    audio->ctrl_if = audio_codec_new_i2c_ctrl(&i2c_config);
    if (!audio->ctrl_if) {
        ret = ESP_FAIL;
        goto fail;
    }

    es8389_codec_cfg_t codec_config = {
        .ctrl_if = audio->ctrl_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH,
        .pa_pin = -1,
        .master_mode = false,
        .use_mclk = p4_audio_chas != 1,
        .digital_mic = false,
        .no_dac_ref = true,
        .mclk_div = 256,
    };
    audio->codec_if = es8389_codec_new(&codec_config);
    if (!audio->codec_if) {
        ret = ESP_FAIL;
        goto fail;
    }

    esp_codec_dev_cfg_t device_config = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN_OUT,
        .codec_if = audio->codec_if,
        .data_if = audio->data_if,
    };
    audio->codec_dev = esp_codec_dev_new(&device_config);
    if (!audio->codec_dev) {
        ret = ESP_ERR_NO_MEM;
        goto fail;
    }

    if (p4_audio_chas != 1) {
        ret = configure_es8389_external_mclk(audio->codec_dev);
        if (ret != ESP_OK) {
            goto fail;
        }
    }

    esp_codec_dev_sample_info_t sample_info = {
        .bits_per_sample = P4_AUDIO_BITS_PER_SAMPLE,
        .channel = P4_AUDIO_CHANNELS,
        .sample_rate = P4_AUDIO_SAMPLE_RATE,
        .mclk_multiple = 256,
    };
    ret = prepare_i2s_for_codec_open(audio);
    if (ret != ESP_OK) {
        goto fail;
    }
    ret = (esp_err_t)esp_codec_dev_open(audio->codec_dev, &sample_info);
    if (ret != ESP_OK) {
        goto fail;
    }
    audio->opened = true;

    esp_codec_dev_vol_curve_t volume_curve = {
        .vol_map = (esp_codec_dev_vol_map_t *)s_volume_map,
        .count = VOLUME_MAP_COUNT,
    };
    ret = (esp_err_t)esp_codec_dev_set_vol_curve(audio->codec_dev, &volume_curve);
    if (ret != ESP_OK) {
        goto fail;
    }
    ret = p4_audio_set_volume(audio, AUDIO_DEFAULT_VOLUME);
    if (ret != ESP_OK) {
        goto fail;
    }
    ret = apply_input_selector(audio);
    if (ret != ESP_OK) {
        goto fail;
    }
    ret = p4_audio_set_input_gain(audio, AUDIO_DEFAULT_INPUT_GAIN_DB);
    if (ret != ESP_OK) {
        goto fail;
    }
    log_codec_diagnostics(audio->codec_dev);

    *ret_audio = audio;
    return ESP_OK;

fail:
    p4_audio_del(audio);
    return ret;
}

esp_err_t p4_audio_write(p4_audio_handle_t audio, void *data, size_t size)
{
    if (!audio || !audio->opened || !data || size == 0 ||
        size > INT32_MAX || size % P4_AUDIO_FRAME_BYTES != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    return (esp_err_t)esp_codec_dev_write(audio->codec_dev, data, (int)size);
}

esp_err_t p4_audio_read(p4_audio_handle_t audio, void *data, size_t size)
{
    if (!audio || !audio->opened || !data || size == 0 ||
        size > INT32_MAX || size % P4_AUDIO_FRAME_BYTES != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    return (esp_err_t)esp_codec_dev_read(audio->codec_dev, data, (int)size);
}

/* govori: raw codec register access for diagnostics; v < 0 only reads */
int p4_audio_reg(p4_audio_handle_t audio, int r, int v)
{
    int o = -1;
    if (v >= 0) {
        esp_codec_dev_write_reg(audio->codec_dev, r, v);
    }
    return esp_codec_dev_read_reg(audio->codec_dev, r, &o) == ESP_CODEC_DEV_OK ? (o & 0xff) : -1;
}

float p4_audio_volume_to_db(int volume)
{
    if (volume <= s_volume_map[0].vol) {
        return s_volume_map[0].db_value;
    }
    for (size_t i = 1; i < VOLUME_MAP_COUNT; i++) {
        const esp_codec_dev_vol_map_t *low = &s_volume_map[i - 1];
        const esp_codec_dev_vol_map_t *high = &s_volume_map[i];
        if (volume <= high->vol) {
            return low->db_value + (high->db_value - low->db_value) *
                                       (float)(volume - low->vol) / (float)(high->vol - low->vol);
        }
    }
    return s_volume_map[VOLUME_MAP_COUNT - 1].db_value;
}

esp_err_t p4_audio_set_volume(p4_audio_handle_t audio, int volume)
{
    if (!audio || !audio->opened || volume < 0 || volume > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    return (esp_err_t)esp_codec_dev_set_out_vol(audio->codec_dev, volume);
}

esp_err_t p4_audio_set_speaker_enabled(p4_audio_handle_t audio,
                                       bool enabled)
{
    if (!audio || !audio->opened) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t ret = speaker_write(enabled);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Speaker amplifier%s %s", P4_BOARD_SPEAKERS > 1 ? "s" : "",
                 enabled ? "enabled" : "disabled");
    }
    return ret;
}

static esp_err_t set_channel_gain(p4_audio_handle_t audio, uint8_t reg, float gain_db)
{
    int value = 0;
    int ret = esp_codec_dev_read_reg(audio->codec_dev, reg, &value);
    if (ret != ESP_CODEC_DEV_OK) {
        return (esp_err_t)ret;
    }
    value = (value & 0xF0) | input_gain_code(gain_db);
    return (esp_err_t)esp_codec_dev_write_reg(audio->codec_dev, reg, value);
}

esp_err_t p4_audio_set_input_gain(p4_audio_handle_t audio, float gain_db)
{
    esp_err_t ret = p4_audio_set_input_channel_gain(audio, 0, gain_db);
    if (ret == ESP_OK) {
        ret = p4_audio_set_input_channel_gain(audio, 1, gain_db);
    }
    return ret;
}

esp_err_t p4_audio_set_input_channel_gain(p4_audio_handle_t audio, unsigned channel,
                                          float gain_db)
{
    if (!audio || !audio->opened || channel >= P4_AUDIO_CHANNELS || gain_db < 0.0f ||
        gain_db > 36.5f) {
        return ESP_ERR_INVALID_ARG;
    }
    // Registers 0x72 and 0x73 are the ADC channel 0 (MIC1) and 1 (MIC2) PGAs.
    return set_channel_gain(audio, channel == 0 ? 0x72 : 0x73, gain_db);
}

esp_err_t p4_audio_set_input_route(p4_audio_handle_t audio, p4_audio_input_route_t route)
{
    if (!audio || !audio->opened) {
        return ESP_ERR_INVALID_ARG;
    }
    switch (route) {
    case P4_AUDIO_INPUT_DIFFERENTIAL:
        audio->input_selector = 1;
        break;
    case P4_AUDIO_INPUT_SINGLE_ENDED_PRIMARY:
        audio->input_selector = 5;
        break;
    case P4_AUDIO_INPUT_SINGLE_ENDED_ALTERNATE:
        audio->input_selector = 6;
        break;
    default:
        return ESP_ERR_INVALID_ARG;
    }
    return apply_input_selector(audio);
}

esp_err_t p4_audio_set_adc_dac_loopback(p4_audio_handle_t audio, bool enabled)
{
    if (!audio || !audio->opened) {
        return ESP_ERR_INVALID_ARG;
    }
    int value = 0;
    int ret = esp_codec_dev_read_reg(audio->codec_dev, 0x31, &value);
    if (ret != ESP_CODEC_DEV_OK) {
        return (esp_err_t)ret;
    }
    value = enabled ? (value | 0xC0) : (value & ~0xC0);
    ret = esp_codec_dev_write_reg(audio->codec_dev, 0x31, value);
    if (ret == ESP_CODEC_DEV_OK) {
        ESP_LOGI(TAG, "Internal DAC-to-ADC loopback %s (REG31=0x%02x)",
                 enabled ? "enabled" : "disabled", (unsigned)((uint8_t)value));
    }
    return (esp_err_t)ret;
}
