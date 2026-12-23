#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    P4_AUDIO_INPUT_DIFFERENTIAL,           /* MIC1P/N and MIC2P/N (default) */
    P4_AUDIO_INPUT_SINGLE_ENDED_PRIMARY,
    P4_AUDIO_INPUT_SINGLE_ENDED_ALTERNATE,
} p4_audio_input_route_t;

#define P4_AUDIO_SAMPLE_RATE     48000
#define P4_AUDIO_CHANNELS        2
#define P4_AUDIO_BITS_PER_SAMPLE 16
#define P4_AUDIO_FRAME_BYTES     4

typedef struct p4_audio *p4_audio_handle_t;

/**
 * @brief Initialize the board I2S bus and the ES8389 playback/record paths.
 *
 * The caller owns the I2C bus. The audio component only attaches the ES8389
 * device (0x20 in esp_codec_dev's 8-bit notation, 0x10 as a 7-bit address)
 * and does not delete the bus. The speaker enable line comes from p4_board.h
 * (on the EPC-ESP32P4-070 it is a PCA9535 line: call p4_io_expander_init() first).
 */
esp_err_t p4_audio_new(i2c_master_bus_handle_t i2c_bus,
                       p4_audio_handle_t *ret_audio);

/**
 * @brief Write interleaved signed 16-bit stereo PCM samples.
 *
 * The buffer must remain writable because esp_codec_dev may apply software
 * volume processing in place.
 */
esp_err_t p4_audio_write(p4_audio_handle_t audio, void *data, size_t size);
uint32_t p4_audio_prazni(void);
extern int p4_audio_chas;
int p4_audio_reg(p4_audio_handle_t audio, int r, int v);

/**
 * @brief Read interleaved signed 16-bit stereo PCM samples.
 */
esp_err_t p4_audio_read(p4_audio_handle_t audio, void *data, size_t size);

/**
 * @brief Set output volume in the range 0 to 100.
 *
 * 0 mutes; 1-80 is -50 dB to -10 dB; 80-100 rises to +32 dB. Above about
 * 85 (0 dB) the DAC amplifies digitally and full-scale audio clips.
 */
esp_err_t p4_audio_set_volume(p4_audio_handle_t audio, int volume);

/**
 * @brief DAC level in dB for a volume of 0 to 100, from the curve above.
 *
 * The codec rounds it to its 0.5 dB steps; volume 0 mutes instead.
 */
float p4_audio_volume_to_db(int volume);

/**
 * @brief Enable or disable the board speaker amplifier(s).
 *
 * EPC-ESP32P4-050 and EPC-ESP32P4-070: one PAM8302 fed from the left channel. AIO-ESP32P4-101: two
 * amplifiers. The headset jack's detect switch keeps the amplifier off in
 * hardware while a plug is inserted.
 */
esp_err_t p4_audio_set_speaker_enabled(p4_audio_handle_t audio,
                                       bool enabled);

/**
 * @brief Set both microphone PGA gains in dB (0 to 36.5).
 *
 * The headset microphone is captured on ADC channel 1 (the right channel).
 * The AIO-ESP32P4-101's second microphone input (MIC1) is ADC channel 0.
 */
esp_err_t p4_audio_set_input_gain(p4_audio_handle_t audio, float gain_db);

/** @brief Set one ADC channel's PGA gain (0 = MIC1, 1 = MIC2/headset). */
esp_err_t p4_audio_set_input_channel_gain(p4_audio_handle_t audio, unsigned channel,
                                          float gain_db);

/** @brief Select the ES8389 analog input route. */
esp_err_t p4_audio_set_input_route(p4_audio_handle_t audio, p4_audio_input_route_t route);

/** @brief Route the DAC channels into the ADC channels, for diagnosis. */
esp_err_t p4_audio_set_adc_dac_loopback(p4_audio_handle_t audio, bool enabled);

/**
 * @brief Stop the codec and release all resources owned by the component.
 */
esp_err_t p4_audio_del(p4_audio_handle_t audio);

#ifdef __cplusplus
}
#endif
