# StickS3 空中鼠标

先读 `README.md`。这是独立仓库，构建和测试只依赖本仓库文件与已安装的工具链。

- Arduino 工程在 `firmware/sticks3_air_mouse/`。指针、手势和连击判定在 `src/core/air_mouse.h`，硬件和画面刷新在 `src/apps/`。
- 纯逻辑测试运行 `./scripts/test.sh`，固件编译运行 `./scripts/build.sh`。只编译不会改写硬件。
- 烧录时核对目标串口，避免替换其他设备上的固件。实际按键手感和屏幕效果需要用设备确认。
- Mac 蓝牙和事件处理在 `mac/`。运行 `./scripts/build-mac.sh` 进行离线自测。保留设备绑定、授权检查和断线清理。纵向增益为横向的 1.1 倍。
- 字库在 `src/assets/`。分发时保留 `third_party/fusion-pixel/` 下的字体许可。
