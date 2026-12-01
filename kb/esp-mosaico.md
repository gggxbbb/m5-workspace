# 乐鑫 ESP-Mosaico

资料核对日期为 2026-12-01。硬件规格、开发流程和命令来自乐鑫官方文档及上游源码。已核对官方 BSP 示例的构建记录，本机编译、实机运行和烧录待验证。

## 主机硬件

乐鑫于 2026-10-20 发布 ESP-Mosaico。主机由 CoreBoard 核心板和 BaseBoard 底板组成，两侧模块接口接在底板上。查阅引脚、接线或固件兼容性时，先核对 CoreBoard 丝印。主板有 V1.0 和 V1.2 两份官方硬件指南，配件 PCB 版本单独确认。[乐鑫发布公告](https://www.espressif.com/en/news/ESP_Mosaico_Release) · [官方硬件指南索引](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/index.html)

| 项目 | 规格 |
|---|---|
| 主控 | ESP32-S31NRV16，32 位双核 RISC-V，最高 320 MHz。支持 2.4 GHz Wi-Fi 6、Bluetooth 5.4（LE 和 BR/EDR）及 IEEE 802.15.4。[V1.2 用户指南](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html) |
| 内存与存储 | 封装内 16 MB PSRAM。板载 16 MB SPI NOR Flash 用于程序和数据，另有 1 Gbit（128 MB）SPI NAND Flash 用于资源存储。[V1.2 用户指南](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html) |
| 屏幕与输入 | 2.16 英寸 480 × 480 AMOLED，CO5300 驱动，QSPI 接口。CST9217 电容触摸控制器通过 I2C 连接，使用 CST9220 驱动。AI 按钮接 GPIO7，振动马达接 GPIO8。[V1.2 用户指南](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html) · [显示预览示例](https://github.com/esp-arduino-libs/ESP32_Display_Panel/blob/v2.0.0/examples/arduino/board/esp_mosaico/README.md) |
| 音频与传感器 | ES8311 音频编解码器、板载麦克风、NS4150B 功放和扬声器。板载 BMI270 六轴 IMU 与两颗 BMM150 三轴磁力计。[V1.2 用户指南](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html) |
| 供电 | 3.7 V、65 mAh 锂离子电池，TP4057 充电、BQ27220 电量计。支持 USB-C 供电和充电，USB-C 连接 ESP32-S31 的 USB 2.0 High-Speed OTG。[V1.2 用户指南](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html) |
| 多机交互 | 可通过磁吸组合多台主机。官方示例结合磁力计检测相邻设备和方位，通过 ESP-NOW 传输状态，可用于跨屏交互。[官方 BSP 多机示例](https://github.com/esp-mosaico/esp-mosaico-bsp#multi-device-interaction) |

### CoreBoard V1.0 与 V1.2

| 项目 | V1.0 | V1.2 |
|---|---|---|
| 屏幕复位 `LCD_RST` | GPIO42 | GPIO44 |
| 屏幕时钟 `LCD_SCL` | GPIO44 | GPIO42 |
| I2C | 板载外设和扩展模块共用 GPIO0（SDA）和 GPIO1（SCL） | 板载 I2C0 使用 GPIO56（SDA）和 GPIO3（SCL）。扩展 I2C1 使用 GPIO0 和 GPIO1 |
| 充电灯 | 充电红色，充满绿色 | 充电橙色，充满白色 |
| 状态灯 | GPIO3 可编程橙灯和 3.3 V 电源灯 | 移除可编程橙灯和 3.3 V 电源灯 |
| 音频电源 | GPIO56 独立控制编解码器电源 | 移除 GPIO56 的独立音频电源控制 |
| 模块 3.3 V 供电 | 与主控 3.3 V 供电共用电源 | 底板为模块 3.3 V 供电配有独立的降压电路 |

[V1.0 硬件版本说明](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide_v1.0.html#hardware-revision-details) · [V1.2 硬件版本说明](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html#hardware-revision-details)

官方 BSP 通过 `bsp_board_variant_get()` 读取 eFuse USER_DATA，设置对应版本的引脚。BSP 支持 V1.0 和 V1.2，源码将 V1.1 映射到 V1.2。版本未写入或超出支持范围时返回 `ESP_ERR_NOT_SUPPORTED`。单个固件需要兼容不同版本时，应通过支持相应版本的 BSP 初始化外设并检查返回值。[官方 BSP 兼容性与 API](https://github.com/esp-mosaico/esp-mosaico-bsp#compatibility)

## 扩展接口和模块

两个接口均为 2 × 10 引脚，间距 2.54 mm。安装或取下模块前先关机，插入时确认插针位置和方向。BSP 的模块管理器提供插拔检测、EEPROM 描述校验和独占管理。[官方快速入门](https://mosaico.ai/zh-hans/guide) · [官方 BSP 模块说明](https://github.com/esp-mosaico/esp-mosaico-bsp#expansion-modules)

| 接口 | 识别与资源 |
|---|---|
| 左侧 `H2` | EEPROM 地址 `0x50`，地址选择 GPIO14 拉低。GPIO33 和 GPIO34 对应 USB Serial/JTAG D− 和 D+。[左侧接口引脚表](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html#left-module-slot-h2-pins) |
| 右侧 `H1` | EEPROM 地址 `0x51`，地址选择 GPIO39 拉高。与左侧安装方向相差 180°。GPIO59 和 GPIO58 对应 UART RX0 和 TX0。GPIO49、52、54、37、40 与板载 ES8311 的 I2S 共用。使用板载扬声器或麦克风时，须将这五个引脚留给音频。[右侧接口引脚表](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html#right-module-slot-h1-pins) |
| 两侧共用 | GPIO0（SDA）和 GPIO1（SCL）。接口第 17 脚为 `5V_IN`，第 18 脚为 `5V_OUT`，第 19 脚为 `VCC_3V3`，第 20 脚为地线。GPIO60 拉低才会打开 3.3 V 和 5 V 扩展输出。[模块接口与供电](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html#module-interface) |

### 摄像头模块

- **只安装在左侧 `H2`**，按官方方向使镜头朝上、补光灯朝下。模块 PCB V1.2 使用 OV3640，默认输出 1024 × 768 UYVY，模块提供 24 MHz `XCLK`。模块 PCB V1.4 使用 SC101IOT，默认输出 1280 × 720 UYVY，模块提供 20 MHz `XCLK`。两版共用引脚分配，支持 CoreBoard V1.0 和 V1.2。[摄像头模块指南](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide_camera.html)
- 摄像头占用 DVP 时，GPIO14 切换为 DVP D4，暂停读取左侧模块 EEPROM，释放摄像头后恢复。GPIO33 用于 DVP D2，GPIO34 控制补光灯，期间左侧 USB Serial/JTAG 不可用，主机 USB-C 的 USB OTG 接口可继续使用。运行 `camera_lcd_preview` 等指定 UART 的示例时，按照该示例的 UART 说明烧录和读取日志。[摄像头使用限制](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide_camera.html#usage-limits) · [预览示例说明](https://raw.githubusercontent.com/esp-mosaico/esp-mosaico-bsp/master/examples/camera_lcd_preview/README.md)

### 多功能交互模块

左右两侧均可安装，可同时使用两块。两路输入 `KEY_L` 和 `KEY_R` 各由机械按键与电容触摸共用，可配置为按键或触摸。触摸模式下按压机械按键也会触发。模块另有 GL5506 光敏电阻、AS312 人体红外传感器、38 kHz NEC 红外发射器和六颗 WS2812 RGB LED。AT24C02 EEPROM 的模块类型为 `0x16`，左侧地址为 `0x50`，右侧为 `0x51`。原生应用可从 `interaction_board_demo` 查看两侧的引脚和模块初始化方式。[多功能交互模块指南](https://docs.espressif.com/projects/esp-dev-kits/zh_CN/latest/esp32s31/esp-mosaico/user_guide_interact.html#id13) · [官方 BSP 扩展示例](https://github.com/esp-mosaico/esp-mosaico-bsp#expansion-modules-and-provisioning)

官方 BSP 另有摇杆、ToF 测距、MLX90640 热成像、继电器和 8 × 8 RGB 点阵驱动。两侧 ToF 模块需协调 I2C 地址，共用总线上只支持一块 MLX90640 热成像模块。点阵和继电器驱动要求应用显式打开供电并管理接口占用。[官方 BSP 扩展组件](https://github.com/esp-mosaico/esp-mosaico-bsp#expansion-modules)

## 官方开发方式

### Chat Coding

使用主机上的 Mosaico-Claw 通过文字或语音创建技能、Lua 功能和自动化，无需在电脑上安装交叉编译工具。设备承载 ESP-Claw 运行时，模型请求经网络发送到配置的服务端。修改出厂主页上的原生应用时，编辑 `esp-mosaico-claw` 对应源码并重新构建。可复用的 Skills 可以包含 Lua 脚本、资源和外设依赖。[ESP-Mosaico 常见问题](https://mosaico.ai/zh-hans/faq) · [ESP-Claw](https://github.com/espressif/esp-claw) · [乐鑫发布公告](https://www.espressif.com/en/news/ESP_Mosaico_Release)

已经安装 Vibe Mode 的设备可联网进入 IDEA 下载界面，输入 `100000` 安装官方 Mosaico-Claw 应用。IDEA Center 提供可安装应用，Skills Lab 提供 ESP-Claw 中可复用的技能。[安装 IDEA 指南](https://mosaico.ai/zh-hans/guide/install) · [Mosaico-Claw 应用](https://mosaico.ai/en/software/JvgjxNa6qwuj) · [Skills Lab](https://skills-lab.esp-claw.com/)

### Vibe Coding

使用电脑上的编程代理开发嵌入式应用。官方 `esp-mosaico-vibe` 工作区提供 Python 命令入口、代理说明、项目模板和固定版本的 Utils / BSP 子模块。创建工程需要 Python 3.10 或更高版本及 Git 2.28 或更高版本。固件构建指定目标 `esp32s31`，ESP-IDF 固定为 `master` 提交 `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe`，该提交的 CMake 版本为 6.2.0。[Vibe 工作区](https://github.com/esp-mosaico/esp-mosaico-vibe#create-an-application) · [ESP-IDF 固定提交版本](https://github.com/espressif/esp-idf/blob/7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe/tools/cmake/version.cmake)

| 步骤 | 官方入口 |
|---|---|
| 创建工程 | 在 Vibe 工作区根目录运行 `git submodule update --init submodule/esp-mosaico-utils`，再运行 `python mosaico.py project init my_app`。生成的工程位于 `projects/my_app`。[创建工程](https://github.com/esp-mosaico/esp-mosaico-vibe#create-an-application) |
| 预览界面 | 运行 `git submodule update --init submodule/esp-mosaico-bsp`，激活固定版本的 ESP-IDF 环境，再运行 `idf.py -C projects/my_app -D IDF_TARGET=esp32s31 reconfigure`。使用 `python mosaico.py project sim --project projects/my_app --interactive` 运行 GSP 预览。预览编译共享的原生 C 界面代码，可在完整固件构建前验证显示和交互。[预览与安装](https://github.com/esp-mosaico/esp-mosaico-vibe#preview-and-install) |
| 安装应用 | 空白设备或尚未确认运行环境的设备，按官方流程用 `python mosaico.py recover` 准备基础固件，再运行 `python mosaico.py iris system-update --project projects/my_app`。新应用以及分区或资源有变化时使用 `system-update`。分区表和资源保持一致的纯代码改动可用 `app-update`。[预览与安装](https://github.com/esp-mosaico/esp-mosaico-vibe#preview-and-install) · [命令参考](https://raw.githubusercontent.com/esp-mosaico/esp-mosaico-vibe/main/docs/mosaico-cli.md) |
| 在设备上验证 | ESP-Iris 提供设备状态、日志、内存、崩溃信息和显示画面。用 `python mosaico.py iris run --project projects/my_app` 启动开发网关并取得 Web Workbench 地址。[Vibe 工作区](https://github.com/esp-mosaico/esp-mosaico-vibe#workspace-ownership) · [ESP-Iris 命令参考](https://raw.githubusercontent.com/esp-mosaico/esp-mosaico-vibe/main/docs/mosaico-cli.md) |

乐鑫也提供 ESP ZeroCode AI 网页入口，发布公告列出 ESP-Mosaico 主板和外设模拟功能。[乐鑫发布公告](https://www.espressif.com/en/news/ESP_Mosaico_Release) · [ESP ZeroCode AI](https://esp-zerocode.ai/)

### 原生 ESP-IDF

官方 `esp-mosaico-bsp` 的 `master` 分支组件清单版本为 0.2.0，要求带 `esp32s31` 支持的 ESP-IDF 6.2 或更高版本。板级公共头文件为 `bsp/esp_mosaico.h`，提供显示、触摸、音频、传感器、供电、存储和扩展管理接口。安装 ESP-IDF 后，在对应示例目录按其 README 操作。当前 BSP 的 HMI 示例用 `idf.py --preview set-target esp32s31` 选择目标，然后用 `idf.py build` 构建。将官方示例中的 `PORT` 换为主机实际识别到的串口。[BSP 组件清单](https://raw.githubusercontent.com/esp-mosaico/esp-mosaico-bsp/master/components/esp-mosaico-bsp/idf_component.yml) · [ESP32-S31 ESP-IDF 入门](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/get-started/index.html) · [HMI 示例](https://raw.githubusercontent.com/esp-mosaico/esp-mosaico-bsp/master/examples/hmi_demo/README.md)

BSP 上游使用 `espressif/idf:release-v6.2` 容器构建示例。2026-11-30 的上游构建记录显示提交 `72705d9` 的示例构建通过。[官方构建配置](https://raw.githubusercontent.com/esp-mosaico/esp-mosaico-bsp/master/.github/workflows/build-examples.yml) · [官方构建记录](https://github.com/esp-mosaico/esp-mosaico-bsp/actions/runs/46393549194)

| 示例 | 适用场景 |
|---|---|
| `hmi_demo`、`audio_loopback`、`imu_gesture` | 验证显示与触摸、麦克风到扬声器回放、BMI270 手势识别。[板载外设示例](https://github.com/esp-mosaico/esp-mosaico-bsp#board-peripherals-and-product-foundations) |
| `camera_lcd_preview`、`camera_photo_app` | 左侧摄像头的实时预览、拍照和 SPI NAND 相册。[摄像头示例](https://github.com/esp-mosaico/esp-mosaico-bsp#camera-and-ai) |
| `module_slot_scan`、`interaction_board_demo` | 检查两侧模块识别，熟悉交互模块控制和外设事件。[扩展示例](https://github.com/esp-mosaico/esp-mosaico-bsp#expansion-modules-and-provisioning) |
| `espnow_chat`、`magnetic_interaction_demo`、`dual_screen_pong` | 两台或更多主机之间的通信、磁吸位置识别和同步双屏游戏，游戏示例需两块摇杆模块。[多机示例](https://github.com/esp-mosaico/esp-mosaico-bsp#multi-device-interaction) |

出厂 Mosaico-Claw 的源码位于 `esp-mosaico-claw`。按所选源码版本的说明准备 ESP-IDF 和子模块，用 `idf.py bmgr -c ./boards -b esp_mosaico` 选择板级配置，随后构建固件。已有构建可以用 `python tools/package_irisfw.py` 打包成 ESP-Iris 的系统更新包。[Mosaico-Claw 源码与构建](https://github.com/esp-mosaico/esp-mosaico-claw#quick-start)

### Arduino、PlatformIO 与 ESP-VISION

- 乐鑫 Arduino-ESP32 4.0.0 提供 **Espressif ESP-Mosaico V1.2** 专用定义，FQBN 为 `esp32:esp32:esp_mosaico`。其引脚文件包含 V1.2 的屏幕、板载 `Wire`、扩展 `Wire1` 和 GPIO60 扩展电源定义。在 `boards.txt` 中搜索 `esp_mosaico.name` 可查看该定义。[Arduino-ESP32 4.0.0 发布页](https://github.com/espressif/arduino-esp32/releases/tag/4.0.0) · [专用板定义](https://raw.githubusercontent.com/espressif/arduino-esp32/4.0.0/boards.txt) · [V1.2 引脚文件](https://github.com/espressif/arduino-esp32/blob/4.0.0/variants/esp_mosaico/pins_arduino.h)
- 2026-12-01 本机使用 `m5stack:esp32` 3.3.8，`arduino-cli board listall Mosaico` 未列出板型。要在本机使用专用板型，安装乐鑫的 `esp32:esp32` 4.0.0，再检查板型列表。[Arduino-ESP32 官方安装指南](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html#installing-using-arduino-ide)
- 乐鑫 `ESP32_Display_Panel` v2.0.0 提供 ESP-Mosaico 屏幕预览示例。该示例指定 Arduino-ESP32 4.0.0 的 `ESP32S31 Dev Module`，由自身代码读取 eFuse 后初始化 V1.0 或 V1.2 引脚。示例可用色条、亮度和串口触摸坐标检查显示与触摸。自编 V1.2 程序可使用专用板型的引脚定义。[Arduino 显示预览示例](https://github.com/esp-arduino-libs/ESP32_Display_Panel/blob/v2.0.0/examples/arduino/board/esp_mosaico/README.md)
- PlatformIO 官方 `espressif32` v9.0.0 的 ESP32-S31 支持仍在开发中，项目成员在 2026-11-30 确认该版本未纳入 S31。[PlatformIO v9.0.0 发布页](https://github.com/platformio/platform-espressif32/releases/tag/v9.0.0) · [ESP32-S31 支持进度](https://github.com/platformio/platform-espressif32/issues/1777#issuecomment-7276093582)
- ESP-VISION 是乐鑫面向视觉应用的入口，官方目标列表包含 `ESP32-S31-MOSAICO`。支持 MicroPython，以及摄像头、图像处理、触摸显示、ESP-DL 和 TensorFlow Lite 等功能，开发和烧录按该项目的独立指南操作。[ESP-VISION 支持列表](https://docs.espressif.com/projects/esp-vision/en/latest/esp32s31/target-support/index.html) · [ESP-Mosaico 常见问题](https://mosaico.ai/zh-hans/faq)

## 固件安装与恢复

| 模式 | 进入方式与用途 |
|---|---|
| 正常应用 | 按产品指南，关机后短按 POWER 启动已安装的 IDEA。应用集成并启动 ESP-Iris 时，可从电脑连接并验证应用行为。[安装 IDEA 指南](https://mosaico.ai/zh-hans/guide/install) · [Vibe 设备模式](https://raw.githubusercontent.com/esp-mosaico/esp-mosaico-vibe/main/docs/device-modes.md) |
| Vibe Mode | 运行 Flash 的 `vibe_mode` 分区中保留的基础固件，提供 Wi-Fi 配置、应用安装及 ESP-Iris 维护。产品快速入门使用关机后长按 POWER 的方式。Vibe 开发文档也列出按住 AI 再上电的方式，可在引导程序和该分区正常时选择本次启动进入 Vibe Mode。[安装 IDEA 指南](https://mosaico.ai/zh-hans/guide/install) · [Vibe 设备模式](https://raw.githubusercontent.com/esp-mosaico/esp-mosaico-vibe/main/docs/device-modes.md) |
| ROM Download Mode | 用 USB 数据线连接电脑，关机后按住 BOOT，再短按 POWER。芯片进入 ROM 下载程序，可用于首次烧录和恢复基础固件。[官方固件更新](https://mosaico.ai/zh-hans/firmware) |

**通过浏览器恢复**。先备份设备数据，更新可能清除数据。进入 ROM Download Mode 后，打开官方更新页，选择 Vibe Mode 官方固件或自定义合并 `.bin`，点击「连接设备」选择设备，再点击「开始安装」。更新期间保持 USB 连接，避免按键。截至核对日期，页面推荐 Vibe Mode `v0.4.1`。恢复完成后可到 Vibe Mode 的 IDEA 下载界面重新安装 Mosaico-Claw。[官方固件更新](https://mosaico.ai/zh-hans/firmware) · [安装 IDEA 指南](https://mosaico.ai/zh-hans/guide/install)

**通过 Vibe 命令行恢复**。`python mosaico.py recover` 写入基础固件并验证 Vibe Mode，适用于首次配置或基础固件不可用。现有应用仍可通过 ESP-Iris 访问且只需切换维护模式时，使用 `python mosaico.py iris test enter-recovery`。执行恢复时，按命令行提示确认是否要手动进入 ROM Download Mode。[Vibe 设备模式](https://raw.githubusercontent.com/esp-mosaico/esp-mosaico-vibe/main/docs/device-modes.md) · [Utils 恢复说明](https://github.com/esp-mosaico/esp-mosaico-utils#use-from-an-application-workspace)

**使用 ESP-IDF 烧录**。自建固件首次烧录时可能需要手动进入 ROM Download Mode。设备端已启用 BSP USB CDC 和自动下载时，可经主机 USB-C 使用 `idf.py -p PORT flash monitor` 进行烧录和串口调试。相关配置为 `CONFIG_BSP_USB_CONSOLE`、`CONFIG_BSP_USB_CONSOLE_AUTO_INIT` 和 `CONFIG_BSP_USB_AUTO_DOWNLOAD`。[V1.2 烧录与调试说明](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html#bsp-and-examples)
