# esp32-lvgl-firmware

Multi-board ESP32 firmware based on ESP-IDF and LVGL. Board configurations live in `boards/<brand>/<board>/`. The boards share media, networking, settings, and power services.

## Supported boards and firmware

| Board | Display | Firmware |
| --- | --- | --- |
| [OLIGHKER ESP32-S3-MOD-BV01-IPS280-LVGL](boards/olighker/ESP32-S3-MOD-BV01-IPS280-LVGL/README.md) | 2.8-inch ST7789 IPS, 320 × 240, no touch | [Download full image](https://github.com/Leo3954/esp32-lvgl-firmware/releases/download/ips280-v1.0.0-rc1/ESP32-S3-MOD-BV01-IPS280-LVGL_0x0.bin) · [Release files](https://github.com/Leo3954/esp32-lvgl-firmware/releases/tag/ips280-v1.0.0-rc1) |
| [OLIGHKER ESP32-S3-MOD-BV01-OLED242-LVGL](boards/olighker/ESP32-S3-MOD-BV01-OLED242-LVGL/README.md) | 2.42-inch SSD1309 OLED, 128 × 64, no touch | [Download full image](https://github.com/Leo3954/esp32-lvgl-firmware/releases/download/oled242-v1.0.0-rc1/ESP32-S3-MOD-BV01-OLED242-LVGL_0x0.bin) · [Release files](https://github.com/Leo3954/esp32-lvgl-firmware/releases/tag/oled242-v1.0.0-rc1) |

- Flash the matching `_0x0.bin` at `0x0` when setting up a new board, recovering a device, or migrating from a different partition layout. This can overwrite saved settings.
- On a device that already uses this project's 3 MiB factory application partition, flash the board's application-only `.bin` at `0x10000` to keep NVS settings, including Wi-Fi networks and alarms.
- Each release includes SHA-256 checksums for both images.

## Build from source

Use a terminal with ESP-IDF 6.1 activated. From the repository root, select the board and use a separate build directory for each profile. IPS280 is the default board.

```powershell
idf.py -B build -DFIRMWARE_BOARD=ESP32-S3-MOD-BV01-IPS280-LVGL build

$oled = Join-Path (Get-Location) 'build-oled242'
idf.py -B $oled "-DSDKCONFIG=$oled/sdkconfig" -DFIRMWARE_BOARD=ESP32-S3-MOD-BV01-OLED242-LVGL build
```

To generate a full IPS280 image, run the following in its build directory. For OLED242, see the [OLED242 build and flash guide](boards/olighker/ESP32-S3-MOD-BV01-OLED242-LVGL/README.md#build-and-flash).

```powershell
Set-Location build
python -m esptool --chip esp32s3 merge-bin --format raw --target-offset 0x0 --output ESP32-S3-MOD-BV01-IPS280-LVGL_0x0.bin '@flash_args'
```

GitHub Actions builds both board profiles with ESP-IDF 6.1. The firmware version is recorded in `version.txt`. [Third-party notices](THIRD_PARTY_NOTICES.md)

## IPS280 user guide

For OLED242 controls, see the [OLED242 board guide](boards/olighker/ESP32-S3-MOD-BV01-OLED242-LVGL/README.md#controls).

### Desktop

The first page shows eight apps in two rows. Continue moving the selection to reach the second page. Use `VOL+` and `VOL-` to move, press `BOOT` briefly to open an app, and hold it for about one second and release it to go back. A long press during playback stops playback first. During recording, it saves the recording first. The desktop uses built-in 28 px LVGL symbols at the panel's native resolution. [ESP-BSP LVGL demos](https://github.com/espressif/esp-bsp/tree/master/examples/display_lvgl_demos)

- **Display** adjusts backlight brightness with `VOL+` and `VOL-` and saves the setting in NVS.
- **TF Card** shows card status and separate counts for tracks, photos, and recordings. Use the volume keys to select a category and briefly press `BOOT` to open it. Hold `BOOT` to return to TF Card and hold it again to return to the desktop.
- **Device** shows the board model, display resolution, and framework versions.
- **Stopwatch** on page two starts or pauses with `BOOT`. Press `VOL-` while paused to reset.
- **Focus** on page two is a Pomodoro timer with 25-minute focus sessions, 5-minute short breaks, and a 15-minute break after every four focus sessions. Briefly press `BOOT` to start, pause, or resume. Press `VOL-` while paused to reset the current stage. A sound plays at the end of each stage, and `BOOT` starts the next one. The timer continues on the desktop.
- The status bar shows USB power, estimated battery percentage, or a charging symbol. When the battery is low, the icon turns red and a short message appears. **Power** on page two also shows filtered battery voltage and estimated charge.

### Settings, clock, and Wi-Fi

Open **Settings** on the first desktop page. Use the volume keys to select an item, briefly press `BOOT` to open it or change its value, and hold `BOOT` to go back. On the language page, use the volume keys to select a language and briefly press `BOOT` to save it. Brightness, theme, menu language, clock face, time zone, and the screen timeout are stored in NVS. With a timeout enabled, the backlight turns off when the desktop or clock is idle. Any key wakes the display, and that first press only wakes it. The screen timeout leaves the ESP32 running.

Choose **Settings → Wi-Fi network → Set up with phone** to start a temporary WPA2 hotspot. On your phone, join the displayed `OLIGHKER-xxxx` network with the setup password `88888888`. The device answers connectivity probes so the phone can open the setup page automatically. If it does not open, stay connected and visit `http://192.168.4.1`. The page scans for nearby Wi-Fi networks. You can choose one from the list, refresh the scan, enter a hidden network manually, and show or hide the password.

The device saves new credentials and closes the hotspot after it receives an IP address. It stores up to five networks, updates the password for an existing network name, and replaces the oldest configured entry when full. On startup or after a disconnection, it tries saved networks in signal-strength order. **Reconnect saved network** starts a manual retry. Setup failures can be retried. The hotspot can be cancelled by the user and closes automatically after five minutes. The setup page is served over local HTTP on the hotspot.

Use the volume keys in **Clock** to switch among digital, flip, and analog faces. Briefly press `BOOT` to edit the year, month, day, hour, and minute, then save. In **Settings → Time zone**, browse 41 country, city, and fixed-offset options with the volume keys and press `BOOT` to save. Daylight-saving rules use POSIX definitions derived from IANA tzdata 2026f. The device attempts SNTP synchronization after joining Wi-Fi. After a complete power loss, it needs to synchronize again or be set manually. The first Chinese translation covers desktop entries, settings, and some clock prompts. The Chinese glyph subset can be regenerated with `tools/make_desktop_font.py` and a local Noto Sans SC font.

### Power and battery calibration

GPIO8 reads the BQ24074's `PGOOD#` signal, and GPIO1 reads `CHG#`. GPIO2 measures a voltage divider made from two 100 kΩ resistors using the calibrated ESP32-S3 ADC. In `boards/olighker/bv01_common/board_battery.c`, `VBAT_TRIM_MV` is a board-level adjustment to the calibrated voltage. It defaults to zero and can be adjusted from measurements.

The estimation curve and endpoints are in `components/power_monitor/battery_estimate.c`. Intermediate percentages use piecewise interpolation and rate limiting. A 100% indication requires an observed charging period, followed by the charge signal releasing while valid USB input and high battery voltage are maintained. On battery power, 3,000 mV or lower for eight consecutive seconds is treated as 0%. The device finishes and saves any active recording, turns off the backlight and LEDs, and enters deep sleep. Valid USB input wakes it automatically. With USB connected, **Power** shows the estimate as unavailable when battery presence cannot be confirmed.

### Music from a TF card

1. Put MP3 or 16-bit PCM WAV files (8–48 kHz, mono or stereo) in the root of a FAT32 TF card. Insert the card and restart. The player lists up to 64 tracks, preserves UTF-8 filenames, and scrolls long names from left to right when selected or playing. The FatFs interface supports UTF-8 long filenames up to 255 bytes.
2. Use `VOL+` and `VOL-` to select a track or the **Mode** row. Briefly press `BOOT` on **Mode** to cycle through list loop, repeat one, shuffle, and play once. The default is list loop.
3. Briefly press `BOOT` on a track to play it. Press it again to stop. During playback, the volume keys adjust volume in 10% steps from 0% to 100%. A mute indicator appears at 0%. Restart the device after swapping the TF card.

The list and playback screen use 18 px Latin and 19 px Chinese glyphs. The Chinese font is loaded into PSRAM the first time Music opens. The speaker path preserves the source sample rate and outputs 32-bit I²S. Stereo is downmixed to mono at a 3:1 ratio to reduce phase cancellation in spatial mixes. Playback uses a 95 Hz high-pass filter. Above 60% volume, bass and maximum gain are reduced progressively. Soft peak protection leaves about 10.5 dB of digital headroom.

### Recording and playback

1. Open **Record** and briefly press `BOOT` on **New recording**. Press it again to stop and save. Each recording is limited to 60 seconds and saves automatically at that limit.
2. Select a recording with the volume keys and briefly press `BOOT` to open its menu. Choose **Play** to listen or **Delete** and confirm to remove it.
3. Recordings are stored on the TF card as `REC/REC0001.WAV` and subsequent files in 16 kHz, 16-bit mono PCM.

### Photos from a TF card

Put `.jpg` or `.jpeg` files in the TF card root and restart. Open **Photos**, browse with the volume keys, and briefly press `BOOT` to switch between preview and full screen. Hold `BOOT` to return. The preview fits between the title and filename. Full-screen photos retain their original aspect ratio and can still be browsed. The viewer lists up to 64 baseline JPEGs, with a 4 MiB file limit and a 2 MiB decoding buffer limit. Resize especially large images before copying them to the card. A standard 640 × 480 JPEG is a practical first test.

### RGB and blue LEDs

**Lights** controls the WS2812B on GPIO48. Use the volume keys to choose off, red, green, blue, white, or breathing mode. Briefly press `BOOT` to apply. The effect continues on the desktop and defaults to off after a restart.

**LED** on page two controls the separate blue LED on GPIO18. Briefly press `BOOT` to toggle it. The page shows its current state.

### Calendar and weather

- **Calendar** shows a color-coded month grid in the configured time zone, highlighting weekends and the current day. Use the volume keys to change months and briefly press `BOOT` to return to today.
- When online, the clock rotates through several NTP servers. On the first startup, it can use a date from a TLS-verified HTTPS response as a temporary time source. If the clock still needs synchronization, briefly press `VOL+` on the Clock page to retry or `BOOT` to set the time manually.
- **Weather** fetches the selected city's forecast in the background when online. It shows current conditions and a three-day forecast including today, with color-coded icons, high and low temperatures, and the maximum chance of precipitation. Press `VOL+` to browse 22 cities, `BOOT` to save, or `VOL-` to refresh. Forecasts are cached per city during the current session.
- Weather data comes from Open-Meteo under CC BY 4.0. The firmware converts weather codes into labels and rounds temperatures. The default public endpoint is for non-commercial testing. For commercial devices, use a backend you are authorized to access. Set the CMake cache variable `WEATHER_FORECAST_URL` to an HTTPS backend that returns the Open-Meteo response format. Store any service keys on the backend. [Open-Meteo documentation](https://open-meteo.com/en/docs) · [Service terms](https://open-meteo.com/en/terms) · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)

### Alarms

Open **Alarm**, the third icon in the second row of the first desktop page. It stores up to five alarms.

- Choose **Add alarm**, set the hour, minute, and repeat days, then enable and save it. Select any weekdays to repeat on those days, or leave them clear for a one-time alarm.
- Select an alarm's time and briefly press `BOOT` to edit. Select its switch and press `BOOT` to enable or disable it immediately. The desktop shows a bell while any alarm is enabled.
- An alarm shows a full-screen message, sounds through the speaker, and wakes the display if needed. Press `BOOT` to stop it or `VOL+` to snooze for five minutes. The alarm stops automatically after about one minute.
- Alarms use the device's local time and wait for a valid clock. The device must remain powered. When an alarm starts, music stops and active recordings are saved first.

## Source layout

| Path | Purpose |
| --- | --- |
| `main/` | Firmware startup and integration |
| `boards/<brand>/<board>/board/` | Board-specific display and hardware configuration |
| `boards/olighker/bv01_common/` | Shared BV01 buttons, power, TF card, audio, and RGB drivers |
| `apps/desktop/`, `apps/player/`, `apps/lights/` | IPS280 desktop, media screens, and lighting |
| `apps/oled/desktop/` | OLED242 desktop and applications |
| `components/` | Shared media, Wi-Fi, settings, clock, alarm, power, weather, and fonts |
| `apps/diagnostics/` | Color and button diagnostics used during initial hardware testing |

MP3 decoding uses Espressif ESP Audio Codec 2.6.2, JPEG decoding uses ESP JPEG 1.3.2, and the WS2812B uses the Espressif LED Strip component with RMT. [Audio codec](https://components.espressif.com/components/espressif/esp_audio_codec/versions/2.6.2) · [JPEG decoder](https://components.espressif.com/components/espressif/esp_jpeg/versions/1.3.2) · [LED Strip](https://components.espressif.com/components/espressif/led_strip/versions/3.1.1)

## IPS280 hardware references

The ST7789 uses SPI3 at 18 MHz in mode 3, with RGB565 and a 320 × 240 landscape layout. X and Y are swapped, Y is mirrored, and panel inversion is enabled. The display, TF, and speaker settings were checked against commit `ac75144` of the local XiaoZhi reference tree. The relevant files were `main/boards/olighker/esp32-s3-lcd-2.8-xz/config.h` and `main/boards/olighker/common/lcd_xz_pins.h`, `xz_pins.h`, and `xz_board.cc`. The player follows the file-list and playback flow of Espressif's example, with TF card and physical button controls implemented for this project. [ESP-BSP Display, Audio and Photo example](https://github.com/espressif/esp-bsp/tree/master/examples/display_audio_photo)
