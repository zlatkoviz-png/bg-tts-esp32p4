# p4_audio

[English](README.md) | 中文

音频编解码芯片（Everest ES8389），带喇叭功放、耳机插座和麦克风：写 PCM 数据就播放，读 PCM 数据
就录音。格式为 48 kHz、16 位、立体声。播放 WAV 和录音到内存请看 `p4_audio_player` 和
`p4_audio_recorder`。

## 硬件

所有板子：

| 项目 | 值 |
| --- | --- |
| 编解码芯片 | ES8389，I2C0（SDA GPIO7，SCL GPIO8），地址 0x10 |
| I2S | MCLK GPIO13，SCLK GPIO12，LRCK GPIO10，DSDIN（送往芯片）GPIO9，ASDOUT（来自芯片）GPIO11 |
| 3.5 mm 插座 | 耳麦：立体声耳机 + 麦克风（ADC 通道 1，右声道） |

插入耳机时硬件会关掉喇叭；软件读不到插座开关的状态。

### EPC-ESP32P4-050（5 寸）

| 项目 | 值 | 宏 |
| --- | --- | --- |
| 喇叭功放使能 | GPIO53 | `P4_BOARD_SPEAKER_GPIO` |
| 喇叭 | 1 个，左声道 | `P4_BOARD_SPEAKERS` |
| 板载麦克风输入 | 没有 | `P4_BOARD_HAS_MIC1` |

### EPC-ESP32P4-070（7 寸）

| 项目 | 值 | 宏 |
| --- | --- | --- |
| 喇叭功放使能 | PCA9535 IO 扩展芯片 P12 | `P4_EXIO_SPK_EN` |
| 喇叭 | 1 个，左声道 | `P4_BOARD_SPEAKERS` |
| 板载麦克风输入 | 没有 | `P4_BOARD_HAS_MIC1` |

先调用 `p4_io_expander_init()`，再调用 `p4_audio_new()`。

### AIO-ESP32P4-101（10.1 寸）

| 项目 | 值 | 宏 |
| --- | --- | --- |
| 喇叭功放使能 | GPIO53 | `P4_BOARD_SPEAKER_GPIO` |
| 喇叭 | 2 个，左右声道 | `P4_BOARD_SPEAKERS` |
| 板载麦克风输入 | MIC1，ADC 通道 0（左声道） | `P4_BOARD_HAS_MIC1` |

## API

| 函数 | 作用 |
| --- | --- |
| `p4_audio_new(bus, &audio)` | 启动编解码芯片和 I2S（功放关闭） |
| `p4_audio_write(audio, pcm, bytes)` | 播放交错的立体声 16 位采样 |
| `p4_audio_read(audio, pcm, bytes)` | 录制交错的立体声 16 位采样 |
| `p4_audio_set_volume(audio, 0..100)` | 输出音量（默认 80） |
| `p4_audio_set_speaker_enabled(audio, on)` | 打开/关闭喇叭功放 |
| `p4_audio_set_input_gain(audio, dB)` | 麦克风增益 0-36.5 dB（默认 12.5） |
| `p4_audio_set_input_channel_gain(audio, ch, dB)` | 单个通道的增益（0 = MIC1，1 = 耳麦） |
| `p4_audio_del(audio)` | 释放所有资源 |

## 示例

`CMakeLists.txt`：`REQUIRES p4_audio`。`sdkconfig.defaults`：`CONFIG_CODEC_ES8389_SUPPORT=y`。

```c
#include <math.h>
#include "driver/i2c_master.h"
#include "p4_audio.h"

// 应用程序里只需创建一次 I2C 总线，再传给所有用到它的组件。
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
vTaskDelay(pdMS_TO_TICKS(20));  // 等功放稳定

// 播放 1 秒 1 kHz 的正弦波，每次写 10 ms。
static int16_t pcm[480 * 2];  // 480 帧 x（左，右）
for (int block = 0; block < 100; block++) {
    for (int i = 0; i < 480; i++) {
        int16_t v = (int16_t)(8000 * sinf(2 * M_PI * 1000 * (block * 480 + i) / 48000.0f));
        pcm[2 * i] = pcm[2 * i + 1] = v;
    }
    ESP_ERROR_CHECK(p4_audio_write(audio, pcm, sizeof(pcm)));
}

ESP_ERROR_CHECK(p4_audio_set_speaker_enabled(audio, false));
```

## 注意

- **功放只在出声时打开。** `p4_audio_new()` 启动时功放是关的。功放一直开着会把编解码芯片的底噪放大成"嘶嘶"声，
  所以建议播放前打开、等 20 ms 让它稳定，播完再关。插着耳机时硬件会把功放关掉，软件读不到耳机插座的状态。
- **音量曲线。** 0 是静音；1-80 线性对应 -50 到 -10 dB（每步 0.5 dB）；80-100 从 -10 dB 升到芯片最大的 +32 dB。
  超过约 85（0 dB）之后 DAC 是在做数字放大，满幅的音频会削波失真。`p4_audio_volume_to_db()` 可以查某个音量对应多少 dB。
- **麦克风增益**按 ES8389 的档位取整，大约每 3 dB 一档（0-36.5 dB）。耳麦麦克风在右声道（ADC 通道 1），
  10.1 寸的板载麦克风输入在左声道（ADC 通道 0）。
- `p4_audio_write()` 可能会在缓冲区里直接做软件音量处理，所以要传可写的缓冲区，不能是 `const` 数据
  （`p4_audio_player` 就是先把数据拷到一块缓冲区里再写）。
- 播放结束后 I2S 会自动输出静音，不会重复最后一块数据。
- 编解码芯片打开后，约 13 KB 内部 RAM（I2S DMA 缓冲和驱动句柄）会一直占用，直到 `p4_audio_del()`。
