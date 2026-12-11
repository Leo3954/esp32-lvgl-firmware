# ESP32-S3-MOD-BV01-OLED242-LVGL

OLIGHKER BV01 的 2.42 英寸单色 OLED 板型。ESP32-S3-N16R8，16 MB Flash，8 MB 八线 PSRAM。

| 外设 | 接线 |
| --- | --- |
| SSD1309 OLED | I²C0，SDA GPIO41、SCL GPIO42，7 位地址 0x3C，128×64 |
| TF 卡 | SPI2，SCK 40、MOSI 9、MISO 13、CS 14 |
| MAX98357A | BCLK 15、LRCLK 16、DIN 7 |
| ICS-43434 | SCK 5、WS 4、SD 6 |
| 按键 | BOOT 0、VOL+ 10、VOL− 39 |
| 灯 | WS2812B 48、板载灯 GPIO18 |
| 充电和电池 | CHG# 1、PGOOD# 8、电池分压 ADC 2 |
| 原生 USB | D− 19、D+ 20 |

屏幕使用此板确认的 0x3C 地址。两轴镜像与初始化参考小智板型 `main/boards/olighker/esp32-s3-oled-2.42-xz/` 和该工程的 `main/boards/olighker/common/xz_board.cc`、`xz_pins.h`。显示走 SSD1306 兼容驱动和 LVGL 单色帧缓冲。GPIO、音频、TF 卡和电源逻辑与 IPS280 板型共用。

## 操作

- 开机显示时钟，短按 BOOT 进入应用，音量键选择，短按 BOOT 打开，长按 BOOT 返回。
- Clock 打开圆形指针钟，右侧显示时间和日期。短按 BOOT 进入手动校时，使用音量键调整，保存或长按取消后回到表盘。
- Screen off 设为 Never 时，两分钟未操作会显示圆形指针钟。按任意键回到原页面。
- 充电时，时钟、应用菜单和 Battery 页显示动态电池图标。电量百分比仍显示实际估算值。
- 音乐支持 TF 卡根目录的 MP3 和 16 位 PCM WAV、长歌名滚动、四种播放模式和播放波形。播放时音量键调整音量，短按 BOOT 停止。
- 录音支持新建、保存、回听和删除。长按返回时，正在录制的文件会先结束写入。
- 闹钟可存五组，支持一次、每天、工作日、周末、独立启停和删除。响铃时 VOL+ 延后五分钟，BOOT 停止。
- Wi-Fi 页可开手机配网热点。页面显示热点名、密码及手动打开的网页地址。默认重连已保存网络，最多保存五个。时区可独立设置，时钟可以联网校准或手动设置。
- Weather 显示当前天气及从今天起三天的预报。联网后自动更新，音量键切换日期，短按 BOOT 可选城市或手动刷新。城市选择会保存。
- WS2812B 控制 GPIO48 灯珠。音量键选择关闭、红、绿、蓝、白或呼吸灯，短按 BOOT 应用。再次确认当前灯效可关灯。返回菜单时灯效继续运行，低电关机时关灯。
- Display 可调 OLED 亮度与息屏时间。电量判定、低电关机和插 USB 唤醒沿用 BV01 的共用逻辑。
- Device 显示当前固件版本、LVGL 与 ESP-IDF 版本、构建标识和日期。用音量键翻页。

## 构建和烧录

从已激活 ESP-IDF 6.1 的 PowerShell、在项目根目录执行：

```powershell
$oled = Join-Path (Get-Location) 'build-oled242'
idf.py -B $oled "-DSDKCONFIG=$oled/sdkconfig" -DFIRMWARE_BOARD=ESP32-S3-MOD-BV01-OLED242-LVGL build
Set-Location $oled
python -m esptool --chip esp32s3 merge-bin --format raw --target-offset 0x0 --output ESP32-S3-MOD-BV01-OLED242-LVGL_0x0.bin '@flash_args'
```

小智固件切换到此板型或初始化时，使用 `0x0` 一体镜像，覆盖原分区及该范围的设置。已使用本工程 3 MiB 工厂应用分区的 OLED242 设备可把同名应用镜像写到 `0x10000`，保留 NVS 设置。

## 源码结构

| 目录 | 内容 |
| --- | --- |
| [本板型的 board](board) | SSD1309 初始化、显示参数与亮度接口 |
| [BV01 共用板级代码](../bv01_common) | 按键、TF 卡、音频、充电检测和 RGB 驱动 |
| [OLED242 应用](../../../apps/oled/desktop) | 单色桌面、圆形表盘、天气、灯效及字体 |
| [共用服务](../../../components) | 媒体、网络、设置、闹钟、电源与天气服务 |

小智字体组件的版本与许可记录在[第三方声明](../../../THIRD_PARTY_NOTICES.md)。Device 页中的构建标识可用于区分同一固件版本的不同构建。
