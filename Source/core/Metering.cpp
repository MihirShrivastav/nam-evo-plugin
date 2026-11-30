#include "core/Metering.h"

#include <algorithm>
#include <cmath>

#include "core/Types.h"

namespace namevo::core
{
void LevelMeter::prepare(double sample_rate) noexcept
{
  const double sr = std::max(1000.0, sample_rate);
  // Smooth peak decay (~15 dB/s) and 300 ms RMS integration window.
  peak_decay_ = static_cast<float>(std::exp(-1.0 / (sr * 0.25)));
  rms_alpha_ = 1.0 - std::exp(-1.0 / (sr * 0.30));
  reset();
}

void LevelMeter::reset() noexcept
{
  st_l_ = {};
  st_r_ = {};
  peak_l_.store(0.0f, std::memory_order_relaxed);
  peak_r_.store(0.0f, std::memory_order_relaxed);
  tp_l_.store(0.0f, std::memory_order_relaxed);
  tp_r_.store(0.0f, std::memory_order_relaxed);
  rms_l_.store(0.0f, std::memory_order_relaxed);
  rms_r_.store(0.0f, std::memory_order_relaxed);
  clipped_.store(false, std::memory_order_relaxed);
}

float LevelMeter::eval_true_peak_4x(float y0, float y1, float y2, float y3) noexcept
{
  float peak = std::abs(y1);
  const float c0 = y1;
  const float c1 = 0.5f * (y2 - y0);
  const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
  const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

  // Evaluate 3 fractional inter-sample points at t = 0.25, 0.50, 0.75.
  constexpr float ts[3] = {0.25f, 0.50f, 0.75f};
  for (float t : ts)
  {
    const float v = ((c3 * t + c2) * t + c1) * t + c0;
    peak = std::max(peak, std::abs(v));
  }
  return peak;
}

void LevelMeter::process(const float* l, const float* r, int n) noexcept
{
  if (n <= 0)
    return;

  const float* cr = r ? r : l;
  bool hit_clip = false;

  auto update_chan = [&](ChanState& st, const float* src)
  {
    if (!src)
      return;
    for (int i = 0; i < n; ++i)
    {
      const float x = src[i];
      const float ax = std::abs(x);
      st.peak_env = std::max(ax, st.peak_env * peak_decay_);

      st.h0 = st.h1;
      st.h1 = st.h2;
      st.h2 = st.h3;
      st.h3 = x;
      const float tp = eval_true_peak_4x(st.h0, st.h1, st.h2, st.h3);
      st.tp_env = std::max(tp, st.tp_env * peak_decay_);
      if (ax >= 0.9999f || tp >= 0.9999f)
        hit_clip = true;

      st.rms_sq = (1.0 - rms_alpha_) * st.rms_sq + rms_alpha_ * (static_cast<double>(x) * x);
    }
  };

  update_chan(st_l_, l);
  update_chan(st_r_, cr);

  peak_l_.store(st_l_.peak_env, std::memory_order_relaxed);
  peak_r_.store(st_r_.peak_env, std::memory_order_relaxed);
  tp_l_.store(st_l_.tp_env, std::memory_order_relaxed);
  tp_r_.store(st_r_.tp_env, std::memory_order_relaxed);
  rms_l_.store(static_cast<float>(std::sqrt(std::max(0.0, st_l_.rms_sq))), std::memory_order_relaxed);
  rms_r_.store(static_cast<float>(std::sqrt(std::max(0.0, st_r_.rms_sq))), std::memory_order_relaxed);
  if (hit_clip)
    clipped_.store(true, std::memory_order_relaxed);
}

MeterSnapshot LevelMeter::snapshot() const noexcept
{
  MeterSnapshot s{};
  s.peak_l_db = gain_to_db(peak_l_.load(std::memory_order_relaxed));
  s.peak_r_db = gain_to_db(peak_r_.load(std::memory_order_relaxed));
  s.true_peak_l_db = gain_to_db(tp_l_.load(std::memory_order_relaxed));
  s.true_peak_r_db = gain_to_db(tp_r_.load(std::memory_order_relaxed));
  s.rms_l_db = gain_to_db(rms_l_.load(std::memory_order_relaxed));
  s.rms_r_db = gain_to_db(rms_r_.load(std::memory_order_relaxed));
  s.clipped = clipped_.load(std::memory_order_relaxed);
  return s;
}

void LufsMeter::design_k_weighting(double sample_rate) noexcept
{
  // ITU-R BS.1770-4 Stage 1 (high-shelf +4 dB @ 1681.974 Hz) and Stage 2 (RLB HPF @ 38.135 Hz).
  // Computed via bilinear transform so any host sample rate (44.1 / 48 / 96 / 192 kHz) is accurate.
  constexpr double kPi = 3.14159265358979323846;
  const double fs = std::max(8000.0, sample_rate);

  // Stage 1: Acoustic head-effect high-shelf
  {
    const double db = 3.999843853973347;
    const double f0 = 1681.974450955533;
    const double Q = 0.7071752369554196;
    const double K = std::tan(kPi * f0 / fs);
    const double Vh = std::pow(10.0, db / 20.0);
    const double Vb = std::pow(Vh, 0.4996667741545416);
    const double a0 = 1.0 + K / Q + K * K;
    Biquad::Coeffs c{};
    c.b0 = (Vh + Vb * K / Q + K * K) / a0;
    c.b1 = 2.0 * (K * K - Vh) / a0;
    c.b2 = (Vh - Vb * K / Q + K * K) / a0;
    c.a1 = 2.0 * (K * K - 1.0) / a0;
    c.a2 = (1.0 - K / Q + K * K) / a0;
    pre_l_.set_coeffs(c);
    pre_r_.set_coeffs(c);
  }

  // Stage 2: RLB high-pass
  {
    const double f0 = 38.13547087602444;
    const double Q = 0.5003270373238773;
    const double K = std::tan(kPi * f0 / fs);
    const double a0 = 1.0 + K / Q + K * K;
    Biquad::Coeffs c{};
    c.b0 = 1.0 / a0;
    c.b1 = -2.0 / a0;
    c.b2 = 1.0 / a0;
    c.a1 = 2.0 * (K * K - 1.0) / a0;
    c.a2 = (1.0 - K / Q + K * K) / a0;
    rlb_l_.set_coeffs(c);
    rlb_r_.set_coeffs(c);
  }
}

void LufsMeter::prepare(double sample_rate)
{
  sample_rate_ = std::max(8000.0, sample_rate);
  samples_per_block_ = std::max(1, static_cast<int>(std::round(sample_rate_ * 0.100)));
  design_k_weighting(sample_rate_);
  reset();
}

void LufsMeter::reset() noexcept
{
  pre_l_.reset();
  pre_r_.reset();
  rlb_l_.reset();
  rlb_r_.reset();
  block_pos_ = 0;
  block_sum_sq_ = 0.0;
  ring_energy_.fill(0.0);
  ring_pos_ = 0;
  ring_filled_ = 0;
  hist_counts_.fill(0);
  hist_energy_.fill(0.0);
  momentary_.store(-120.0f, std::memory_order_relaxed);
  short_term_.store(-120.0f, std::memory_order_relaxed);
  integrated_.store(-120.0f, std::memory_order_relaxed);
  reset_int_req_.store(false, std::memory_order_relaxed);
}

void LufsMeter::reset_integrated() noexcept
{
  reset_int_req_.store(true, std::memory_order_release);
}

void LufsMeter::finish_100ms_block() noexcept
{
  const double mean_e = block_sum_sq_ / static_cast<double>(samples_per_block_);
  block_sum_sq_ = 0.0;
  block_pos_ = 0;

  ring_energy_[static_cast<std::size_t>(ring_pos_)] = mean_e;
  ring_pos_ = (ring_pos_ + 1) % kShortTermBlocks;
  if (ring_filled_ < kShortTermBlocks)
    ++ring_filled_;

  // Momentary (400 ms = 4 overlapping 100 ms blocks).
  const int m_count = std::min(ring_filled_, kMomentaryBlocks);
  double m_sum = 0.0;
  for (int i = 0; i < m_count; ++i)
  {
    const int idx = (ring_pos_ - 1 - i + kShortTermBlocks) % kShortTermBlocks;
    m_sum += ring_energy_[static_cast<std::size_t>(idx)];
  }
  const double m_mean = m_sum / static_cast<double>(m_count);
  const float m_lufs = (m_mean > 1e-12) ? static_cast<float>(-0.691 + 10.0 * std::log10(m_mean)) : -120.0f;
  momentary_.store(m_lufs, std::memory_order_relaxed);

  // Short-term (3.0 s = 30 blocks).
  double st_sum = 0.0;
  for (int i = 0; i < ring_filled_; ++i)
    st_sum += ring_energy_[static_cast<std::size_t>(i)];
  const double st_mean = st_sum / static_cast<double>(ring_filled_);
  const float st_lufs = (st_mean > 1e-12) ? static_cast<float>(-0.691 + 10.0 * std::log10(st_mean)) : -120.0f;
  short_term_.store(st_lufs, std::memory_order_relaxed);

  // Integrated gated loudness (BS.1770-4): use 400 ms gating blocks once >= 400 ms elapsed.
  if (ring_filled_ >= kMomentaryBlocks && m_mean > 1e-12)
  {
    const double blk_lufs = -0.691 + 10.0 * std::log10(m_mean);
    if (blk_lufs > kHistMinLufs)
    {
      const int bin = std::clamp(
          static_cast<int>(std::floor((blk_lufs - kHistMinLufs) / kHistStep)),
          0, kHistBins - 1);
      hist_counts_[static_cast<std::size_t>(bin)] += 1;
      hist_energy_[static_cast<std::size_t>(bin)] += m_mean;

      // Pass 1: ungated mean above absolute threshold (-70 LUFS).
      uint64_t total_n = 0;
      double total_e = 0.0;
      for (int b = 0; b < kHistBins; ++b)
      {
        total_n += hist_counts_[static_cast<std::size_t>(b)];
        total_e += hist_energy_[static_cast<std::size_t>(b)];
      }
      if (total_n > 0 && total_e > 1e-12)
      {
        const double abs_lufs = -0.691 + 10.0 * std::log10(total_e / static_cast<double>(total_n));
        const double rel_thresh = abs_lufs - 10.0;
        const int start_bin = std::clamp(
            static_cast<int>(std::floor((rel_thresh - kHistMinLufs) / kHistStep)),
            0, kHistBins - 1);

        // Pass 2: mean above relative threshold (-10 LU).
        uint64_t rel_n = 0;
        double rel_e = 0.0;
        for (int b = start_bin; b < kHistBins; ++b)
        {
          rel_n += hist_counts_[static_cast<std::size_t>(b)];
          rel_e += hist_energy_[static_cast<std::size_t>(b)];
        }
        if (rel_n > 0 && rel_e > 1e-12)
        {
          const float int_lufs = static_cast<float>(-0.691 + 10.0 * std::log10(rel_e / static_cast<double>(rel_n)));
          integrated_.store(int_lufs, std::memory_order_relaxed);
        }
      }
    }
  }
}

void LufsMeter::process(const float* l, const float* r, int n) noexcept
{
  if (reset_int_req_.exchange(false, std::memory_order_acquire))
  {
    hist_counts_.fill(0);
    hist_energy_.fill(0.0);
    integrated_.store(-120.0f, std::memory_order_relaxed);
  }

  if (n <= 0 || !l)
    return;
  const float* cr = r ? r : l;

  for (int i = 0; i < n; ++i)
  {
    const float kl = rlb_l_.process_sample(pre_l_.process_sample(l[i]));
    const float kr = rlb_r_.process_sample(pre_r_.process_sample(cr[i]));
    block_sum_sq_ += static_cast<double>(kl) * kl + static_cast<double>(kr) * kr;
    ++block_pos_;
    if (block_pos_ >= samples_per_block_)
      finish_100ms_block();
  }
}

LufsSnapshot LufsMeter::snapshot() const noexcept
{
  return {
    momentary_.load(std::memory_order_relaxed),
    short_term_.load(std::memory_order_relaxed),
    integrated_.load(std::memory_order_relaxed)
  };
}
} // namespace namevo::core
