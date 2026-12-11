# ESP32-S3-MOD-BV01-OLED242-LVGL

OLIGHKER BV01 with a 2.42-inch monochrome OLED. The board uses an ESP32-S3-N16R8 with 16 MB of flash and 8 MB of octal PSRAM.

[Download the full OLED242 firmware image](https://github.com/Leo3954/esp32-lvgl-firmware/releases/download/oled242-v1.0.0-rc1/ESP32-S3-MOD-BV01-OLED242-LVGL_0x0.bin) · [Release files and checksums](https://github.com/Leo3954/esp32-lvgl-firmware/releases/tag/oled242-v1.0.0-rc1)

| Peripheral | Signals and ESP32-S3 GPIOs |
| --- | --- |
| SSD1309 OLED | I²C0, SDA 41, SCL 42, 7-bit address 0x3C, 128 × 64 |
| TF card (SPI2) | SCK 40, MOSI 9, MISO 13, CS 14 |
| MAX98357A | BCLK 15, LRCLK 16, DIN 7 |
| ICS-43434 | SCK 5, WS 4, SD 6 |
| Buttons | BOOT 0, VOL+ 10, VOL− 39 |
| LEDs | WS2812B 48, onboard LED 18 |
| Battery and charging | CHG# 1, PGOOD# 8, battery-divider ADC 2 |
| Native USB | D− 19, D+ 20 |

Both display axes are mirrored. The display uses an SSD1306-compatible driver and an LVGL monochrome framebuffer. The initialization was checked against `main/boards/olighker/esp32-s3-oled-2.42-xz/` and the XiaoZhi reference board files `main/boards/olighker/common/xz_board.cc` and `xz_pins.h`. GPIO, audio, TF card, and power handling are shared with IPS280.

## Controls

- The device starts on the clock. Briefly press `BOOT` to open the app list, use the volume keys to select an app, and briefly press `BOOT` to open it. Hold `BOOT` to go back.
- **Clock** shows a round analog face with the time and date alongside it. Briefly press `BOOT` to set the clock manually and use the volume keys to adjust the values. Saving or holding `BOOT` to cancel returns to the clock face.
- With **Display → Screen off** set to **Never**, the analog clock appears after two minutes of inactivity. Press any key to return to the previous page.
- While charging, the clock, app list, and **Battery** page show an animated battery icon. The percentage continues to show estimated charge.
- **Music** plays MP3 and 16-bit PCM WAV files from the root of the TF card. It supports scrolling filenames, four playback modes, and a waveform display. Adjust volume with the volume keys during playback and briefly press `BOOT` to stop.
- **Recorder** can create, save, play, and delete recordings. Holding `BOOT` to go back finishes and saves an active recording first.
- **Alarm** stores up to five alarms. Choose once, daily, weekdays, or weekends, and enable, disable, or delete each alarm. When an alarm sounds, press `VOL+` to snooze for five minutes or `BOOT` to stop it.
- **Wi-Fi** can start a hotspot for phone setup. It displays the network name, password, and page address. The device reconnects to saved networks and can store up to five. Time zone can be set separately, and the clock supports network synchronization and manual setting.
- **Weather** shows current conditions and a three-day forecast including today. It updates automatically when online. Use the volume keys to browse days, and briefly press `BOOT` to choose a city or refresh manually. The selected city is saved.
- **WS2812B** controls GPIO48. Use the volume keys to select off, red, green, blue, white, or breathing mode. Briefly press `BOOT` to apply. Applying the active effect again turns the light off. The effect continues when you leave the page and turns off during low-battery shutdown.
- **Display** adjusts OLED brightness and screen timeout. The board uses the shared BV01 low-battery shutdown and USB wake-up behavior.
- **Device** shows the firmware, LVGL, and ESP-IDF versions, plus the build identifier and date. Use the volume keys to switch pages.

## Build and flash

With ESP-IDF 6.1 activated, run these commands in PowerShell from the repository root.

```powershell
$oled = Join-Path (Get-Location) 'build-oled242'
idf.py -B $oled "-DSDKCONFIG=$oled/sdkconfig" -DFIRMWARE_BOARD=ESP32-S3-MOD-BV01-OLED242-LVGL build
Set-Location $oled
python -m esptool --chip esp32s3 merge-bin --format raw --target-offset 0x0 --output ESP32-S3-MOD-BV01-OLED242-LVGL_0x0.bin '@flash_args'
```

Flash the full `_0x0.bin` image at `0x0` for first-time setup or when migrating from XiaoZhi firmware. It overwrites partitions and saved settings in that range. A device that already uses this project's 3 MiB factory application partition can use the application-only `.bin` at `0x10000` to preserve NVS settings.

## Source layout

| Path | Purpose |
| --- | --- |
| [Board profile](board) | SSD1309 initialization, display settings, and brightness control |
| [Shared BV01 board code](../bv01_common) | Buttons, TF card, audio, charging detection, and RGB driver |
| [OLED242 application](../../../apps/oled/desktop) | Monochrome desktop, analog clock, weather, lighting, and fonts |
| [Shared services](../../../components) | Media, networking, settings, alarms, power, and weather |

The build identifier in **Device** distinguishes different builds of the same firmware version. [XiaoZhi font version and license](../../../THIRD_PARTY_NOTICES.md)
