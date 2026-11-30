#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace namevo::core
{
enum class BlockKind : uint8_t
{
  Nam = 0,
  Ir = 1,
  Gate = 2
};

enum class SplitMode : uint8_t
{
  Off = 0,
  Y = 1,
  StereoLR = 2,
  Crossover = 3
};

enum class QualityMode : uint8_t
{
  Full = 0,
  Lite = 1,
  Auto = 2
};

enum class EqPlacement : uint8_t
{
  Pre = 0,
  Post = 1
};

inline float db_to_gain(float db) noexcept
{
  if (!std::isfinite(db))
    return 0.0f;
  if (db <= -120.0f)
    return 0.0f;
  return std::pow(10.0f, db * 0.05f);
}

inline float gain_to_db(float gain) noexcept
{
  if (gain <= 1e-6f)
    return -120.0f;
  return 20.0f * std::log10(gain);
}

// Zipper-free linear parameter smoother (allocation-free, real-time safe).
class SmoothedValue
{
public:
  void prepare(double sample_rate, double ramp_ms = 10.0) noexcept
  {
    ramp_samples_ = std::max(1, static_cast<int>(std::round(sample_rate * ramp_ms * 0.001)));
    steps_left_ = 0;
    step_ = 0.0f;
  }

  void reset(float value) noexcept
  {
    current_ = value;
    target_ = value;
    step_ = 0.0f;
    steps_left_ = 0;
  }

  void set_target(float target) noexcept
  {
    if (target == target_)
      return;
    target_ = target;
    steps_left_ = ramp_samples_;
    step_ = (target_ - current_) / static_cast<float>(steps_left_);
  }

  [[nodiscard]] float next() noexcept
  {
    if (steps_left_ > 0)
    {
      current_ += step_;
      --steps_left_;
      if (steps_left_ == 0)
        current_ = target_;
    }
    return current_;
  }

  [[nodiscard]] float current() const noexcept { return current_; }
  [[nodiscard]] float target() const noexcept { return target_; }
  [[nodiscard]] bool is_smoothing() const noexcept { return steps_left_ > 0; }

private:
  float current_ = 0.0f;
  float target_ = 0.0f;
  float step_ = 0.0f;
  int ramp_samples_ = 480;
  int steps_left_ = 0;
};
} // namespace namevo::core
