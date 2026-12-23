# Български глас за ESP32-P4 / Bulgarian speech on ESP32-P4

Чете български текст на глас изцяло в микроконтролера: без интернет, без облак, без компютър.
Готово за индустриалния дисплей [Chipsee AIO-ESP32P4-101](https://www.innosmart.bg/catalog/product/by-id/AIO-ESP32P4-101).

*Reads Bulgarian text aloud entirely on the microcontroller: no internet, no cloud, no PC. Ready to run on the Chipsee
AIO-ESP32P4-101 industrial display. English notes are at the end.*

| Мерено на AIO-ESP32P4-101 (ESP32-P4, 400 MHz) | |
|---|---|
| Глас | 559 хил. параметъра, 2,2 MB, мъжки, 22 050 Hz |
| Таблици за четене | 1,9 MB |
| Модел за ударенията | 243 хил. параметъра, 0,27 MB; около 5 ms за дума от 8 букви |
| Скорост | 1 s говор се смята за 0,55 s; звукът тръгва 0,43 s след заявката, при дълго изречение 0,53 s |
| Работна памет за гласа | около 115 KB вътрешна; теглата и таблиците стоят в PSRAM |

Дава се такъв, какъвто е, без гаранция. Това е демонстрация, не сертифициран продукт: не разчитайте само на гласа за
съобщения, от които зависи безопасността на хора.

## Бърза проба, без сглобяване

⚠️ Записът изтрива фабричната програма. Първо си направете копие:

```
pip install esptool
esptool --chip esp32p4 -p /dev/ttyACM0 read-flash 0 0x2000000 fabrichna.bin
```

Изтеглете `govori-aio-esp32p4-101.bin` от Releases и го запишете:

```
esptool --chip esp32p4 -p /dev/ttyACM0 -b 921600 write-flash 0 govori-aio-esp32p4-101.bin
```

Дисплеят се захранва отделно (9–32 V); USB-C е за записа. На екрана се избира Wi-Fi мрежа, после се показва адресът на
страницата: `http://govori.local`. Връщане: `esptool ... write-flash 0 fabrichna.bin`.

Готовият файл е без ключ за обновяване, затова отказва всяко обновяване по мрежата. За него сглобете със свой ключ (долу).

## Сглобяване

Нужен е [ESP-IDF 6.1.1](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32p4/get-started/).

```
. $IDF_PATH/export.sh
cd ustroistvo
python obnovi.py kluch            # по желание: ваш ключ за обновяване по мрежата (остава само при вас)
idf.py set-target esp32p4
idf.py -p /dev/ttyACM0 flash monitor
```

`idf.py flash` записва програмата, гласа и таблиците (`ustroistvo/danni/`). Следващите версии може да се качват по мрежата:

```
python obnovi.py programa build/govori.bin 1.1 govori.local
```

Приемат се само файлове, подписани с вашия ключ. Ако новата програма не тръгне, дисплеят сам се връща към старата.

## Как се пише текстът

- UTF-8. Числа, дати, часове, проценти и мерни единици се изговарят с думи: `21,5 °C`, `14:35`, `23.12.2026 г.`, `12,4 кВт`.
- Ударението се поставя само, но понякога бърка: в обикновен текст в под 1 от 100 думи, а при непознати думи и имена в около 1 от 20. Страницата показва как ще бъде прочетен текстът; ако ударението е грешно, сложете `^` след правилната гласна: `вълна^`, `въ^лна`.
- Английски думи не се четат правилно; изпишете ги на български.

## От мрежата

| Заявка | Действие |
|---|---|
| `POST /api/kazhi` с текст | изрича го от говорителя |
| `POST /api/spri` | спира |
| `POST /api/sila?v=0..100` | сила на звука |
| `POST /api/zavyrti?v=0` или `1` | картината е права или обърната на 180°; помни се |
| `POST /api/zvuk` с текст | връща звука: 16 бита, моно, 22 050 Hz, без заглавие |
| `POST /api/prochit` с текст | как ще бъде прочетен |
| `GET /api/sast` | състояние |

```
curl --data-binary "Внимание! Вратата на шкаф номер 7 е отворена." http://govori.local/api/kazhi
```

⚠️ Страницата и заявките нямат парола. Само за вътрешна мрежа, никога отворени към интернет.

## Във ваша програма

`ustroistvo/main/govori.h` описва всичко. За говор стигат `glas.c`, папката `chip/` и `components/p4_audio`:

```c
glas_start(i2c_bus);                                   /* зарежда гласа и пуска кодека */
glas_kazhi("Операцията приключи.", strlen("Операцията приключи."));   /* връща се веднага */
glas_spri();
```

Примерните бутони са в началото на `ustroistvo/main/ekran.c`.

## Друга платка с ESP32-P4

Ядрото в `chip/` е обикновен C и не зависи от платката. За друг хардуер се сменят `components/p4_*`: кодек, екран, мрежа.
Нужни са около 6 MB PSRAM и 115 KB вътрешна памет. На други чипове не е пробвано.

## Поправка на звука при Chipsee

Ако ползвате кода на Chipsee за AIO-ESP32P4-101 (`p4_audio.c`, версията от 13.11.2026) и говорът звучи неясно, вижте
`p4_audio_chas` в `ustroistvo/components/p4_audio/p4_audio.c`. Там регистър `0x02 = 0x40` кара кодека ES8389 да ползва SCLK
(1,536 MHz), а делителите са за 12,288 MHz. Тук се ползва редът на `esp_codec_dev` за SCLK. Освен това сила 100 при тях е
+32 dB и реже звука; тук 100 е 0 dB, а силата идва от ограничителя `chip/sila.h`.

## Проби на компютър

Командите за компилиране са в началото на файловете: `chip/konv_test.c`, `chip/sila_test.c`, `chip/ton_test.c`,
`ustroistvo/proba_pc/proba_glas.c` (цялото говорене, без устройство).

## Лиценз

Нашият код, гласът, моделът за ударенията и таблиците са с лиценз MIT (`LICENSE`): ползвайте ги свободно, включително в продукти. Лицензите на всички части са в `LICENSES/`.

---

## In English

**Try it:** back up the factory firmware (`esptool read-flash 0 0x2000000 factory.bin`), then write
`govori-aio-esp32p4-101.bin` from Releases at offset 0. Pick a Wi-Fi network on the screen and open `http://govori.local`.

**Build:** ESP-IDF 6.1.1, `cd ustroistvo`, `idf.py set-target esp32p4`, `idf.py flash monitor`. Run `python obnovi.py kluch`
first if you want signed over-the-air updates with your own key; without a key every network update is refused.

**Speak from your code:** `glas_start(i2c_bus)`, then `glas_kazhi(text, length)`; from the network, `POST /api/kazhi`.
Put `^` after a vowel to force the stress: `вълна^`.

**Stress:** placed automatically by a small model (0.27 MB). It is wrong in fewer than 1 in 100 words of ordinary text and in about
1 in 20 unfamiliar words and names.

**Limits:** Bulgarian only, one male voice, provided as is, no warranty. The web page has no password: local network only.

**Chipsee audio fix:** the vendor's ES8389 setup selects SCLK (1.536 MHz) but uses the dividers for 12.288 MHz, which makes
speech muffled. See `p4_audio_chas` in `components/p4_audio/p4_audio.c`.
