# StickS3 空中鼠标

把 StickS3 当作 Mac 的空中鼠标。固件从陀螺仪读取腕部转动，通过蓝牙把相对位移和 K1 手势交给配套的 macOS 程序。此版本使用自定义 BLE 服务，需要同时运行仓库里的 Mac 程序。

## 操作

屏幕朝上，USB 口朝电脑，先放平到显示「就绪」。左右转腕控制横移，轻抬 USB 端向上，压低向下。慢转便于微调，快转移动更远。手腕停下时光标停下，反向转动也会跟着往回走。竖起或翻面会暂停，重新放平后恢复。

| K1 操作 | Mac 上的动作 |
| --- | --- |
| 单击 / 双击 / 三击 | 左键 / 右键 / 模拟一次 Fn |
| 按住上下转动 | 滚动 |
| 按住左右转动 | 切到相邻桌面，每次按住最多切一次 |
| 静止按住约 0.65 秒后松手 | 调度中心 |
| 静止按住约 1.6 秒后松手 | 显示桌面 |

连击间隔最多 270 毫秒。单击和双击会等候下一次按键，三击只发 Fn。Fn、Control 加方向键和 F11 的实际效果取决于 Mac 的键盘和快捷键设置。

## 构建与烧录

硬件为 M5Stack StickS3，使用 8 MB Flash、8 MB PSRAM 和 240 × 135 横屏。下面的命令在仓库根目录执行。需要 Bash、C++17 编译器和 Arduino CLI。已使用 Arduino CLI 1.6.0 验证。

```sh
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@4.0.0 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib install M5Unified@0.3.1 M5GFX@0.3.1 NimBLE-Arduino@2.6.0 ArduinoJson@7.4.3
./scripts/test.sh
./scripts/build.sh
```

如果 Arduino CLI 没在 PATH 里，可以设置环境变量 `ARDUINO_CLI` 为它的可执行文件路径。使用 Arduino IDE 时打开 `firmware/sticks3_air_mouse/sticks3_air_mouse.ino`，板型参数见 `scripts/build.sh`。

烧录会替换设备上现有的整个固件并重启。先关闭串口监听，用实际端口替换下面的示例值。

```sh
arduino-cli board list
./scripts/build.sh upload /dev/cu.usbmodem101
```

## 启动 Mac 端

在 macOS 12 或更高版本上安装 Xcode 命令行工具。用 USB 线连接刚刷好的 StickS3，首次设置时只接这一台串口设备。

1. 运行 `./scripts/build-mac.sh` 编译并自测。自测仅构造事件，不发送鼠标或键盘操作。
2. 在第一个终端运行 `python3 scripts/monitor.py 90` 监听 USB 串口。在第二个终端运行 `./build/sticks3-mouse`，按提示允许蓝牙。若错过串口消息，保持监听并重启 Mac 程序。
3. 核对串口显示的 `mouse_id` 和第二个终端发出的 UUID。只有两边一致时才继续。按 Control+C 退出 Mac 程序，把下面的占位符换成刚才核对的 UUID。

```sh
./build/sticks3-mouse --bind "设备UUID"
./build/sticks3-mouse
```

4. 在「系统设置 → 隐私与安全性 → 辅助功能」允许当前的 `build/sticks3-mouse`，必要时重启该程序。放平设备，等屏幕显示「就绪」。

以后只需运行 `./build/sticks3-mouse`，按 Control+C 结束。绑定记录在本机的 `~/Library/Application Support/sticks3-mouse/mouse-device`。更换设备后重新核对并绑定。不要把绑定文件提交到仓库。

独立版有自己的 BLE 服务和绑定记录，与整合版的蓝牙桥分开使用。重新编译后若一直显示「请授权」，请检查辅助功能列表里的条目是否仍对应当前程序。

## 代码与许可

指针、手势和连击判定在 `firmware/sticks3_air_mouse/src/core/air_mouse.h`。这个独立版本源自 [stick-zz](https://github.com/zitong-zhang/stick-zz)，代码采用 [MIT 许可](LICENSE)。内置中文点阵来自缝合像素字体，许可文件见 [third_party/fusion-pixel](third_party/fusion-pixel)。
