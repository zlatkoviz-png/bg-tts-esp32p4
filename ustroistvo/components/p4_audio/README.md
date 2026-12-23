# p4_audio

English | [中文](README_CN.md)

The audio codec (Everest ES8389) with speaker amplifier, headset jack and
microphone: write PCM to play, read PCM to record. Format 48 kHz, 16-bit,
stereo. For WAV playback and recording to memory see `p4_audio_player` and
`p4_audio_recorder`.

## Hardware

All boards:

| Item | Value |
| --- | --- |
| Codec | ES8389, I2C0 (SDA GPIO7, SCL GPIO8), address 0x10 |
| I2S | MCLK GPIO13, SCLK GPIO12, LRCK GPIO10, DSDIN (to codec) GPIO9, ASDOUT (from codec) GPIO11 |
| 3.5 mm jack | Headset: stereo headphones + microphone (ADC channel 1, right) |

Inserting a plug mutes the speaker in hardware; software cannot read the
jack switch.

### EPC-ESP32P4-050 (5")

| Item | Value | Macro |
| --- | --- | --- |
| Speaker amplifier enable | GPIO53 | `P4_BOARD_SPEAKER_GPIO` |
| Speakers | 1, left channel | `P4_BOARD_SPEAKERS` |
| Onboard microphone input | none | `P4_BOARD_HAS_MIC1` |

### EPC-ESP32P4-070 (7")

| Item | Value | Macro |
| --- | --- | --- |
| Speaker amplifier enable | PCA9535 I/O expander, P12 | `P4_EXIO_SPK_EN` |
| Speakers | 1, left channel | `P4_BOARD_SPEAKERS` |
| Onboard microphone input | none | `P4_BOARD_HAS_MIC1` |

Call `p4_io_expander_init()` before `p4_audio_new()`.

### AIO-ESP32P4-101 (10.1")

| Item | Value | Macro |
| --- | --- | --- |
| Speaker amplifier enable | GPIO53 | `P4_BOARD_SPEAKER_GPIO` |
| Speakers | 2, left and right | `P4_BOARD_SPEAKERS` |
| Onboard microphone input | MIC1, ADC channel 0 (left) | `P4_BOARD_HAS_MIC1` |

## API

| Function | Purpose |
| --- | --- |
| `p4_audio_new(bus, &audio)` | Start the codec and I2S (amplifier off) |
| `p4_audio_write(audio, pcm, bytes)` | Play interleaved stereo 16-bit samples |
| `p4_audio_read(audio, pcm, bytes)` | Record interleaved stereo 16-bit samples |
| `p4_audio_set_volume(audio, 0..100)` | Output volume (default 80) |
| `p4_audio_set_speaker_enabled(audio, on)` | Speaker amplifier on/off |
| `p4_audio_set_input_gain(audio, dB)` | Microphone gain 0-36.5 dB (default 12.5) |
| `p4_audio_set_input_channel_gain(audio, ch, dB)` | Gain of one channel (0 = MIC1, 1 = headset) |
| `p4_audio_del(audio)` | Release everything |

## Example

`CMakeLists.txt`: `REQUIRES p4_audio`. `sdkconfig.defaults`:
`CONFIG_CODEC_ES8389_SUPPORT=y`.

```c
#include <math.h>
#include "driver/i2c_master.h"
#include "p4_audio.h"

// Create the I2C bus once in your application and pass it to every component.
const i2c_master_bus_config_t bus_config = {
    .i2c_port = I2C_NUM_0,
    .sda_io_num = GPIO_NUM_7,
    .scl_io_num = GPIO_NUM_8,
    .clk_source = I2C_CLK_SRC_DEFAULT,
    .glitch_ignore_cnt = 7,
    .flags.enable_internal_pullup = true,
};
i2c_master_bus_handle_t bus;
ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));

p4_audio_handle_t audio;
ESP_ERROR_CHECK(p4_audio_new(bus, &audio));
ESP_ERROR_CHECK(p4_audio_set_speaker_enabled(audio, true));
vTaskDelay(pdMS_TO_TICKS(20));  // let the amplifier settle

// 1 s of a 1 kHz tone, 10 ms per write.
static int16_t pcm[480 * 2];  // 480 frames x (left, right)
for (int block = 0; block < 100; block++) {
    for (int i = 0; i < 480; i++) {
        int16_t v = (int16_t)(8000 * sinf(2 * M_PI * 1000 * (block * 480 + i) / 48000.0f));
        pcm[2 * i] = pcm[2 * i + 1] = v;
    }
    ESP_ERROR_CHECK(p4_audio_write(audio, pcm, sizeof(pcm)));
}

ESP_ERROR_CHECK(p4_audio_set_speaker_enabled(audio, false));
```

## Notes

- **Amplifier only while sound plays.** It is off after `p4_audio_new()`.
  Left on, it makes the codec's noise floor audible as a hiss: switch it on,
  wait 20 ms, play, switch it off. A headphone plug mutes it in hardware;
  software cannot read the jack switch.
- **Volume curve.** 0 mutes; 1-80 is -50 to -10 dB (0.5 dB steps); 80-100
  rises to the codec's maximum, +32 dB. Above about 85 (0 dB) the DAC
  amplifies digitally and full-scale audio clips. `p4_audio_volume_to_db()`
  gives the level for a volume.
- **Microphone gain** is rounded to the ES8389 steps, about 3 dB apart
  (0-36.5 dB). The headset microphone is the right channel (ADC 1), the
  10.1" onboard microphone input the left (ADC 0).
- `p4_audio_write()` may apply software volume in place: pass a writable
  buffer, not `const` data (`p4_audio_player` copies into a buffer first).
- After playback the I2S sends silence instead of repeating the last block.
- Opening the codec keeps about 13 KB of internal RAM allocated (I2S DMA
  buffers, driver handles) until `p4_audio_del()`.
