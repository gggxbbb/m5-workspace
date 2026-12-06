# Cardputer-Adv 综合固件

首次开机可用机身键盘选择 Wi-Fi 并输入密码，也可选择「手机配网」，用手机扫描屏幕上的热点和网页二维码。连接成功并取得 IP 地址后，设备保存网络。选择「稍后设置」可直接使用桌面。

## 键盘操作

| 位置 | 操作 |
|---|---|
| 桌面 | 方向键选择卡片，回车打开详情，`Opt` 加左右方向键翻页，空格打开应用列表 |
| 桌面编辑 | `Fn+E` 打开编辑器。可添加、移动、缩放卡片，为 Minecraft 卡片选择服务器，并设置开机页 |
| 设置 | `Fn+,` 打开机身设置，`Fn+W` 打开网页管理 |
| 应用快捷键 | 默认按 `M` 打开服务器列表，`D` 查看 DeepSeek 余额，`F` 控制风扇，`U` 打开工具，`W` 打开网页管理 |
| 文本输入 | 回车确认，`Del` 删除字符，`Fn+Del` 取消，密码输入时按 `Fn+V` 切换显示 |

导航方向对应键帽上的 `;`（上）、`.`（下）、`,`（左）和 `/`（右）。编辑文字时可以输入这些标点。退出普通页面使用左上角的返回键。

## 在电脑上预览界面

Windows 预览器和固件共用 M5GFX 绘制代码、中文字库、桌面布局和焦点移动规则。窗口将 240 × 135 像素放大三倍。时钟读取电脑时间并换算为北京时间，设备卡片显示离线状态。

![首页、应用启动器、设备页与设置列表](docs/ui-overview.png)

在工作区根目录使用 Visual Studio 2022 的 C++ 工具和 CMake 构建预览器。

```powershell
cmake -S cardputer-adv-suite/tools/ui-sim -B cardputer-adv-suite/.build/ui-sim -G "Visual Studio 17 2022" -A x64
cmake --build cardputer-adv-suite/.build/ui-sim --config Release
./cardputer-adv-suite/.build/ui-sim/Release/ui-sim.exe
```

按 `F1` 至 `F4` 分别查看桌面、启动器、设置列表和密码输入框。方向键移动焦点，`Page Up` 和 `Page Down` 切换桌面页。密码输入框接受键盘输入和退格，`F5` 切换可见性。预览器只在当前窗口保存输入。运行以下命令可导出原始分辨率的 PNG，覆盖四种卡片尺寸。

```powershell
./cardputer-adv-suite/.build/ui-sim/Release/ui-sim.exe --export ./cardputer-adv-suite/.build/ui-frames
```

机身主题与图标尺寸的来源见[出厂界面参考](docs/official-ui-research.md)。

## 手机配置

在同一局域网内，按 `W` 查看网页地址和六位配对码。也可以从机身开启直连热点。网页由设备提供，支持编辑桌面、管理服务器和风扇预设、调整显示与声音，以及查看服务器的原始响应。Wi-Fi 密码及 DeepSeek 密钥可以在机身或直连热点网页输入。

在管理菜单按返回键可以关闭网页和临时热点。选择「保持管理并返回桌面」可以一边使用机身应用，一边在手机上调整配置。闲置五分钟后，设备自动关闭管理服务。

桌面由两行两列组成。Minecraft、时钟、余额和风扇卡片可选用四种尺寸，工具和设置入口各占一格。首次使用 Minecraft 时在设置里添加服务器；首次查看账户余额时录入自己的 DeepSeek API 密钥。

## 构建

从工作区根目录执行。开发板选用 `m5stack:esp32:m5stack_cardputer`，USB 使用 TinyUSB 和 CDC。依赖包括 M5Cardputer、M5Unified、M5GFX、ArduinoJson 和 NimBLE-Arduino。

```powershell
arduino-cli compile --libraries ./cardputer-adv-suite/lib --libraries ./lib --fqbn m5stack:esp32:m5stack_cardputer --board-options FlashSize=8M,PartitionScheme=default_8MB,USBMode=default,CDCOnBoot=cdc --build-path ./cardputer-adv-suite/.build/firmware ./cardputer-adv-suite/cardputer
```

桌面规则和配置校验的本机测试位于 [tools/native-test](tools/native-test)。功能范围与验收条件见[固件设计](docs/firmware-design.md)。

## 实机验证

2026 年 12 月 5 日在一台 Cardputer-Adv 上完成刷写和写入校验。设备从实体键盘扫描并连接 Wi-Fi，重启后自动连接原网络并读取保存的配置版本。

- 在局域网配对后，用 390 像素宽的浏览器页面添加时钟卡片，将其设为右半屏，保存后重新打开网页，位置和尺寸与保存值一致。设备拒绝了重叠的布局、过期的配置版本，以及局域网 HTTP 会话提交的凭据修改。
- 设备直接查询 Minecraft Java 服务器。内置网页返回了 15,999 字节的原始状态响应，包含实时人数和服务器图标。
- ESP-NOW 诊断在 Wi-Fi 联网和网页管理同时运行时发送了 12 次广播。对端接收、真实风扇控制、DeepSeek 账户余额和 Windows 实际关机需要对应设备或账户验证。

直连热点的手机配网流程尚待实测。
