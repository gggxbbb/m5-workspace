#pragma once

#include <M5GFX.h>
#include <ThrowMotion.h>
#include <cmath>
#include <cstdio>

namespace screen {

constexpr uint16_t background = 0x0863;
constexpr uint16_t ink = 0xF79E;
constexpr uint16_t muted = 0xA555;
constexpr uint16_t accent = 0x65D7;

inline void line(lgfx::LGFXBase& d, const char* text, int y, uint16_t color = ink) {
  d.setFont(&fonts::efontCN_16);
  d.setTextColor(color, background);
  d.drawString(text, 8, y);
}

inline void message(lgfx::LGFXBase& d, const char* title, const char* first,
                    const char* second, const char* hint) {
  d.fillScreen(background);
  line(d, title, 12, accent);
  d.drawFastHLine(8, 39, d.width() - 16, muted);
  line(d, first, 72);
  line(d, second, 100);
  line(d, hint, 207, muted);
}

inline void idle(lgfx::LGFXBase& d, float height) {
  char text[32];
  message(d, "模拟投掷", "引臂，按住 A", "保持静止", "B 键调整高度");
  snprintf(text, sizeof(text), "起手高 %.2f m", height);
  line(d, text, 178);
}

inline const char* limitName(throwing::Limit limit) {
  if (limit == throwing::Limit::Acceleration) return "加速度";
  if (limit == throwing::Limit::Rotation) return "转速";
  return "加速度和转速";
}

inline void distanceHeader(lgfx::LGFXBase& d, float distance) {
  char text[32];
  d.fillScreen(background);
  line(d, distance < -0.05f ? "落在起点后方" : "松键投距", 10, muted);
  d.setFont(&fonts::Font4);
  d.setTextColor(ink, background);
  snprintf(text, sizeof(text), "%.1f m", std::abs(distance));
  d.drawString(text, 8, 35);
  d.drawFastHLine(8, 74, d.width() - 16, muted);
}

inline void clipped(lgfx::LGFXBase& d, float distance, throwing::Limit limit) {
  distanceHeader(d, distance);
  line(d, "松键后超量程", 89, muted);
  line(d, limitName(limit), 116, accent);
  line(d, "最佳时机未知", 166, muted);
  line(d, "按住 A 再试", 215, muted);
}

inline void result(lgfx::LGFXBase& d, const throwing::Result& r) {
  char text[64];
  distanceHeader(d, r.actual.distance);
  line(d, "理论最远", 86, muted);
  snprintf(text, sizeof(text), "%.1f m", r.best.distance);
  d.setFont(&fonts::Font4);
  d.setTextColor(ink, background);
  d.drawString(text, 8, 111);
  const int deltaMs = static_cast<int>(std::lround((r.actual.seconds - r.best.seconds) * 100)) * 10;
  if (std::abs(deltaMs) <= 10) {
    line(d, "接近最佳时刻", 164, accent);
  } else {
    line(d, deltaMs < 0 ? "松键偏早" : "松键偏晚", 153, accent);
    snprintf(text, sizeof(text), "约 %d 毫秒", std::abs(deltaMs));
    line(d, text, 176, accent);
  }
  line(d, "按住 A 再试", 215, muted);
}

}  // namespace screen
