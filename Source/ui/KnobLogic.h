#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace namevo::ui
{
// Pure math for rotary arc knobs (JUCE-free, unit-testable).
struct KnobLogic
{
  // Vertical drag delta in design pixels -> new normalized [0, 1] value.
  static float apply_drag(float start_norm, float delta_y_px, bool fine_mode) noexcept
  {
    const float sensitivity = fine_mode ? 700.0f : 180.0f;
    return std::clamp(start_norm - (delta_y_px / sensitivity), 0.0f, 1.0f);
  }

  static std::string format_db(float db)
  {
    char buf[32];
    if (db <= -119.5f)
      return "-INF";
    std::snprintf(buf, sizeof(buf), "%+.1f dB", static_cast<double>(db));
    return buf;
  }

  static std::string format_hz(float hz)
  {
    char buf[32];
    if (hz >= 1000.0f)
      std::snprintf(buf, sizeof(buf), "%.2f kHz", static_cast<double>(hz) * 0.001);
    else
      std::snprintf(buf, sizeof(buf), "%.0f Hz", static_cast<double>(hz));
    return buf;
  }

  static std::string format_ms(float ms)
  {
    char buf[32];
    if (ms < 10.0f)
      std::snprintf(buf, sizeof(buf), "%.2f ms", static_cast<double>(ms));
    else
      std::snprintf(buf, sizeof(buf), "%.0f ms", static_cast<double>(ms));
    return buf;
  }

  static std::string format_pct(float norm01)
  {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.0f%%", static_cast<double>(norm01) * 100.0);
    return buf;
  }

  static std::string format_pan(float pan)
  {
    if (std::abs(pan) < 0.02f)
      return "C";
    char buf[32];
    const int pct = static_cast<int>(std::lround(std::abs(pan) * 100.0f));
    std::snprintf(buf, sizeof(buf), "%s%d", pan < 0.0f ? "L" : "R", pct);
    return buf;
  }
};
} // namespace namevo::ui
