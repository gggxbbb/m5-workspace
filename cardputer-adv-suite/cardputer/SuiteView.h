#pragma once

#include <M5GFX.h>
#include <SuiteDesktop.h>
#include <vector>

namespace view {

using Surface = lgfx::LGFXBase;
constexpr auto ink = lgfx::color565(22, 24, 23);
constexpr auto bg = lgfx::color565(34, 35, 34);
constexpr auto pane = lgfx::color565(53, 54, 52);
constexpr auto edge = lgfx::color565(79, 81, 77);
constexpr auto paper = lgfx::color565(230, 230, 224);
constexpr auto muted = lgfx::color565(188, 190, 181);
constexpr auto lime = lgfx::color565(153, 255, 0);
constexpr auto orange = lgfx::color565(255, 169, 89);

enum class Icon { Server, Clock, Balance, Fan, Tools, Settings, Web, Input };
inline constexpr char desktopKeys[]="Enter 打开  Opt+←→ 翻页  空格 应用";
inline constexpr char launcherKeys[]="←→ 选择  Enter 打开  Esc 返回";
inline constexpr char menuKeys[]="↑↓ 选择  Enter 打开  Esc 返回";
inline constexpr char passwordKeys[]="Enter 确认  Fn+V 显隐  Fn+Del 取消";
Icon appIcon(const char* type);
void icon(Surface& d, Icon kind, int x, int y, int size, uint16_t fg, uint16_t base);
void appTile(Surface& d, Icon kind, int x, int y, int size);
void label(Surface& d, int x, int y, int width, const char* text, uint16_t color);
void header(Surface& d, const char* title, const char* end = "", int network = -1);
void footer(Surface& d, const char* hint, bool notice = false);
void menuRow(Surface& d, int slot, const char* title, bool active, const char* value = "");
void scrollBar(Surface& d, int first, int visible, int count);
void input(Surface& d, const char* value, bool secret, bool reveal);
constexpr int appCount = sizeof(suite::cardTypes)/sizeof(suite::cardTypes[0])+1;
const char* appId(int index);
void launcher(Surface& d, int selected);
void reading(Surface& d, Icon kind, int x, int y, int w, const char* title, const char* value, bool warn=false);

struct Card {
  Icon kind;
  const char* title;
  const char* value;
  const char* detail = "";
  const char* updated = "";
  const char* flag = "";
};
void card(Surface& d, suite::Rect r, const Card& item, bool active, const std::vector<double>& trend = {});
void plot(Surface& d, int x, int y, int w, int h, const std::vector<double>& points, uint16_t color);

}  // namespace view
