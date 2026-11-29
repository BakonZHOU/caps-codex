# 背光协议与兼容范围

2026-11-29 核对。以下是 Windows x64 本地插件的实现边界。

## 已实现的原生路径

### ASUS ATKACPI

使用系统现有的 `\\.\ATKACPI` 设备，调用 `DeviceIoControl`。只访问键盘亮度设备号 `0x00050021`，查询使用 `DSTS`，设置使用 `DEVS` 和 `0x80 | level`。查询必须报告设备存在、状态有效，亮度范围为 0～3，才启用该路径。

此路径无需 G-Helper。需要 ASUS 系统驱动提供设备接口并允许当前用户访问。插件不安装驱动、不启动 ASUS Optimization，也不修改颜色或模式。Fn 键由系统原有的驱动或热键程序处理，插件跟随该接口能读到的亮度变化。

本机 GA403WR 已验证查询、设置、回读、原值恢复，以及真实 MCP 的完成十闪。测试进程被提供一个没有 G-Helper 配置和日志的 APPDATA。30 秒闲置期间，CPU 时间和全部 I/O 计数增量为 0。

协议交叉依据包括 [Linux ASUS WMI 键盘亮度实现](https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/c7decec2f2d2ab0366567f9e30c0e1418cece43f/drivers/platform/x86/asus-wmi.c) 和 [G-Helper ASUS ACPI 实现](https://github.com/seerge/g-helper/blob/main/app/AsusACPI.cs)。本项目独立实现协议操作，未引入上述项目的代码或运行时。

### VIA / QMK

通过系统 HID 驱动读写 Raw HID，不需要后台服务。仅匹配 [型号识别表](via-devices.json) 中核对过的 VID/PID，并验证 Usage Page `0xFF60`、Usage `0x61`、33 字节 Windows 输入/输出报告、VIA 版本 11～13，随后读取已核对的亮度通道。匹配失败就关闭句柄。

当前识别表有 24 个型号配置，涉及 Keychron、Glorious GMMK、Drop、MonsGeek。它们的官方 VIA 配置都声明了 QMK RGB Matrix 的亮度通道 3、值 1。不同固件可能复用型号 ID，最终仍以现场握手和读值结果为准。这些键盘尚未在本机做物理灯实测。

只发送以下三个命令。

| 命令 | 用途 |
| --- | --- |
| `0x01` | 读取 VIA 协议版本 |
| `0x08, channel, 1` | 读取亮度 |
| `0x07, channel, 1, brightness` | 临时设置亮度 |

没有 EEPROM 保存、固件复位、按键映射或颜色设置。QMK 的标准 RGB Matrix 亮度处理沿用现有 hue/saturation，只改变 value。读回设备实际值后记录量化结果，避免将自身写入误认为用户调节。检测到其他亮度变化后更新上限，退出前优先保留新的用户值。

参考 [VIA v3 协议变更](https://github.com/the-via/website/blob/master/docs/v3_changes.md)、[QMK 命令定义](https://github.com/qmk/qmk_firmware/blob/master/quantum/via.h)、[QMK 临时亮度读写实现](https://github.com/qmk/qmk_firmware/blob/master/quantum/via.c) 和 [VIA 官方键盘定义](https://github.com/the-via/keyboards/tree/master/v3)。识别表逐项保存定义路径。

## 保留的可选路径

### Lenovo 白光与 Spectrum（0.3.1，待实机验证）

白光只在 Lenovo 主机上打开现有 `\\.\EnergyDrv`，使用键盘专用 IOCTL `0x83102144`。先读取能力（操作 1），要求有效位与最高档 1～3，再读取状态（操作 2），随后才允许临时设置（操作 3）。保留能力 guard 位。不安装驱动，不加载 Lenovo 软件，不使用 WMI。

Spectrum 与 VIA 共用一次 HID 枚举。在 Lenovo 主机、ITE VID `048D`、Feature 长度 960 的设备上先进行 `D1` 兼容性查询；成功后使用 `CD` 查询亮度（0～9）、`CE` 临时设置亮度。报头为 `07, command, C0, 03`。不发送 profile、RGB、灯效或保存命令。HID 模块与设备句柄只在活动期间保留。

两者共用现有亮度上限、动画、用户变化跟随及退出恢复逻辑，没有新增工作线程或闲置轮询。ASUS 机器只能验证不匹配时跳过；尚无联想实机灯效验证，不宣称覆盖全系列。

协议事实核对自 [LLT 白光接口](https://github.com/LenovoLegionToolkit-Team/LenovoLegionToolkit/blob/master/LenovoLegionToolkit.Lib/Features/WhiteKeyboardBacklight/WhiteKeyboardDriverBacklightFeature.cs)、[驱动设备与 IOCTL](https://github.com/LenovoLegionToolkit-Team/LenovoLegionToolkit/blob/master/LenovoLegionToolkit.Lib/System/Drivers.cs)、[Spectrum 报文定义](https://github.com/LenovoLegionToolkit-Team/LenovoLegionToolkit/blob/master/LenovoLegionToolkit.Lib/Native.cs) 及 [亮度读写](https://github.com/LenovoLegionToolkit-Team/LenovoLegionToolkit/blob/master/LenovoLegionToolkit.Lib/Controllers/SpectrumKeyboardBacklightController.cs)。本项目独立实现报文，不引入 LLT 代码或运行时。

四区 RGB 的公开 LLT 路径从自身设置文件获取状态，再写整套颜色、速度和效果；未找到满足本项目要求的硬件原状态读回路径，因此不启用猜测写入。品牌不同并不必然意味着协议不同，但同品牌也可能使用完全不同的控制器。当前仍未实现下表各品牌，不能把自动识别宣传成全品牌兼容。

检测到 G-Helper 正在运行，且现有 GA403WR 配置与 HID 接口可用时，自动模式优先使用已验证的 G-Helper / ROG 适配，保留固件平滑呼吸。系统只有 0～3 档可写时，原生亮度包络会呈现分档变化。VIA 键盘也受其固件量化和原有效果影响，不能仅根据协议就保证平滑。

自动选择在连接建立和首次活动时进行，后台没有周期性进程列表检查。更换控制软件后可重启 Codex 重新选择，或在 INI 中明确指定后端。

## 研究后尚未启用的路径

| 接口或品牌 | 本次结论 |
| --- | --- |
| Windows HID LampArray / Dynamic Lighting | 有统一亮度属性，但尚未验证能保持其他应用的原颜色、原效果和亮度上限，因此未启用 |
| Lenovo ThinkPad ACPI | 公开 Linux 实现有 MLCG / MLCS，但本项目没有已验证的 Windows 用户态访问路径 |
| Dell / Alienware | 存在多代 HID、SMBIOS、WMI 协议，不能仅依据 Dell 品牌选择同一报文，当前未启用 |
| HP、MSI、Razer、Corsair、Logitech | 当前没有完成满足读回、临时接管和原状态恢复要求的适配 |

微软说明 LampArray 的 `BrightnessLevel` 是整体缩放，默认值为 1.0。该值本身不足以证明已经取得另一灯控程序的完整硬件状态。[BrightnessLevel 文档](https://learn.microsoft.com/en-us/uwp/api/windows.devices.lights.lamparray.brightnesslevel) · [Dynamic Lighting 文档](https://learn.microsoft.com/en-us/windows/apps/develop/devices-sensors/lighting-dynamic-lamparray)

品牌差异可从 [ThinkPad ACPI 实现](https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/b91872c56940950a6a0852e499d249c3091d4284/drivers/platform/x86/thinkpad_acpi.c)、[Dell 键盘背光实现](https://code.googlesource.com/linux/torvalds/linux/+/4bf54e47525dcacd4c6cdd97fb5902592414dd7a/drivers/platform/x86/dell/dell-laptop.c) 及 [Alienware 多代设备协议列表](https://github.com/T-Troll/alienfx-tools/wiki/Supported-and-tested-devices-list/8dd23a2f297fbbe8cbeb1cb328cccbb666a42652) 看到。当前不加载附加内核驱动，也不通过模拟 Fn 键试探未知键盘。

## 本地验证入口

`build.cmd` 构建程序并运行解析器、状态机及亮度上限/恢复策略测试。原生程序还提供按需诊断。

```powershell
# 只查询原生后端及当前亮度
./plugin/native/CapsCodexPlugin.exe --check-native-backlight
# 只查询 VIA 匹配路径，不尝试 ASUS
./plugin/native/CapsCodexPlugin.exe --check-native-backlight --via
# 实际操作键盘，演示包络、双闪和十闪，再恢复
./plugin/native/CapsCodexPlugin.exe --preview-native-backlight
```

开发测试使用 `python tests/native_backend_test.py`。测试使用临时配置、真实 MCP 连接和 ASUS 硬件，覆盖持续等待、回答后恢复、约六秒的十闪、Caps Lock 状态保持和 30 秒闲置 CPU/I/O。Python 仅用于开发验证。
