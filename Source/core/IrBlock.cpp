#include "core/IrBlock.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace namevo::core
{
void IrBlock::prepare(double sample_rate, int max_block_size)
{
  sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
  max_block_size_ = std::max(1, max_block_size);

  level_gain_.prepare(sample_rate_, 10.0);
  mute_gain_.prepare(sample_rate_, 10.0);
  mix_.prepare(sample_rate_, 10.0);
  delay_samples_.prepare(sample_rate_, 15.0);

  level_gain_.reset(db_to_gain(params_.level_db));
  mute_gain_.reset(params_.mute ? 0.0f : 1.0f);
  mix_.reset(std::clamp(params_.mix, 0.0f, 1.0f));
  delay_samples_.reset(static_cast<float>(std::clamp(params_.delay_ms, 0.0f, 5.0f) * 0.001 * sample_rate_));

  last_hpf_hz_ = -1.0f;
  last_lpf_hz_ = -1.0f;
  hpf_.set_coeffs(Biquad::design_bypass());
  lpf_.set_coeffs(Biquad::design_bypass());
  hpf_.reset();
  lpf_.reset();

  // Power-of-two delay ring supporting >= 10 ms at up to 192 kHz (4096 samples = 21.3 ms @ 192 kHz).
  int delay_cap = 256;
  const int needed = static_cast<int>(std::ceil(sample_rate_ * 0.010)) + 8;
  while (delay_cap < needed)
    delay_cap <<= 1;
  delay_buf_.assign(static_cast<std::size_t>(delay_cap), 0.0f);
  delay_mask_ = delay_cap - 1;
  delay_write_ = 0;

  scratch_wet_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  convolver_.reset();
}

void IrBlock::reset() noexcept
{
  convolver_.reset();
  hpf_.reset();
  lpf_.reset();
  std::fill(delay_buf_.begin(), delay_buf_.end(), 0.0f);
  delay_write_ = 0;
  level_gain_.reset(db_to_gain(params_.level_db));
  mute_gain_.reset(params_.mute ? 0.0f : 1.0f);
  mix_.reset(std::clamp(params_.mix, 0.0f, 1.0f));
  delay_samples_.reset(static_cast<float>(std::clamp(params_.delay_ms, 0.0f, 5.0f) * 0.001 * sample_rate_));
}

void IrBlock::set_ir(std::shared_ptr<const IrConvolver::PreparedIr> ir, bool crossfade) noexcept
{
  convolver_.set_ir(std::move(ir), crossfade);
}

void IrBlock::clear_ir() noexcept
{
  convolver_.clear_ir();
}

void IrBlock::set_params(const IrParams& params) noexcept
{
  params_ = params;
  level_gain_.set_target(db_to_gain(params_.level_db));
  mute_gain_.set_target(params_.mute ? 0.0f : 1.0f);
  mix_.set_target(std::clamp(params_.mix, 0.0f, 1.0f));
  const float d_samp = static_cast<float>(std::clamp(params_.delay_ms, 0.0f, 5.0f) * 0.001 * sample_rate_);
  delay_samples_.set_target(d_samp);

  if (std::abs(params_.hpf_hz - last_hpf_hz_) > 1e-3f)
  {
    last_hpf_hz_ = params_.hpf_hz;
    if (params_.hpf_hz <= 20.5f)
      hpf_.set_coeffs(Biquad::design_bypass());
    else
      hpf_.set_coeffs(Biquad::design_hpf(sample_rate_, params_.hpf_hz));
  }

  if (std::abs(params_.lpf_hz - last_lpf_hz_) > 1e-3f)
  {
    last_lpf_hz_ = params_.lpf_hz;
    if (params_.lpf_hz >= 19950.0f)
      lpf_.set_coeffs(Biquad::design_bypass());
    else
      lpf_.set_coeffs(Biquad::design_lpf(sample_rate_, params_.lpf_hz));
  }
}

float IrBlock::read_fractional_delay(float delay_samples) const noexcept
{
  // 4-point Catmull-Rom / cubic Hermite interpolation from delay_buf_.
  const float read_pos = static_cast<float>(delay_write_) - delay_samples;
  const int i1 = static_cast<int>(std::floor(read_pos));
  const float frac = read_pos - static_cast<float>(i1);

  const float y0 = delay_buf_[static_cast<std::size_t>((i1 - 1) & delay_mask_)];
  const float y1 = delay_buf_[static_cast<std::size_t>(i1 & delay_mask_)];
  const float y2 = delay_buf_[static_cast<std::size_t>((i1 + 1) & delay_mask_)];
  const float y3 = delay_buf_[static_cast<std::size_t>((i1 + 2) & delay_mask_)];

  const float c0 = y1;
  const float c1 = 0.5f * (y2 - y0);
  const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
  const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
  return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

void IrBlock::process(const float* in, float* out, int n) noexcept
{
  if (n <= 0 || !out)
    return;
  if (!in)
  {
    std::fill_n(out, n, 0.0f);
    return;
  }
  if (params_.bypass || !convolver_.has_ir())
  {
    if (!params_.bypass && params_.mute)
      std::fill_n(out, n, 0.0f);
    else if (in != out)
      std::memcpy(out, in, static_cast<std::size_t>(n) * sizeof(float));
    return;
  }

  const int chunk_cap = std::max(1, static_cast<int>(scratch_wet_.size()));
  const float polarity = params_.polarity_invert ? -1.0f : 1.0f;
  const bool use_hpf = (params_.hpf_hz > 20.5f);
  const bool use_lpf = (params_.lpf_hz < 19950.0f);

  int offset = 0;
  while (offset < n)
  {
    const int k = std::min(chunk_cap, n - offset);
    const float* src = in + offset;
    float* dst = out + offset;
    float* wet = scratch_wet_.data();

    // 1. Zero-latency partitioned FFT convolution.
    convolver_.process(src, wet, k);

    // 2. High-pass and low-pass cab filters.
    if (use_hpf)
      hpf_.process_block(wet, wet, k);
    if (use_lpf)
      lpf_.process_block(wet, wet, k);

    // 3. Fractional alignment delay, polarity, level, and dry/wet blend.
    const bool apply_delay = (delay_samples_.current() > 1e-4f || delay_samples_.is_smoothing());
    for (int i = 0; i < k; ++i)
    {
      float w = wet[i];
      if (!delay_buf_.empty())
      {
        delay_buf_[static_cast<std::size_t>(delay_write_)] = w;
        if (apply_delay)
        {
          const float d = std::max(0.0f, delay_samples_.next());
          w = (d < 1e-4f) ? w : read_fractional_delay(d);
        }
        else
        {
          (void)delay_samples_.next();
        }
        delay_write_ = (delay_write_ + 1) & delay_mask_;
      }

      const float g = level_gain_.next() * polarity;
      const float m = mix_.next();
      const float mg = mute_gain_.next();
      dst[i] = (src[i] * (1.0f - m) + (w * g) * m) * mg;
    }

    offset += k;
  }
}
} // namespace namevo::core
