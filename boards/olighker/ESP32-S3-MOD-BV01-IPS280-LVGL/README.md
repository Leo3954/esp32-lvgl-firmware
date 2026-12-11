# ESP32-S3-MOD-BV01-IPS280-LVGL

OLIGHKER 2.8 英寸无触摸 IPS 板型。主控为 ESP32-S3-N16R8，16 MB Flash，8 MB 八线 PSRAM。ST7789 使用 RGB565，固件显示方向为 320×240 横屏。

| 外设 | 信号与 ESP32-S3 GPIO |
| --- | --- |
| IPS（SPI3） | SCK 12、SDI 11、CS 17、DC 21、RST 38、BLK 47 |
| TF 卡（SPI2） | SCK 40、MOSI 9、MISO 13、CS 14 |
| MAX98357A（I²S 输出） | BCLK 15、LRCLK 16、DIN 7 |
| ICS-43434（I²S 输入） | SCK 5、WS 4、SD 6 |
| 按键 | BOOT 0、VOL+ 10、VOL− 39，低电平有效 |
| 指示灯 | 蓝色 LED 18、WS2812B 48 |
| 电池和充电 | 电压分压 ADC 2、CHG# 1、PGOOD# 8 |
| 原生 USB | D− 19、D+ 20 |

显示见 [board.c](board/board.c)。按键、电源、TF 卡和音频使用 [BV01 共用板级源码](../bv01_common/)。
