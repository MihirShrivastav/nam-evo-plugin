#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>

#include "core/Types.h"

namespace namevo::core
{
// Zero-latency stereo brickwall safety limiter (-0.3 dBFS ceiling by default).
// Instant peak-stop attack guarantees output never exceeds ceiling, with smooth 50 ms release.
class SafetyLimiter
{
public:
  void prepare(double sample_rate, float ceiling_db = -0.3f) noexcept
  {
    const double sr = std::max(1000.0, sample_rate);
    release_coeff_ = static_cast<float>(std::exp(-1.0 / (sr * 0.050)));
    set_ceiling_db(ceiling_db);
    reset();
  }

  void set_enabled(bool enabled) noexcept { enabled_ = enabled; }
  [[nodiscard]] bool enabled() const noexcept { return enabled_; }

  void set_ceiling_db(float ceiling_db) noexcept
  {
    ceiling_ = db_to_gain(std::clamp(ceiling_db, -12.0f, 0.0f));
  }

  void reset() noexcept
  {
    gain_ = 1.0f;
    gr_db_.store(0.0f, std::memory_order_relaxed);
  }

  // Audio thread (zero allocations, zero locks).
  void process(float* l, float* r, int n) noexcept
  {
    if (!enabled_ || n <= 0 || !l)
    {
      gr_db_.store(0.0f, std::memory_order_relaxed);
      return;
    }

    float min_gain = 1.0f;
    float g = gain_;
    const float ceil_val = ceiling_;
    const float rel = release_coeff_;

    for (int i = 0; i < n; ++i)
    {
      const float al = std::abs(l[i]);
      const float ar = r ? std::abs(r[i]) : al;
      const float peak = std::max(al, ar);

      const float target_g = (peak > ceil_val && peak > 1e-9f) ? (ceil_val / peak) : 1.0f;
      if (target_g < g)
        g = target_g; // instant attack to protect speakers/ears
      else
        g = target_g - rel * (target_g - g);

      l[i] *= g;
      if (r)
        r[i] *= g;
      if (g < min_gain)
        min_gain = g;
    }

    gain_ = g;
    gr_db_.store(gain_to_db(min_gain), std::memory_order_relaxed);
  }

  // Negative dB value (0.0 dB = no limiting, e.g. -6.0 dB = 6 dB reduction).
  [[nodiscard]] float gain_reduction_db() const noexcept
  {
    return gr_db_.load(std::memory_order_relaxed);
  }

private:
  bool enabled_ = true;
  float ceiling_ = 0.96605f; // -0.3 dBFS
  float release_coeff_ = 0.9995f;
  float gain_ = 1.0f;
  std::atomic<float> gr_db_{0.0f};
};
} // namespace namevo::core
