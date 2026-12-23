# Чужди части и лицензи / Third-party notices

| Част / Part | Откъде / Origin | Лиценз / License |
|---|---|---|
| `chip/src/` | [sanoTTS-jp](https://github.com/ayutaz/sanoTTS-jp), © 2026 ayutaz, с наши промени / modified | MIT, `sanoTTS-jp.txt` |
| правилата за четене в `chip/tekst/` / reading rules | [bgmtts3](https://huggingface.co/monydochev/bgmtts3), © 2026 Mony Dochev, пренаписани на C / ported to C | MIT, `bgmtts3.txt` |
| числата, съкращенията и чуждите думи в `ustroistvo/danni/tablici.bin` / numbers, acronyms and foreign words | [bgmtts3](https://huggingface.co/monydochev/bgmtts3), © 2026 Mony Dochev | MIT, `bgmtts3.txt` |
| `ustroistvo/components/` | Chipsee ESP32-P4 unified BSP; променени / modified: `p4_audio/p4_audio.c`, `p4_audio/include/p4_audio.h`, `p4_lvgl/p4_lvgl.c` (местата са отбелязани с „govori:“) | Apache 2.0, `chipsee-bsp.txt` |
| `ustroistvo/main/shrift.ttf` | DejaVu Sans | `dejavu.txt` |

Към готовия файл в Releases има `THIRD_PARTY.txt` с лицензите на всичко, което е вътре.
*The ready image in Releases comes with `THIRD_PARTY.txt`, the licenses of everything inside it.*

При сглобяване ESP-IDF изтегля и библиотеки от Espressif и LVGL с техните лицензи (`ustroistvo/dependencies.lock`).
*The build also downloads Espressif and LVGL components under their own licenses.*
