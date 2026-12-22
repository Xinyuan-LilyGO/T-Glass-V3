# Factory_Astra

## GlassLink 眼镜手势控制

新增「游戏 → 小车手势控制」，通过 ESP-NOW 连接 T-Bao-S31。手势 1/2/3/4 分别前进/后退/左转/右转，5 单次定时转圈。两端核对配对码后，小车先允许控制，眼镜再短按 TOUCH 开始。BOOT/TOUCH 按下请求停止，长 BOOT 退出。

**重要：小车手势控制需要眼镜端和小车端同时烧录匹配的固件。** 除了烧录 T-Glass 眼镜固件，还必须在小车端编译并烧录 [T-Bao-S31_Pro-main](https://github.com/Xinyuan-LilyGO/T-Bao-S31/tree/master/examples/T-Bao-S31_Pro-main) 中的固件；只烧录眼镜端无法使用小车控制功能。两端完成烧录后再进行配对。

手势推理使用共享相机管线直接转换 RGB，兼容当前 RGB565 采集和 JPEG 采集，不再分配 96 KB JPEG 中间缓冲；旧画面不能用于续租运动。下文的历史 JPEG 图传说明不代表此功能必须使用 JPEG。

**源码已接入，尚未构建固件或上板验证。** 配对、解绑、动作限制与测试说明见 [GLASSLINK.md](GLASSLINK.md)。

## English

### 1. Project highlights

- **Astra-style UI** with tiles, lists, selectors, XBM icons, and hierarchical navigation.
- **Status bar**: the top 10 pixels of normal pages show the WiFi icon, local time, and battery percentage.
- **Camera module**: the camera always uses JPEG and reports QVGA 320x240. Camera streaming and gesture recognition live in separate module directories.
- **3D gesture recognition**: recognizes gestures 1 through 5 and renders a white 3D digit with gentle pitch, yaw, and roll motion.
- **Gesture control**: gestures 1 through 5 can operate the menu and Internet radio.
- **JPEG camera streaming**: provides a browser control page and an MJPEG stream from Camera -> Camera Stream.
- **WiFi management**: two WiFi credential pairs are supported. WiFi can be enabled or disabled from Settings, and reconnect attempts rotate between both networks.
- **LoRa test tools**: continuous transmit, receive monitor, parameter display, and wireless status. Continuous transmit sends Hello 1, Hello 2, Hello 3, and so on about once per second.
- **Internet radio**: plays multiple network stations and displays the station, stream title, playback state, and volume.
- **Device settings**: Chinese/English, display calibration, brightness, sleep, and factory diagnostics.
- **Resource lifecycle management**: microphone, LoRa, radio playback, the camera server, and gesture recognition are activated only when their pages need them.

### 2. Display layout

- The physical T-Glass V3 display is 126x126.
- Normal Factory_Astra pages use a 126x74 area: a 10-pixel status bar at the top and a 126x64 Astra content area below it.
- 3D Gesture and Dino Jump use the full display without the normal status bar.
- Frames are not stretched, and Chinese and English use the same page structure.

### 3. Menu tree

~~~text
Astra Home
├── Camera
│   ├── Camera Status
│   ├── 3D Gesture
│   ├── Gesture Control
│   └── Camera Stream
├── Audio
│   ├── Microphone
│   ├── Speaker Test
│   └── Input Test
├── Internet Radio
│   └── Station list
├── LoRa
│   ├── Continuous Transmit
│   ├── Receive Monitor
│   ├── LoRa Parameters
│   └── Wireless Status
├── Network
│   ├── WiFi Status
│   ├── WiFi Scan
│   └── Time & NTP
├── Games
│   └── Dino Jump
└── Device
    ├── Battery
    ├── Display Calibration
    ├── Brightness
    ├── Language
    │   ├── Chinese
    │   └── English
    ├── Settings
    │   ├── WiFi
    │   └── Gesture Recognition
    ├── Sleep
    └── Factory Diagnostics
~~~

### 4. Controls

| Input | Short press | Long press, about 1 second |
| --- | --- | --- |
| GPIO1 / TOUCH | Move to the next item | Open, confirm, or execute |
| GPIO0 / BOOT | Move to the previous item | Hold about 1 second and release to return; hold continuously for 5 seconds to power off |

Page-specific behavior:

- **Dino Jump**: TOUCH starts or restarts the game and jumps while running. BOOT jumps. A long BOOT press exits the game. The current physics gives the dino a higher jump, longer airtime, and longer horizontal coverage.
- **Internet Radio**: short presses move through the station list, a long TOUCH press selects a station, and a long BOOT press exits and stops playback.
- **BOOT timing**: hold BOOT for about 1 second and release to return to the previous page. Keeping it held continuously for 5 seconds requests an immediate power off; USB/VBUS connected blocks power off.
- **Display Calibration**: select Move Up, Move Down, Move Left, or Move Right and long-press TOUCH to adjust by 5 pixels; select Save to persist the change.
- **Brightness**: choose 25%, 50%, 75%, or 100%.
- **Sleep**: enters ESP32 deep sleep; GPIO1 is configured as the wake source.

### 5. Language and settings

The language path is **Device -> Language**. Select Chinese or English; the check mark updates immediately and menu titles, lists, and status text change at once. The choice is stored in the astra_ui Preferences namespace and survives reboot.

WiFi and gesture switches are under **Device -> Settings**:

- WiFi is enabled by default. The device tries WIFI_SSID first and switches to WIFI_SSID2 after a failed attempt.
- Gesture recognition is disabled by default. If the 3D Gesture or Gesture Control page is opened while it is disabled, the display asks the user to enable it in Settings first.
- Both settings are persisted across reboot.

### 6. 3D Gesture and Gesture Control

**Car-side firmware is required for Gesture Control.** In addition to flashing the T-Glass firmware, compile and flash the matching car firmware from [T-Bao-S31_Pro-main](https://github.com/Xinyuan-LilyGO/T-Bao-S31/tree/master/examples/T-Bao-S31_Pro-main). Flashing only the glasses firmware does not enable car control; flash both devices before pairing them.

1. Open **Device -> Settings -> Gesture Recognition** and enable it.
2. Open **Camera -> 3D Gesture**.
3. The page initially shows “Show gesture 1-5”. After recognition, it shows only the corresponding 3D digit without overlapping recognition text.
4. The supported digits are 1, 2, 3, 4, and 5.

In **Camera -> Gesture Control**, the mapping is:

| Gesture | Action |
| --- | --- |
| 1 | Previous item |
| 2 | Next item |
| 3 | Open/confirm |
| 4 | Back |
| 5 | Play/pause Internet radio |

After leaving Gesture Control, the control mode may remain active until gesture recognition is disabled or another camera-owned mode, such as 3D Gesture or Camera Stream, is entered. 3D Gesture and Camera Stream do not use the camera and model memory at the same time.

### 7. JPEG camera streaming

Steps:

1. Confirm WiFi is enabled under **Device -> Settings -> WiFi**.
2. Wait until **Network -> WiFi Status** reports a connection.
3. Open **Camera -> Camera Stream**.
4. The display shows the web and stream addresses; the serial monitor prints the complete URLs.
5. Open the address from a browser on the same LAN.

Service URLs:

~~~text
Web control page: http://<device-ip>/
Single JPEG frame: http://<device-ip>/capture
Status endpoint:   http://<device-ip>/status
MJPEG stream:      http://<device-ip>:81/stream
~~~

The camera uses JPEG QVGA 320x240. The web, capture, status, and control server uses port 80; the MJPEG stream uses port 81. The servers run only while the Camera Stream page is open and stop when the page is left. Entering Gesture Recognition also stops the camera server to release contiguous PSRAM.

If WiFi is not connected, the stream page shows the connection state and configured SSID and does not start the server. WiFi retries every 30 seconds by default. Reconnect attempts are paused while gesture recognition is active and resume after leaving the gesture page.

### 8. LoRa

`T-Glass` checks for the optional SX1262 at firmware startup. When detected, LoRa transmit and receive features are enabled; when absent, the UI shows “LoRa: not connected”. No build-environment switch is required.

With the module detected, open **LoRa -> Continuous Transmit** to send:

~~~text
Hello 1
Hello 2
Hello 3
...
~~~

The counter increments after each completed transmission, with a default interval of about 1000 ms. The serial monitor prints the TX payload and completion count. On another device, **LoRa -> Receive Monitor** shows the received text, RSSI, and SNR.

Current defaults:

~~~text
Frequency: 868.0 MHz
Bandwidth: 125.0 kHz
Spreading factor: SF10
Coding rate: 4/6
Sync word: 0x12
TX power: 22 dBm
Preamble: 15
CRC: disabled
~~~

Both devices must use the same frequency, bandwidth, spreading factor, coding rate, sync word, and CRC setting. Leaving the LoRa page stops the active transmit or receive task.

### 9. Audio and Internet radio

- **Audio -> Microphone** initializes I2S and shows left/right levels while the page is open; I2S is released on exit.
- **Audio -> Speaker Test** runs the speaker test.
- **Audio -> Input Test** shows BOOT and TOUCH input states.
- **Internet Radio** selects and plays an MP3 stream over WiFi and shows the station, stream title, playback state, and volume. Playback stops when leaving the radio page.

### 10. Build, upload, and serial monitor

platformio.ini points src_dir to examples/AstraPort. The T-Glass environment is recommended:

~~~powershell
pio run -e T-Glass
pio run -e T-Glass -t upload
pio device monitor -b 115200
~~~

PlatformIO IDE can use the T-Glass environment for Build, Upload, and Monitor. The Factory_Astra environment is also kept in platformio.ini and can be selected with `pio run -e Factory_Astra`.

Gesture recognition uses the pinned ESP-DL source under third_party/esp-dl. PlatformIO checks this dependency during the pre-build step. If the repository was downloaded as a ZIP, the missing ESP-DL source is downloaded and prepared automatically; a normal Git clone may still initialize the submodule with `git submodule update --init --recursive`. The detector and classifier models are embedded through board_build.embed_files; do not remove or rename files under examples/AstraPort/models.

WiFi supports two build-time credential pairs. Factory_Astra defaults to the placeholder values shown in this example, and local build_flags can override them:

~~~cpp examples\AstraPort\AstraGlassServices.h
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
#define WIFI_SSID2 "YOUR_WIFI_SSID_2"
#define WIFI_PASSWORD2 "YOUR_WIFI_PASSWORD_2"
~~~

At startup the device tries the first pair, then switches to the other pair every 30 seconds if it cannot connect. After a connection is lost, it continues rotating through both pairs. Set your own SSIDs and passwords locally and do not commit real credentials. The serial speed is 115200.

### 11. Troubleshooting

- **WiFi does not connect**: check the SSID and password used at build time, inspect the status bar, the Network page, and the serial monitor; reconnect is automatic.
- **No streaming URL**: ensure WiFi is connected and remain on Camera -> Camera Stream.
- **3D Gesture does not start**: leave Camera Stream, enable gesture recognition, and ensure enough contiguous PSRAM is available. Streaming and gesture recognition are mutually exclusive.
- **LoRa receives nothing**: verify that both devices use identical LoRa settings, the antennas are connected, the transmitter is on Continuous Transmit, and the receiver is on Receive Monitor.
- **Display is offset or too dark**: use Device -> Display Calibration and Device -> Brightness; saved calibration is stored in Preferences.

### 12. Directory layout

~~~text
examples/AstraPort/
├── camera/
│   ├── CameraWebServer/    JPEG web page, capture, and MJPEG stream
│   └── Gesture3D/          ESP-DL recognition and 3D renderer
├── game/                   Dino Jump game logic and renderer
├── models/                 Gesture detector and classifier models
├── AstraPort.ino           Application entry point
├── AstraPortModel.cpp      Menu tree
├── AstraGlassServices.cpp  WiFi, camera, audio, LoRa, and settings services
└── platformio_src.py       Factory_Astra build source configuration
~~~

The default PlatformIO environment is `T-Glass`, and the default source directory is `examples/AstraPort`. Running `pio run`, or clicking Build/Upload in PlatformIO IDE, builds the AstraPort firmware; LoRa availability is decided at startup by hardware detection. The `Factory_Astra` environment is retained for compatibility and normally does not need to be selected.

## Factory_Astra and ESP-DL

`examples/AstraPort` uses Espressif ESP-DL for hand detection and gesture classification. ESP-DL is a source dependency, not just a library header: the pre-build script runs `examples/AstraPort/platformio_src.py`, calls `scripts/ensure_espdl.py`, and invokes ESP-DL's `compile_finalize.py` to generate the files under `.pio/build/<environment>/espdl_generated`.

The repository registers ESP-DL as a submodule at the pinned revision used by the build:

```text
third_party/esp-dl/
└── esp-dl/
    ├── cmake/compile_finalize.py
    ├── CMakeLists.txt
    └── fbs_loader/lib/esp32s3/libfbs_model.a
```

### Clone with ESP-DL

Use a recursive clone for a normal Git checkout:

```bash
git clone --recurse-submodules https://github.com/Xinyuan-LilyGO/T-Glass-V3.git
cd T-Glass-V3
```

If the repository is already cloned, initialize or repair the submodule from the repository root:

```bash
git submodule sync --recursive
git submodule update --init --recursive
```

On PowerShell, verify the two files required by the AstraPort build:

```powershell
Test-Path .\third_party\esp-dl\esp-dl\cmake\compile_finalize.py
Test-Path .\third_party\esp-dl\esp-dl\fbs_loader\lib\esp32s3\libfbs_model.a
```

Both commands must print `True`.

### ZIP downloads and `compile_finalize.py` errors

A GitHub ZIP download does not contain active submodule contents. For that case, the AstraPort pre-build script automatically downloads the pinned ESP-DL archive from GitHub and prepares `third_party/esp-dl`. The first build therefore needs network access to GitHub. An incomplete directory is kept as a backup if it must be replaced; do not copy a random `esp-dl-master` directory beside the repository or rename the nested `esp-dl` directory.

This error means the ESP-DL tree is missing or incomplete:

```text
can't open file ...third_party/esp-dl/esp-dl/cmake/compile_finalize.py
```

Fix it from the repository root, then build again:

```bash
git submodule update --init --recursive --force
```

If the checkout still contains an incomplete submodule, reinitialize only that submodule and retry:

```bash
git submodule deinit -f -- third_party/esp-dl
git submodule update --init --recursive
```

The PlatformIO pre-build script must be run from the repository's own `examples/AstraPort/platformio_src.py`; it must resolve ESP-DL as `third_party/esp-dl` inside this repository. Do not restore the old external-sibling or machine-specific ESP-DL path.

### Python version

Use Python **3.10 through 3.14** for PlatformIO and the ESP-DL preparation step. Python 3.9 is unsupported. The GitHub Actions workflow uses Python 3.11. If CI or PlatformIO reports `Current Python version: 3.9.x`, install a supported Python version and recreate or update the PlatformIO environment before running `pio run` again.

### ESP-DL runtime memory failure

If compilation succeeds but entering 3D Gesture prints an error similar to this and reboots:

```text
Input cap=0x400 can not allocate with MALLOC_CAP_SIMD
Failed to alloc ... PSRAM
largest available PSRAM block size ...
MemoryManagerGreedy: root_alloc failed
```

This is a contiguous-PSRAM/runtime-memory problem, not a missing `compile_finalize.py` problem. Camera web streaming and ESP-DL gesture inference must not own the camera and model memory at the same time. Exit Camera Stream before entering Gesture3D; Factory_Astra stops the web server and defers WiFi reconnects while gesture recognition owns the camera. After a failed allocation, reboot the board before retrying so fragmented PSRAM is released. Keep the ESP32-S3 board profile, QSPI PSRAM setting, pinned PlatformIO platform, and the two `.espdl` model files under `examples/AstraPort/models` unchanged.

The `.espdl` model files are embedded by `board_build.embed_files`; they are separate from the ESP-DL source submodule. Do not remove or rename `examples/AstraPort/models/hand_detect.espdl` or `examples/AstraPort/models/hand_gesture_cls.espdl`.

## 中文说明

### 1. 项目特色

- **Astra 风格界面**：保留磁贴、列表、选择器、XBM 图标和页面导航。
- **状态栏**：普通界面顶部 10 像素显示 WiFi 图标、时间和电池百分比。
- **相机模块**：相机始终使用 JPEG，当前状态页显示 QVGA 320x240；相机、图传和手势识别分别放在独立模块目录中。
- **3D 手势识别**：识别手势 1 到 5，并在屏幕上显示白色 3D 数字，数字带轻微上下、左右和前后旋转。
- **手势控制**：可使用手势 1 到 5 控制菜单和网络电台。
- **JPEG 图传推流**：通过浏览器访问相机网页或 MJPEG 流，推流菜单位于“相机 -> 图传推流”。
- **WiFi 管理**：支持两组 WiFi 凭据；可以在设置中开启或关闭 WiFi，断开后程序会在两个网络之间轮换重连。
- **LoRa 测试**：支持连续发送、接收监视、参数显示和无线状态；连续发送内容为 Hello 1、Hello 2、Hello 3……，间隔约 1 秒。
- **网络电台**：使用 WiFi 播放多个网络电台，并显示电台名称、流标题、播放状态和音量。
- **设备设置**：支持中文/English、屏幕校准、亮度、休眠和工厂诊断。
- **资源生命周期管理**：麦克风、LoRa 收发、网络电台、图传服务器和手势识别只在对应页面需要时运行，降低资源冲突。

### 2. 屏幕布局

- T-Glass V3 物理屏幕为 126x126。
- Factory_Astra 普通界面使用 126x74 区域：顶部 10 像素是状态栏，下面 126x64 是 Astra 内容区。
- 3D 手势识别和恐龙跳一跳使用完整屏幕，不叠加普通状态栏。
- 画面不拉伸，中文和英文菜单共用同一套页面结构。

### 3. 菜单结构

~~~text
Astra 首页
├── 相机
│   ├── 摄像头状态
│   ├── 3D 手势识别
│   ├── 手势控制
│   └── 图传推流
├── 音频
│   ├── 麦克风音量
│   ├── 扬声器测试
│   └── 输入按键测试
├── 网络电台
│   └── 电台列表
├── LoRa
│   ├── 连续发送
│   ├── 接收监视
│   ├── LoRa 参数
│   └── 无线状态
├── 网络
│   ├── WiFi 状态
│   ├── WiFi 扫描
│   └── 时间与 NTP
├── 游戏
│   └── 恐龙跳一跳
└── 设备
    ├── 电池
    ├── 屏幕校准
    ├── 亮度
    ├── 语言
    │   ├── 中文
    │   └── English
    ├── 设置
    │   ├── WiFi
    │   └── 手势识别
    ├── 休眠
    └── 工厂诊断
~~~

### 4. 按键操作

| 输入 | 短按 | 长按约 1 秒 |
| --- | --- | --- |
| GPIO1 / TOUCH | 下移、选择下一项 | 进入页面、确认或执行操作 |
| GPIO0 / BOOT | 上移、选择上一项 | 按住约 1 秒后松开返回上一级；持续按住 5 秒关机 |

特殊页面：

- **恐龙跳一跳**：TOUCH 短按开始/重新开始，游戏中可跳跃；BOOT 短按跳跃；BOOT 长按退出游戏。当前恐龙跳得更高、滞空时间更长，可以跨越更远距离。
- **网络电台**：短按移动电台列表，长按选择电台；BOOT 长按退出并停止播放。
- **BOOT 时序**：BOOT 按住约 1 秒后松开返回上一级；持续按住 5 秒请求立即关机，检测到 USB/VBUS 接入时会阻止关机。
- **屏幕校准**：选择上移、下移、左移或右移后长按 TOUCH，每次调整 5 像素；选择保存后写入设置。
- **亮度**：选择 25%、50%、75% 或 100%。
- **休眠**：进入 ESP32 深度睡眠，GPIO1 可用于唤醒。

### 5. 语言和设置

语言菜单路径为 **设备 -> 语言**。选择中文或 English 后，右侧复选标识会立即更新，菜单标题、列表和状态文字会立即切换。语言选择保存在 Preferences 的 astra_ui 命名空间中，重启后保留。

WiFi 和手势识别开关路径为 **设备 -> 设置**：

- WiFi 默认开启，程序首先尝试 WIFI_SSID，连接失败后切换到 WIFI_SSID2。
- 手势识别默认关闭。进入“3D 手势识别”或“手势控制”时，如果开关关闭，屏幕会提示先到设置中开启。
- WiFi 和手势识别设置都会保存，重启后继续生效。

### 6. 3D 手势识别和手势控制

**手势控制小车必须同时烧录小车端固件。** 除了烧录 T-Glass 眼镜固件，还要在小车端编译并烧录匹配的 [T-Bao-S31_Pro-main](https://github.com/Xinyuan-LilyGO/T-Bao-S31/tree/master/examples/T-Bao-S31_Pro-main) 固件。只烧录眼镜端不能启用小车控制功能，请先完成两端烧录，再进行配对。

1. 进入 **设备 -> 设置 -> 手势识别**，选择开启。
2. 进入 **相机 -> 3D 手势识别**。
3. 刚进入页面时会显示“请显示手势 1-5”；识别成功后只显示对应的 3D 数字，不叠加识别文字。
4. 可识别数字 1、2、3、4、5。

进入 **相机 -> 手势控制** 后，手势含义如下：

| 手势 | 功能 |
| --- | --- |
| 1 | 上一项 |
| 2 | 下一项 |
| 3 | 确认/打开 |
| 4 | 返回 |
| 5 | 网络电台播放/暂停 |

手势控制页退出后控制模式仍可能保持运行，直到关闭手势识别，或进入 3D 手势、图传推流等其他相机模式。3D 手势识别和图传推流不会同时占用相机和模型资源。

### 7. JPEG 图传推流

使用步骤：

1. 在 **设备 -> 设置 -> WiFi** 中确认 WiFi 已开启。
2. 等待 **网络 -> WiFi 状态** 显示已连接。
3. 进入 **相机 -> 图传推流**。
4. 设备屏幕会显示网页和推流地址，串口也会输出完整地址。
5. 在同一局域网的浏览器中打开地址。

服务地址：

~~~text
网页控制台： http://<设备IP>/
单帧截图：   http://<设备IP>/capture
状态接口：   http://<设备IP>/status
MJPEG 推流：  http://<设备IP>:81/stream
~~~

图传使用 JPEG QVGA 320x240。HTTP 控制网页和截图服务使用 80 端口，MJPEG 推流使用 81 端口。只有停留在“图传推流”页面时服务器才会运行，退出页面后会停止服务。进入手势识别时图传服务器也会停止，以释放连续 PSRAM。

如果 WiFi 未连接，图传页面会显示连接状态和配置的 SSID，不会启动服务器。WiFi 断开时程序默认每 30 秒发起一次重连；手势识别活动期间会暂停重连，退出手势页面后继续处理。

### 8. LoRa

`T-Glass` 会在固件启动时自动检测可选的 SX1262 模块：检测到就启用 LoRa 收发功能，检测不到就显示「LoRa: 暂未接入」，不需要切换编译环境。

检测到模块后，进入 **LoRa -> 连续发送**，设备会按以下格式连续发送：

~~~text
Hello 1
Hello 2
Hello 3
...
~~~

每次发送完成后计数器递增，默认发送间隔约 1000 ms。串口会输出 TX 内容和完成计数。另一台设备进入 **LoRa -> 接收监视** 后，可以看到接收到的内容、RSSI 和 SNR。

当前默认参数：

~~~text
Frequency: 868.0 MHz
Bandwidth: 125.0 kHz
Spreading factor: SF10
Coding rate: 4/6
Sync word: 0x12
TX power: 22 dBm
Preamble: 15
CRC: disabled
~~~

收发两台设备必须使用相同的频率、带宽、扩频因子、编码率、同步字和 CRC 设置。LoRa 页面离开后会停止当前收发任务。

### 9. 音频和网络电台

- **音频 -> 麦克风音量**：进入页面后初始化 I2S 并显示左右声道音量，退出页面后释放 I2S。
- **音频 -> 扬声器测试**：执行扬声器测试。
- **音频 -> 输入按键测试**：显示 BOOT 和 TOUCH 输入状态。
- **网络电台**：选择电台后使用 WiFi 播放 MP3 流；页面显示电台、流标题、播放状态和音量。离开网络电台页面后停止播放。

### 10. 编译、烧录和串口

Factory_Astra 已经通过 platformio.ini 的 src_dir 指向 examples/AstraPort，推荐使用 T-Glass 环境。源码目录名保留为 `examples/AstraPort`，以兼容现有内部类名和模型链接符号：

~~~powershell
pio run -e T-Glass
pio run -e T-Glass -t upload
pio device monitor -b 115200
~~~

也可以在 PlatformIO IDE 中选择 T-Glass 环境执行 Build、Upload 和 Monitor。Factory_Astra 环境也保留在 platformio.ini 中，可使用 `pio run -e Factory_Astra`。

手势识别使用 `third_party/esp-dl` 下固定版本的 ESP-DL 源码。PlatformIO 会在预编译阶段检查依赖；如果用户下载的是 GitHub ZIP，缺少的 ESP-DL 源码会自动下载并准备，普通 Git 克隆仍然可以使用 `git submodule update --init --recursive` 初始化子模块。手势检测模型和手势分类模型会通过 board_build.embed_files 嵌入固件，不要删除或重命名 examples/AstraPort/models 下的模型文件。

WiFi 支持以下两组编译宏。Factory_Astra 默认使用当前示例中的占位值，也可以在本地 build_flags 中覆盖：

~~~cpp examples\AstraPort\AstraGlassServices.h
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
#define WIFI_SSID2 "YOUR_WIFI_SSID_2"
#define WIFI_PASSWORD2 "YOUR_WIFI_PASSWORD_2"
~~~

程序启动时先连接第一组，连接失败后每 30 秒切换到另一组；已经连接的 WiFi 断开后也会继续轮换尝试。建议在本地环境中设置自己的网络名称和密码，不要将真实密码提交到仓库。串口速率为 115200。

### 11. 常见问题

- **WiFi 未连接**：检查编译配置中的 SSID 和密码，观察顶部 WiFi 图标、网络状态页和串口输出；程序会自动定时重连。
- **图传没有地址**：确认 WiFi 已连接，并且当前停留在“相机 -> 图传推流”页面。
- **3D 手势无法启动**：先退出图传页面，确认手势开关已开启，并保证设备有足够连续 PSRAM。图传和手势识别不会并行运行。
- **LoRa 收不到**：确认两台设备使用相同的 LoRa 参数、天线连接正常，并让发送端进入连续发送、接收端进入接收监视。
- **画面偏移或太暗**：使用“设备 -> 屏幕校准”和“设备 -> 亮度”修正，校准保存后会写入 Preferences。

### 12. 目录结构

~~~text
examples/AstraPort/
├── camera/
│   ├── CameraWebServer/    JPEG 网页、截图和 MJPEG 推流
│   └── Gesture3D/          ESP-DL 手势识别和 3D 渲染
├── game/                   恐龙跳一跳游戏逻辑和渲染
├── models/                 手势检测与分类模型
├── AstraPort.ino           程序入口
├── AstraPortModel.cpp      菜单树
├── AstraGlassServices.cpp  WiFi、相机、音频、LoRa 和设置服务
└── platformio_src.py       Factory_Astra 编译源文件配置
~~~

平台默认环境为 `T-Glass`，默认源码目录为 `examples/AstraPort`。因此直接执行 `pio run`，或在 PlatformIO IDE 中直接点击 Build/Upload，编译的就是 AstraPort 固件；LoRa 是否可用由设备启动时自动检测决定。`Factory_Astra` 环境仅为兼容旧流程而保留，通常不需要选择。

## Factory_Astra 与 ESP-DL

`examples/AstraPort` 使用 Espressif ESP-DL 进行手部检测和手势分类。ESP-DL 是源码依赖，不只是一个库头文件：预编译脚本会运行 `examples/AstraPort/platformio_src.py`，调用 `scripts/ensure_espdl.py`，并执行 ESP-DL 的 `compile_finalize.py`，在 `.pio/build/<environment>/espdl_generated` 下生成所需文件。

仓库将构建所使用的固定版本 ESP-DL 注册为子模块：

```text
third_party/esp-dl/
└── esp-dl/
    ├── cmake/compile_finalize.py
    ├── CMakeLists.txt
    └── fbs_loader/lib/esp32s3/libfbs_model.a
```

### 克隆并初始化 ESP-DL

正常使用 Git 检出仓库时，请使用递归克隆：

```bash
git clone --recurse-submodules https://github.com/Xinyuan-LilyGO/T-Glass-V3.git
cd T-Glass-V3
```

如果仓库已经克隆，请从仓库根目录初始化或修复子模块：

```bash
git submodule sync --recursive
git submodule update --init --recursive
```

在 PowerShell 中，使用以下命令检查 AstraPort 构建所需的两个文件：

```powershell
Test-Path .\third_party\esp-dl\esp-dl\cmake\compile_finalize.py
Test-Path .\third_party\esp-dl\esp-dl\fbs_loader\lib\esp32s3\libfbs_model.a
```

两个命令都必须输出 `True`。

### ZIP 下载和 `compile_finalize.py` 错误

GitHub ZIP 下载不包含有效的子模块内容。在这种情况下，AstraPort 预编译脚本会自动从 GitHub 下载固定版本的 ESP-DL 压缩包，并准备 `third_party/esp-dl`。因此，首次构建需要能够访问 GitHub 的网络连接。如果需要替换不完整的目录，脚本会保留其备份；不要在仓库旁边复制随机的 `esp-dl-master` 目录，也不要重命名嵌套的 `esp-dl` 目录。

以下错误表示 ESP-DL 目录缺失或不完整：

```text
can't open file ...third_party/esp-dl/esp-dl/cmake/compile_finalize.py
```

从仓库根目录修复后再次构建：

```bash
git submodule update --init --recursive --force
```

如果检出内容仍然包含不完整的子模块，只重新初始化该子模块后重试：

```bash
git submodule deinit -f -- third_party/esp-dl
git submodule update --init --recursive
```

PlatformIO 预编译脚本必须使用本仓库自己的 `examples/AstraPort/platformio_src.py` 运行，并且必须将 ESP-DL 解析为本仓库内的 `third_party/esp-dl`。不要恢复旧的外部同级目录路径或依赖特定机器的 ESP-DL 路径。

### Python 版本

PlatformIO 和 ESP-DL 准备步骤使用 Python **3.10 到 3.14**。Python 3.9 不受支持。GitHub Actions 工作流使用 Python 3.11。如果 CI 或 PlatformIO 报告 `Current Python version: 3.9.x`，请安装受支持的 Python 版本，并在再次运行 `pio run` 前重新创建或更新 PlatformIO 环境。

### ESP-DL 运行时内存失败

如果编译成功，但进入 3D 手势识别页面后打印类似以下错误并重启：

```text
Input cap=0x400 can not allocate with MALLOC_CAP_SIMD
Failed to alloc ... PSRAM
largest available PSRAM block size ...
MemoryManagerGreedy: root_alloc failed
```

这属于连续 PSRAM 或运行时内存问题，不是缺少 `compile_finalize.py`。相机网页推流和 ESP-DL 手势推理不能同时占用相机及模型内存。进入 Gesture3D 前先退出图传推流；当手势识别占用相机时，Factory_Astra 会停止网页服务器并延后 WiFi 重连。分配失败后，在再次尝试前重启设备，以释放碎片化的 PSRAM。请保持 ESP32-S3 开发板配置、QSPI PSRAM 设置、固定版本的 PlatformIO 平台，以及 `examples/AstraPort/models` 下的两个 `.espdl` 模型文件不变。

`.espdl` 模型文件通过 `board_build.embed_files` 嵌入固件，与 ESP-DL 源码子模块相互独立。不要删除或重命名 `examples/AstraPort/models/hand_detect.espdl` 或 `examples/AstraPort/models/hand_gesture_cls.espdl`。
