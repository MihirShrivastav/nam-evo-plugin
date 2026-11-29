#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace namevo::core
{
// Power-of-two circular delay line supporting exact integer PDC delays and
// 4-point Catmull-Rom / cubic Hermite sub-sample fractional phase alignment delays.
class DelayLine
{
public:
  void prepare(int max_delay_samples)
  {
    int cap = 256;
    const int needed = std::max(16, max_delay_samples) + 8;
    while (cap < needed)
      cap <<= 1;
    buf_.assign(static_cast<std::size_t>(cap), 0.0f);
    mask_ = cap - 1;
    write_pos_ = 0;
  }

  void reset() noexcept
  {
    std::fill(buf_.begin(), buf_.end(), 0.0f);
    write_pos_ = 0;
  }

  [[nodiscard]] int max_delay() const noexcept
  {
    return mask_ > 8 ? (mask_ - 8) : 0;
  }

  // Push one sample and read exact integer delay (0 = current sample, 1 = 1 sample ago, ...).
  inline float process_integer(float x, int delay_samples) noexcept
  {
    if (buf_.empty())
      return x;
    buf_[static_cast<std::size_t>(write_pos_)] = x;
    const int d = std::clamp(delay_samples, 0, max_delay());
    const float y = buf_[static_cast<std::size_t>((write_pos_ - d) & mask_)];
    write_pos_ = (write_pos_ + 1) & mask_;
    return y;
  }

  // Push one sample and read fractional delay via 4-point cubic Hermite interpolation.
  inline float process_fractional(float x, float delay_samples) noexcept
  {
    if (buf_.empty())
      return x;
    buf_[static_cast<std::size_t>(write_pos_)] = x;
    const float d = std::clamp(delay_samples, 0.0f, static_cast<float>(max_delay()));
    float y = x;
    if (d >= 1e-4f)
    {
      const float read_pos = static_cast<float>(write_pos_) - d;
      const int i1 = static_cast<int>(std::floor(read_pos));
      const float frac = read_pos - static_cast<float>(i1);

      const float y0 = buf_[static_cast<std::size_t>((i1 - 1) & mask_)];
      const float y1 = buf_[static_cast<std::size_t>(i1 & mask_)];
      const float y2 = buf_[static_cast<std::size_t>((i1 + 1) & mask_)];
      const float y3 = buf_[static_cast<std::size_t>((i1 + 2) & mask_)];

      const float c0 = y1;
      const float c1 = 0.5f * (y2 - y0);
      const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
      const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
      y = ((c3 * frac + c2) * frac + c1) * frac + c0;
    }
    write_pos_ = (write_pos_ + 1) & mask_;
    return y;
  }

private:
  std::vector<float> buf_;
  int mask_ = 0;
  int write_pos_ = 0;
};
} // namespace namevo::core
