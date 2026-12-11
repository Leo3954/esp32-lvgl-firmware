# esp32-lvgl-firmware

基于 ESP-IDF 和 LVGL 的多板型 ESP32 固件。板级配置按 `boards/<品牌>/<板型>/` 组织，媒体、网络、设置和电源逻辑由各板型共用。

| 品牌与板型 | 屏幕 | 说明 |
| --- | --- | --- |
| OLIGHKER · ESP32-S3-MOD-BV01-IPS280-LVGL | 2.8 英寸 ST7789 IPS，320×240，无触摸 | [板型说明](boards/olighker/ESP32-S3-MOD-BV01-IPS280-LVGL/README.md) |
| OLIGHKER · ESP32-S3-MOD-BV01-OLED242-LVGL | 2.42 英寸 SSD1309 OLED，128×64，无触摸 | [板型说明](boards/olighker/ESP32-S3-MOD-BV01-OLED242-LVGL/README.md) |

## IPS280 构建与应用

在已激活 ESP-IDF 6.1 的终端中，从仓库根目录构建。默认板型为 `ESP32-S3-MOD-BV01-IPS280-LVGL`，也可显式指定：

```powershell
idf.py -DFIRMWARE_BOARD=ESP32-S3-MOD-BV01-IPS280-LVGL build
Set-Location build
python -m esptool --chip esp32s3 merge-bin --target-offset 0x0 --output ESP32-S3-MOD-BV01-IPS280-LVGL_0x0.bin '@flash_args'
```

- **新板、恢复或旧分区升级**：将 `ESP32-S3-MOD-BV01-IPS280-LVGL_0x0.bin` 写到 `0x0`，会覆盖该范围内的 NVS 设置。也可以从工程根目录运行 `idf.py -p <PORT> flash`，按分区地址刷写各镜像。
- **已有当前 3 MiB 工厂应用分区的设备**：将 `ESP32-S3-MOD-BV01-IPS280-LVGL.bin` 写到 `0x10000`，保留 NVS 中的 Wi-Fi、闹钟与设置。
- GitHub Actions 使用 ESP-IDF 6.1 分别检查 IPS280 与 OLED242 的构建。候选版本记录于 `version.txt`。第三方组件的许可与署名见 [第三方声明](THIRD_PARTY_NOTICES.md)。

## 图形桌面

桌面第一页显示两排共八个应用，继续移动焦点会进入第二页。用 `VOL+` / `VOL-` 移动高亮，短按 `BOOT` 打开，长按 `BOOT` 约一秒后松开返回。播放时长按会先停止，录音时长按会先保存。桌面符号使用 LVGL 内置字体的 28 px 字形，直接在 320×240 原生布局绘制。界面参考 [ESP-BSP LVGL Demos](https://github.com/espressif/esp-bsp/tree/master/examples/display_lvgl_demos) 的组件用法。

- `Display` 用 `VOL+` / `VOL-` 调整背光，亮度设置保存到 NVS。
- `TF Card` 用音乐、照片和录音卡片分别显示文件数量，并显示 TF 卡状态。用音量键选择卡片，短按 `BOOT` 打开对应应用，长按返回 TF 卡页，再长按返回桌面。
- `Device` 显示板型、LCD 分辨率和框架版本。
- 第二页的 `Stopwatch` 用 `BOOT` 启动或暂停，暂停时用 `VOL-` 清零。
- 第二页的 `Focus` 是番茄钟。专注 25 分钟，短休息 5 分钟，每完成四次专注安排 15 分钟长休息。短按 `BOOT` 启动、暂停或继续，暂停时用 `VOL-` 重置当前阶段。到点播放提示音并准备下一阶段，短按 `BOOT` 启动。返回桌面后仍可计时。
- 桌面右上角显示 USB、电池百分比或 USB 充电闪电，电池低电量时图标变红并短暂提示。第二页的 `Power` 还显示滤波后的电池电压和估算百分比。

## 设置、时钟与 Wi-Fi

桌面第一页打开 `Settings`。用 `VOL+` / `VOL-` 选择项目，短按 `BOOT` 打开或切换选项，长按返回。打开语言选择后，用音量键选择并短按 `BOOT` 保存。亮度、主题、主菜单语言、表盘、国家或城市时区与息屏超时保存到 NVS。选择息屏后，桌面或未在设时的时钟页空闲时关闭背光，任何按键唤醒并消耗该次按键。当前息屏不使主控进入深睡。

`Settings → Wi-Fi network → Set up with phone` 开启临时 WPA2 热点。手机连接屏幕上的 `OLIGHKER-xxxx`，输入固定密码 `88888888`。设备响应系统联网探测以触发配网页；如果手机未自动弹出登录页，保留热点连接并手动打开 `http://192.168.4.1`。网页会扫描附近的 Wi-Fi，可下拉选择、刷新、手动输入隐藏网络，还可点击眼睛显示或隐藏密码。取得 IP 后才保存新凭据并关掉热点，最多保留 5 个网络。同名网络会更新密码，存满后替换最早配置的网络。开机或断线时自动重连，优先试信号较强的已保存网络，连接失败会继续尝试其余记录。也可在 Wi-Fi 页面选择 `Reconnect saved network` 手动重连。配网失败可重试，热点可手动取消，五分钟后自动退出。配网网页只在热点的本地 HTTP 接口提供。

`Clock` 用音量键切换数字、翻页式和模拟指针三款表盘，短按 `BOOT` 可逐项设置年月日时分，最后保存。`Settings → Time zone` 中用音量键浏览 41 个国家／城市与固定时区选项，短按 `BOOT` 保存；所含夏令时规则采用 IANA tzdata 2026f 的 POSIX 规则。接入 Wi-Fi 后会尝试 SNTP 校时；当前时间在主控完全断电后需要重新校准。中文首版覆盖桌面入口、设置项和部分时钟提示。中文子集可用 `tools/make_desktop_font.py` 和本地 Noto Sans SC 字体重新生成。

## 电源状态与电量标定

板级 GPIO8 (`PGOOD#`) 与 GPIO1 (`CHG#`) 分别读取 BQ24074 的外部输入有效、充电指示。GPIO2 使用 ESP32-S3 的校准 ADC 读取两颗 100 kΩ 电阻的分压。`board_battery.c` 中的 `VBAT_TRIM_MV` 是校准后电压的板级偏移，初值为 0，可根据实测调整。

估算曲线及端点在 `components/power_monitor/battery_estimate.c`。中段按电压分段插值并限速更新。100% 需要实际观测到一段充电状态，随后 USB 仍有效、充电指示释放且电压持续处于高位。仅用电池供电时，连续 8 秒测得不高于 3000 mV 判定为 0%。设备会结束并保存正在进行的录音、关闭背光及指示灯并进入深睡，接入有效 USB 电源后自动唤醒。只插 USB 时，如果缺少可信的电池存在证据，`Power` 页会显示估算不可用。

## TF 卡音乐

1. 将 MP3 或 16 位 PCM WAV（8–48 kHz，单声道或双声道）放在 FAT32 TF 卡根目录，插卡后重启。列表最多读取 64 首，以 UTF-8 读取原文件名，长歌名在选中和播放时从左向右滚动。FatFs 接口支持最多 255 字节的 UTF-8 长文件名。
2. `VOL+` / `VOL-` 选择曲目或列表首行的 `Mode`。在 `Mode` 上短按 `BOOT` 可切换列表循环、单曲循环、随机和单次播放。开机默认为列表循环。
3. 选中曲目后短按 `BOOT` 播放，播放时再次短按停止。播放时用音量键按 10% 调节，范围 0–100%，0% 显示静音。更换 TF 卡后重启设备。

曲目列表和播放页使用 18 px 拉丁字形与 19 px 中文字形，中文字库首次打开音乐时载入 PSRAM。扬声器保留文件采样率，以 32 位 I²S 输出。立体声按 3:1 混合为单声道，减少空间音效歌曲中反相内容的抵消。播放使用 95 Hz 高通，音量超过 60% 后逐步降低低频和最大增益，软峰值保护留出约 10.5 dB 数字余量。

## 录音与回听

1. 在桌面选择 `Record` 并短按 `BOOT` 打开录音机。
2. 在 `New recording` 上短按 `BOOT` 开始，短按一次停止并保存。单段最长 60 秒，到时自动保存。
3. 用 `VOL+` 或 `VOL-` 选择一段录音，短按 `BOOT` 打开菜单。选择 `Play` 回听，或选择 `Delete` 并确认删除。录音保存在 TF 卡的 `REC/REC0001.WAV` 等文件中，格式为 16 kHz、16 位、单声道 PCM。

## TF 卡相册

把 `.jpg` 或 `.jpeg` 放到 TF 卡根目录并重启。在桌面打开 `Photos`，用 `VOL+` / `VOL-` 浏览，短按 `BOOT` 切换预览和全屏，长按返回桌面。预览图限制在标题与文件名之间的独立区域。全屏按原图比例适配 320×240，仍可翻图。最多列出 64 张，支持常规非渐进式 JPEG，单文件最高 4 MiB。解码中间缓冲上限为 2 MiB，特别大的照片需要先缩小，建议用普通 640×480 JPG 首测。

## RGB 灯效

在桌面打开 `Lights`，用 `VOL+` / `VOL-` 选择 `Off`、红、绿、蓝、白或呼吸灯，短按 `BOOT` 应用。返回桌面后仍保持当前灯效，重启默认关闭。

第二页的 `LED` 用短按 `BOOT` 开关 GPIO18 上的蓝色指示灯，界面显示蓝灯的当前状态。第一页的 `Lights` 控制 GPIO48 上的 WS2812B RGB 灯珠。

## 日历和天气

- `Calendar` 按设备已设定的时区显示彩色月历，区分周末和当天。音量键翻月，短按 `BOOT` 回到今天。
- 联网后时钟轮换多个 NTP 服务，首次启动时可用经过 TLS 验证的 HTTPS 响应日期作临时校时。时钟尚未同步时，可以在时钟页面短按 `VOL+` 重试，短按 `BOOT` 手动设时。
- `Weather` 联网后在后台预取所选城市的天气，显示当前天气和三天预报（含当天），包括分色天气图标、高低温和最高降水概率。`VOL+` 进入 22 城列表，短按 `BOOT` 保存城市。`VOL-` 请求刷新。缓存按城市保存在本次开机内。
- 天气数据来自 [Open-Meteo](https://open-meteo.com/en/docs)，按 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 授权，固件将天气代码转为文字，并将温度四舍五入。固件默认的公共端点仅用于非商业测试，商业设备应使用有权访问的后端。构建时可通过 CMake 缓存变量 `WEATHER_FORECAST_URL` 指定符合 Open-Meteo 响应格式的 HTTPS 后端，后端负责保存服务密钥。[服务条款](https://open-meteo.com/en/terms)

## 闹钟

桌面首页第二排第三个图标是 `Alarm`（闹钟），可保存 5 个闹钟。

- 选择 `Add alarm`，分别设置小时、分钟和重复日，开启后选择 `Save alarm`。重复页可以勾选任意星期，不勾选时为一次性闹钟。
- 用音量键选中卡片上的时间，再短按 `BOOT` 编辑。选中卡片右侧的开关后，短按 `BOOT` 可直接启用或关闭并保存。桌面状态栏在至少一个闹钟启用时显示铃铛。
- 到点显示全屏提示并响铃，息屏时会点亮屏幕。`BOOT` 停止，`VOL+` 延后 5 分钟。连续响铃约一分钟后自动停止。
- 闹钟使用本地设备时间，时钟无效时等待校时。设备需保持供电，完全断电时无法响铃。闹钟到点会停止播放，正在进行的录音会先保存。

## 代码结构

- `main/` 负责启动与组装。
- [板型与引脚表](boards/olighker/ESP32-S3-MOD-BV01-IPS280-LVGL/README.md) 对应的 `board/` 目录负责显示、按键、TF、音频和电源。
- `components/media/` 负责目录扫描、音频读写与 JPG 后台预览。MP3 使用 [Espressif ESP Audio Codec 2.6.2](https://components.espressif.com/components/espressif/esp_audio_codec/versions/2.6.2) 解码，JPG 使用 [Espressif ESP JPEG 1.3.2](https://components.espressif.com/components/espressif/esp_jpeg/versions/1.3.2) 解码。许可信息见 [第三方声明](THIRD_PARTY_NOTICES.md)。
- `apps/desktop/` 负责桌面启动器、按键事件和页面切换。
- `components/ui_theme/` 负责桌面图标底板、文字和工具栏样式。
- `apps/player/` 负责音乐、录音、相册页面。
- `apps/lights/` 负责 RGB 灯效页和呼吸动画，WS2812B 通过 [乐鑫 LED Strip 组件](https://components.espressif.com/components/espressif/led_strip/versions/3.1.1) 使用 RMT 驱动。
- `apps/diagnostics/` 保留首轮实机验证的色块和按键诊断页面源码。

## 硬件参数来源

显示参数参考本机 `EspAI-xiaozhi-esp32-github`，核对时的提交为 `ac75144`。对应的板型文件是 `main/boards/olighker/esp32-s3-lcd-2.8-xz/config.h`，共用引脚与初始化分别位于 `main/boards/olighker/common/lcd_xz_pins.h`、`xz_pins.h` 与 `xz_board.cc`。

ST7789 使用 SPI3、18 MHz、Mode 3，RGB565，显示为 320×240 横屏，交换 X/Y、Y 镜像、启用面板反色。TF 卡和扬声器引脚同样核对了 `xz_pins.h`。播放器参考 [乐鑫 Display, Audio and Photo 示例](https://github.com/espressif/esp-bsp/tree/master/examples/display_audio_photo) 的文件列表与播放流程，并在本项目中实现 TF 卡和物理按键操作。
