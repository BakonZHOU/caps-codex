# CapsCodex

Turn your **Caps Lock indicator LED** into a quiet status light for local Codex sessions. Native Windows C++, no tray icon, no network requests, no typing-state changes.

让键盘的 **Caps Lock 指示灯**显示 Codex 状态。只改灯，不切换大写状态；手动开启大写时始终优先常亮。

| 状态 | 灯效 |
| --- | --- |
| 正在处理任务，包含思考和工具执行 | 亮 800 ms、灭 1200 ms，循环 |
| 等待授权或调用提问工具 | 快速双闪，间隔后重复 |
| 一轮完成 | 闪十次，约六秒，再恢复其他任务的灯效；没有任务则熄灭 |
| Caps Lock 开启 | 常亮，暂停状态灯效果 |

多开时，由**最早开始且尚未结束的回合**决定基础灯效。任何回合提前结束，都插入一次十闪提示，然后继续剩余任务的灯效；同时完成的提示会排队。多个 MCP 连接通过共享内存与互斥锁选出唯一灯控进程，其他连接不重复操作键盘。

## 自动选择背光协议（0.3.1）

在 `%LOCALAPPDATA%\CapsCodex\settings.ini` 中设置，重启 Codex 后生效。

```ini
[lighting]
mode=backlight
backend=auto
```

`auto` 会在建立连接时检查一次 G-Helper 是否运行。G-Helper 正在运行且幻 14 的配置和接口可用时，继续使用已有的 ROG 固件呼吸适配。其他情况自动尝试 ASUS ATKACPI 原生亮度接口，再尝试联想白光驱动、Spectrum HID 和经过型号核对的 VIA/QMK HID 接口。G-Helper 作为可选适配程序，未安装也可以使用原生路径。

可将 `backend` 设为 `asus_acpi`、`lenovo`、`via` 或 `ghelper` 以指定路径。`mode=caps` 使用 Caps Lock 指示灯。当前只选择第一个符合条件的背光设备，选择结果可通过 MCP `status` 工具的 `lighting_backend` 查看。

| 路径 | 条件 | 验证情况 |
| --- | --- | --- |
| ASUS ATKACPI | ASUS 设备、系统已有 ATKACPI 驱动，亮度查询和设置受支持 | 本机 GA403WR 已独立实测，无 G-Helper 配置和日志 |
| Lenovo 白光 | Lenovo 主机、已有 EnergyDrv、能力与当前亮度查询有效 | 协议已实现，待联想实机验证 |
| Lenovo Spectrum | Lenovo 主机、ITE 048D、960 字节 Feature、兼容性握手及亮度查询成功 | 协议已实现，待联想实机验证 |
| VIA/QMK | VIA 11～13、Raw HID 接口符合要求、VID/PID 在核对表中 | 24 个识别项，涉及 Keychron、Glorious、Drop、MonsGeek，尚未实机验证 |
| G-Helper / ROG | G-Helper 运行、已验证的 GA403WR HID 接口和 Aura 快照 | 本机已实测固件呼吸和恢复 |
| Caps Lock | 标准 Windows 键盘指示灯接口 | 原有模式，跨品牌支持取决于驱动 |

原生路径直接读取当前亮度，灯效只改变亮度，不改颜色或效果模式，不写固件配置存储。呼吸包络不超过最近观察到的用户亮度。设备提供的亮度档位较少时会分档变化，只有支持细亮度值的设备才可能平滑渐变。G-Helper 路径继续使用 ROG 固件呼吸。

提问时在当前亮度和全灭之间循环双闪，回答、取消或异步提问等待满两分钟时结束。回合完成后闪十次，约六秒，再恢复原亮度。插件会识别与自身写入不同的亮度变化，并以此更新上限。若用户变化恰好等于插件当时写入的值，或其他灯控软件同时写设备，协议无法保证原子同步。

空闲时关闭设备句柄、停止定时器。原生路径不读取 G-Helper 文件，不启动华硕服务，不调用模型或互联网。设备不支持时停止动画定时器，等待后续设备事件，不持续重试。VIA 路径只使用查询版本、查询亮度、临时设置亮度三种命令，不发送保存、复位、改键命令。已知 VID/PID 仍需要成功握手，识别表不代表同型号的所有出厂固件都支持 VIA。

协议依据、型号列表和未适配的接口见 [兼容性与协议说明](docs/backlight-protocols.md) 和 [VIA 识别表](docs/via-devices.json)。

## 安装

需要 Windows 10/11 x64、本地 Codex，以及支持插件、Hooks 和 `mcp_tool` Hooks 的客户端。程序已附在仓库中，不需要编译，不依赖 Python、Node 或 .NET。

### 从 GitHub 安装

```powershell
codex plugin marketplace add BakonZHOU/caps-codex
codex plugin add caps-codex@caps-codex-local
```

重启 Codex，在 **设置 → Hooks** 中检查并信任 CapsCodex 的 **8 个钩子**（CLI 中用 `/hooks`），然后在新聊天中测试。安装插件不会自动信任钩子，本项目不会绕过这一步。

这不是把 GitHub 地址添加为“远程 MCP URL”。GitHub 存放的是**带原生本地 MCP 程序的 Codex 插件**，应通过插件市场来源安装。

### 下载包安装

下载 [0.3.1 Windows x64 安装包](https://github.com/BakonZHOU/caps-codex/releases/download/v0.3.1/CapsCodex-0.3.1-win-x64.zip)，解压后执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Install.ps1
```

该命令只在本次 PowerShell 进程中允许运行解压后的安装脚本，不改变系统执行策略。也可以检查脚本后，使用你已有的脚本执行方式运行。脚本将插件市场文件复制到 `%LOCALAPPDATA%/CapsCodex/marketplaces/0.3.1`，再调用 Codex 的标准插件安装命令。无需管理员权限，不注册 Windows 服务、计划任务或登录启动。

插件随 **Codex 对本地 MCP 插件建立连接**而启动，不要求开机常驻。最后一个连接关闭时进程退出；禁用插件后，已打开的连接可能需要关闭聊天或重启 Codex 才释放。不同客户端可能在打开聊天时才建立 MCP 连接，因此不承诺在 Codex 空白启动页就加载。

## 运行开销

以本机 GA403WR 为例，详见 [验证记录](verification.md)：

| 项目 | 0.1 独立程序 | 0.2 插件 |
| --- | ---: | ---: |
| 原生 EXE | 约 391 KiB | 约 27 KiB |
| 验证后的工作集 | 约 17.9 MiB | 约 9.5 MiB |
| 私有内存 | 约 2.46 MiB | 约 1.66 MiB |
| 日常状态文件 | 有 | 无 |
| 托盘 / 独立登录启动 | 有 | 无 |

30 秒闲置样本：新增 CPU 时间 **0 ms**；进程读、写、其他 I/O 次数和传输字节增量均为 **0**。这些是样本数据，不代表所有机器绝对零开销。

- 闲置时没有定时器、轮询、键盘句柄或 Raw Input 注册，线程阻塞等待事件。
- 不访问模型、GitHub、互联网，不发送遥测，不自行发起 MCP 请求。只响应 Codex 发来的生命周期事件；客户端主动发来的 MCP ping 仍会正常响应。
- 不写运行日志、状态文件或配置文件；诊断通过只读 `status` 工具按需返回。
- 不调用 Shell、COM、托盘、弹窗、Toast、声音、剪贴板、屏幕捕获或模拟输入接口。自动背光路径只在建立连接时读取一次进程列表，以判断 G-Helper 是否运行。
- 运行时仅按灯效边沿写键盘，重复的运行状态不会重新开灯或重置动画。不提升系统计时器精度。
- 保留锁屏、休眠和设备插拔的**接收事件**，用于恢复指示灯与兼容热插拔；这些不发送用户通知。仅在任务开始、结束或取消时，按已知 PID 清理异常退出的连接，没有后台进程轮询。
- 多个连接可以有多个很小的协议进程，但只有一个选出的进程创建隐藏事件窗口并操作键盘。不会为每次 Hook 另起辅助进程。
- 内存共享区和请求解析均有固定上限。最多 128 个活动回合、128 个排队完成提示、64 KiB 单条协议消息；超限不会继续分配内存。

Windows 自身可能加载 DLL、分页内存，Codex 也有自己的活动；这里的“不读写磁盘、不发请求”指插件没有主动的周期性文件和网络操作，不是整个系统的保证。

## 兼容性和边界

使用标准 `GUID_DEVINTERFACE_KEYBOARD` 发现键盘，只向成功支持 `IOCTL_KEYBOARD_QUERY_INDICATORS` 的物理键盘发送 `IOCTL_KEYBOARD_SET_INDICATORS`。不限制品牌或 USB VID/PID，最多匹配 32 个设备，并过滤已知远程桌面和 VHF 虚拟键盘。

**已实测：ASUS ROG Zephyrus G14 GA403WR 内置键盘。** 其他品牌、USB / PS/2 / 蓝牙键盘取决于其 Windows 驱动，不宣称全部实测兼容。驱动不支持时保持无灯效，不安装额外驱动，也不以切换真实大写状态作为替代。标准 Caps 指示灯通常只有开关，本版不调用厂商 RGB/背光私有协议。

其他限制：

- 等待提问依赖显式提问工具和授权事件，无法可靠识别普通回答末尾的自然语言问题。异步提问后如 Codex 继续工作，会恢复相应运行状态。
- 完成指 Codex 回合完成；不根据回答文字判断整个项目是否完成。
- 本机 Caps Lock 开启时跳过积压的五闪提示，避免关闭大写后重播过期提示。
- 同一用户会话中的所有已匹配物理键盘一起显示灯效，暂不提供单键盘选择界面。
- 正常断开、退出、锁屏会恢复实际大写指示。强杀、系统崩溃、驱动自行重写灯状态，无法保证清理；此时正常按 Caps Lock 可让系统重新同步。
- 仅支持 Windows x64 本地连接；不支持浏览器版 ChatGPT 或纯云端执行。

## 卸载和构建

```powershell
codex plugin remove caps-codex@caps-codex-local
codex plugin marketplace remove caps-codex-local
```

或运行包内 `Uninstall.ps1`。重启 Codex 以释放旧连接。源代码与下载目录不会被自动删除。

构建需要 MSVC x64 Build Tools 与 Windows SDK：运行 `build.cmd`。输出为 `plugin/native/CapsCodexPlugin.exe`。正式程序不使用 C++ 标准库、通用 JSON 库或 CRT 启动流程；保留 MSVC 官方栈保护支持、ASLR、DEP 和 CET 标记。代码使用 Windows SDK，无第三方源代码依赖。

验证：`test-native.cmd` 运行解析器和状态机测试；`python tests/plugin_test.py` 在真实键盘上验证 MCP、并发接替、灯效、大写状态及 30 秒闲置 CPU/I/O；`python tests/codex_plugin_test.py` 在独立 CODEX_HOME 和本地模拟服务中验证 Codex 加载插件，不调用付费模型。Python 只用于开发测试，不用于运行插件。

插件采用 `.codex-plugin/plugin.json` 兼容封装，因为本机 Codex 0.169 alpha 的实际验证显示：该格式能同时加载本地 MCP 和插件 Hooks。参考：[Codex 插件封装](https://developers.openai.com/plugins/build/plugins)、[Hooks](https://learn.chatgpt.com/docs/hooks)、[Windows 指示灯接口](https://learn.microsoft.com/en-us/windows/win32/api/ntddkbd/ni-ntddkbd-ioctl_keyboard_set_indicators)。

MIT License. Made for small, quiet, local status feedback.

本地 0.3.1 可执行文件为 37 KiB（37,888 字节）。开启 MSVC `/O1` 完整体积优化，保留栈保护、ASLR、DEP、CET。新增联想路径没有增加后台线程、闲置定时器或外部依赖。四区 RGB、其余未列品牌及 LampArray 尚未启用，不能将识别厂商等同于支持控制。
