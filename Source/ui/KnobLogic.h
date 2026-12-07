#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace namevo::ui
{
// Pure math for rotary arc knobs (JUCE-free, unit-testable).
struct KnobLogic
{
  // Vertical drag delta in design pixels -> new normalized [0, 1] value.
  static float apply_drag(float start_norm, float delta_y_px, bool fine_mode) noexcept
  {
    const float sensitivity = fine_mode ? 1200.0f : 180.0f;
    return std::clamp(start_norm - (delta_y_px / sensitivity), 0.0f, 1.0f);
  }

  // Mouse wheel deltaY (JUCE standard notch ~0.25) -> new normalized [0, 1] value.
  static float apply_wheel(float cur_norm, float wheel_delta_y, bool fine_mode) noexcept
  {
    if (std::abs(wheel_delta_y) < 1e-5f)
      return cur_norm;
    const float steps = std::clamp(wheel_delta_y / 0.25f, -3.0f, 3.0f);
    const float step_size = fine_mode ? 0.005f : 0.03f;
    return std::clamp(cur_norm + steps * step_size, 0.0f, 1.0f);
  }

  // Parses user-typed knob text (e.g. "-6.5", "2.4k", "80 Hz", "50%", "L50", "C", "-inf")
  // into a plain parameter value clamped to [min_val, max_val].
  static bool parse_value(const std::string& raw, float min_val, float max_val,
                          bool is_percent_01, bool is_pan, float& out_val) noexcept
  {
    std::string s;
    s.reserve(raw.size());
    for (unsigned char ch : raw)
    {
      if (!std::isspace(ch))
        s.push_back(static_cast<char>(std::tolower(ch)));
    }
    if (s.empty())
      return false;

    if (s == "-inf" || s == "inf")
    {
      out_val = min_val;
      return true;
    }

    if (is_pan)
    {
      if (s == "c" || s == "center" || s == "centre")
      {
        out_val = std::clamp(0.0f, min_val, max_val);
        return true;
      }
      if (s[0] == 'l' || s[0] == 'r')
      {
        const float sign = (s[0] == 'l') ? -1.0f : 1.0f;
        char* endp = nullptr;
        const float mag = std::strtof(s.c_str() + 1, &endp);
        if (endp == s.c_str() + 1 || !std::isfinite(mag))
          return false;
        const float scaled = (std::abs(mag) > 1.0f) ? (mag * 0.01f) : mag;
        out_val = std::clamp(sign * std::abs(scaled), min_val, max_val);
        return true;
      }
    }

    char* endp = nullptr;
    float v = std::strtof(s.c_str(), &endp);
    if (endp == s.c_str() || !std::isfinite(v))
      return false;

    const std::string suf(endp);
    if (!suf.empty() && suf[0] == 'k')
      v *= 1000.0f;
    else if (is_percent_01)
      v *= 0.01f;
    else if (is_pan && std::abs(v) > 1.0f)
      v *= 0.01f;

    out_val = std::clamp(v, min_val, max_val);
    return true;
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
