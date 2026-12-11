# ESP32-S3-MOD-BV01-IPS280-LVGL

OLIGHKER BV01 with a 2.8-inch non-touch IPS panel. The board uses an ESP32-S3-N16R8 with 16 MB of flash and 8 MB of octal PSRAM. The ST7789 display uses RGB565 in a 320 × 240 landscape layout.

[Download the full IPS280 firmware image](https://github.com/Leo3954/esp32-lvgl-firmware/releases/download/ips280-v1.0.0-rc1/ESP32-S3-MOD-BV01-IPS280-LVGL_0x0.bin) · [Release files and checksums](https://github.com/Leo3954/esp32-lvgl-firmware/releases/tag/ips280-v1.0.0-rc1)

| Peripheral | Signals and ESP32-S3 GPIOs |
| --- | --- |
| IPS (SPI3) | SCK 12, SDI 11, CS 17, DC 21, RST 38, BLK 47 |
| TF card (SPI2) | SCK 40, MOSI 9, MISO 13, CS 14 |
| MAX98357A (I²S output) | BCLK 15, LRCLK 16, DIN 7 |
| ICS-43434 (I²S input) | SCK 5, WS 4, SD 6 |
| Buttons | BOOT 0, VOL+ 10, VOL− 39, active low |
| LEDs | Blue LED 18, WS2812B 48 |
| Battery and charging | Battery-divider ADC 2, CHG# 1, PGOOD# 8 |
| Native USB | D− 19, D+ 20 |

The display setup is in [board.c](board/board.c). Buttons, power, TF card, and audio use the [shared BV01 board code](../bv01_common/). See the [IPS280 user guide](../../../README.md#ips280-user-guide) for app controls.
