# Cardputer-Adv 出厂界面参考

## 官方实现

M5Stack 在产品页提供了 Cardputer-Adv 出厂固件源码。以下尺寸和颜色取自 `ADV-V0.3` 标签。官方出厂教程的实机照片显示了横向并排的 Scan、Record 和 Chat 三项，中央的 Record 图标较大。[产品规格](https://docs.m5stack.com/en/core/Cardputer-Adv) · [出厂固件版本](https://github.com/m5stack/M5Cardputer-UserDemo/tree/ADV-V0.3) · [出厂界面实机照片](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1178/cardputer_burner_factory_04.jpg)

| 元素 | 官方固件的绘制方式 |
| --- | --- |
| 屏幕分区 | 横屏为 240 × 135 像素。左侧 36 × 135 像素显示修饰键状态，右上方 204 × 26 像素显示系统状态，右下方 204 × 109 像素显示应用内容。[画布尺寸](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/hal/hal.cpp#L69-L76) · [画布位置](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/hal/hal.h#L36-L52) |
| 颜色与字体 | 主背景为炭灰色 `#333333`，系统栏为黄绿色 `#99FF00`，栏内使用黑字。应用图标底板与名称使用浅灰色 `#E6E6E6`。名称采用原尺寸的 16 像素字型 `efontCN_16`。[主题定义](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/apps/utils/theme.h#L13-L26) · [文字绘制](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/apps/app_launcher/view/menu/menu.cpp#L104-L114) |
| 应用图标与焦点 | 普通图标由 40 × 40 像素图像和 48 × 48 像素圆角底板组成。选中项移到内容区中央，图像放大到 56 × 56 像素，底板放大到 64 × 64 像素。两种尺寸均有 4 像素内边距和 8 像素圆角，应用名称位于底板下方 5 像素处并水平居中。[菜单绘制](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/apps/app_launcher/view/menu/menu.cpp#L100-L149) · [间距定义](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/apps/utils/theme.h#L19-L26) |
| 系统状态与列表焦点 | 系统栏按从左到右的顺序显示 Wi-Fi、时间和电池。键盘模式选择页另用圆角实心色块 `#69B38C` 标记当前行，所有选项都使用白字。[系统栏](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/apps/app_launcher/view/system_bar/system_bar.cpp#L66-L120) · [键盘模式选择页](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/apps/app_keyboard/select_menu.cpp#L85-L114) |

启动器直接读取实体键的位置。按左键（`,`）或上键（`;`）选择上一项，按右键（`/`）或下键（`.`）选择下一项。按回车并松开即可打开当前应用。在 Wi-Fi 扫描页单击机身 G0 按钮即可返回启动器。[菜单按键](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/apps/app_launcher/view/menu/menu.cpp#L55-L98) · [键帽映射](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/hal/keyboard/keybaord.cpp#L169-L197) · [返回操作](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/apps/app_wifi_scan/app_wifi_scan.cpp#L45-L50) · [机身按键定义](https://github.com/m5stack/M5Cardputer-UserDemo/blob/ADV-V0.3/main/hal/hal.h#L58-L60)

## 综合固件的设计取舍

- **应用列表**沿用官方横排图标、居中焦点和下方名称。综合固件在 240 像素宽的内容区内显示相邻两项，底部圆点标记选中应用的位置。
- **数据桌面**需要同时显示人数、余额、时间等读数。保留可调整的两行两列布局，用固定位置显示主要读数，通过卡片边框或反色区分焦点，使用户移动焦点时仍能原地比较读数。[桌面布局与按键约定](firmware-design.md#横屏桌面与键盘)
- **设置和文本输入**使用整行反色焦点和 16 像素中文字体。菜单中，方向键移动焦点，回车确认选择。进入文本框后，四个方向键位置恢复输入对应标点，以便填写域名和密码。[项目键盘操作](../README.md#键盘操作)
