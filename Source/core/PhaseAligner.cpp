#include "core/PhaseAligner.h"

#include <algorithm>
#include <cmath>

#include "core/Biquad.h"

namespace namevo::core
{
void CorrelationMeter::prepare(double sample_rate, double smoothing_ms) noexcept
{
  const double sr = std::max(1000.0, sample_rate);
  const double tau_samples = std::max(1.0, sr * std::max(1.0, smoothing_ms) * 0.001);
  alpha_ = 1.0 - std::exp(-1.0 / tau_samples);
  reset();
}

void CorrelationMeter::reset() noexcept
{
  ab_ = 0.0;
  aa_ = 0.0;
  bb_ = 0.0;
  corr_.store(1.0f, std::memory_order_relaxed);
}

void CorrelationMeter::process(const float* a, const float* b, int n) noexcept
{
  if (!a || !b || n <= 0)
    return;

  const double k = alpha_;
  const double one_m_k = 1.0 - k;
  double ab = ab_;
  double aa = aa_;
  double bb = bb_;

  for (int i = 0; i < n; ++i)
  {
    const double va = static_cast<double>(a[i]);
    const double vb = static_cast<double>(b[i]);
    ab = one_m_k * ab + k * (va * vb);
    aa = one_m_k * aa + k * (va * va);
    bb = one_m_k * bb + k * (vb * vb);
  }

  ab_ = ab;
  aa_ = aa;
  bb_ = bb;

  const double denom = std::sqrt(aa * bb);
  if (denom > 1e-12)
  {
    const float r = static_cast<float>(std::clamp(ab / denom, -1.0, 1.0));
    corr_.store(r, std::memory_order_relaxed);
  }
}

void PhaseCaptureBuffer::prepare(double sample_rate, double capture_ms)
{
  sample_rate_ = std::max(1000.0, sample_rate);
  capacity_ = std::max(64, static_cast<int>(std::round(sample_rate_ * std::max(10.0, capture_ms) * 0.001)));
  buf_a_.assign(static_cast<std::size_t>(capacity_), 0.0f);
  buf_b_.assign(static_cast<std::size_t>(capacity_), 0.0f);
  write_pos_ = 0;
  state_.store(static_cast<int>(State::Idle), std::memory_order_release);
}

void PhaseCaptureBuffer::reset() noexcept
{
  reset_to_idle();
}

bool PhaseCaptureBuffer::arm() noexcept
{
  int expected = static_cast<int>(State::Idle);
  if (!state_.compare_exchange_strong(expected, static_cast<int>(State::Armed),
                                      std::memory_order_acq_rel, std::memory_order_acquire))
  {
    return false;
  }
  return true;
}

void PhaseCaptureBuffer::push(const float* a, const float* b, int n) noexcept
{
  if (!a || !b || n <= 0 || capacity_ <= 0)
    return;

  int st = state_.load(std::memory_order_acquire);
  if (st == static_cast<int>(State::Armed))
  {
    write_pos_ = 0;
    st = static_cast<int>(State::Capturing);
    state_.store(st, std::memory_order_release);
  }
  if (st != static_cast<int>(State::Capturing))
    return;

  const int remaining = capacity_ - write_pos_;
  const int copy_n = std::min(n, remaining);
  for (int i = 0; i < copy_n; ++i)
  {
    const auto idx = static_cast<std::size_t>(write_pos_ + i);
    buf_a_[idx] = a[i];
    buf_b_[idx] = b[i];
  }
  write_pos_ += copy_n;

  if (write_pos_ >= capacity_)
    state_.store(static_cast<int>(State::Ready), std::memory_order_release);
}

AlignmentResult PhaseAligner::analyze_pair(const float* a,
                                           const float* b,
                                           int count,
                                           double sample_rate,
                                           float max_lag_ms,
                                           bool band_limit)
{
  AlignmentResult res{};
  if (!a || !b || count < 32 || sample_rate <= 0.0)
    return res;

  std::vector<float> fa(a, a + count);
  std::vector<float> fb(b, b + count);

  if (band_limit)
  {
    // Band-limit to 80 Hz - 1.5 kHz so fundamental & low-mid phase coherence dominates.
    const auto hpf_c = Biquad::design_hpf(sample_rate, 80.0);
    const auto lpf_c = Biquad::design_lpf(sample_rate, 1500.0);
    Biquad ha, la, hb, lb;
    ha.set_coeffs(hpf_c);
    la.set_coeffs(lpf_c);
    hb.set_coeffs(hpf_c);
    lb.set_coeffs(lpf_c);
    for (int i = 0; i < count; ++i)
    {
      const auto idx = static_cast<std::size_t>(i);
      fa[idx] = la.process_sample(ha.process_sample(fa[idx]));
      fb[idx] = lb.process_sample(hb.process_sample(fb[idx]));
    }
  }

  const int max_lag = std::clamp(
      static_cast<int>(std::ceil(std::max(0.0f, max_lag_ms) * 0.001 * sample_rate)),
      0, std::max(0, count / 2 - 2));

  // Helper: normalized cross-correlation r(lag) = <a[i], b[i + lag]> / sqrt(<a,a>*<b,b>).
  // Positive lag means b is delayed relative to a (b[i + lag] aligns with a[i]),
  // so delaying a by +lag aligns a with b.
  auto eval_corr = [&](int lag) -> double
  {
    const int i_start = std::max(0, -lag);
    const int i_end = std::min(count, count - lag);
    if (i_end - i_start < 16)
      return 0.0;

    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (int i = i_start; i < i_end; ++i)
    {
      const double va = static_cast<double>(fa[static_cast<std::size_t>(i)]);
      const double vb = static_cast<double>(fb[static_cast<std::size_t>(i + lag)]);
      ab += va * vb;
      aa += va * va;
      bb += vb * vb;
    }
    const double denom = std::sqrt(aa * bb);
    if (denom <= 1e-12)
      return 0.0;
    return std::clamp(ab / denom, -1.0, 1.0);
  };

  // Check overall energy first (avoid nonsense on silence).
  double ea = 0.0, eb = 0.0;
  for (int i = 0; i < count; ++i)
  {
    const auto idx = static_cast<std::size_t>(i);
    ea += static_cast<double>(fa[idx]) * fa[idx];
    eb += static_cast<double>(fb[idx]) * fb[idx];
  }
  if (ea <= 1e-10 || eb <= 1e-10)
    return res;

  const int num_lags = 2 * max_lag + 1;
  std::vector<double> corrs(static_cast<std::size_t>(num_lags), 0.0);

  int best_idx = max_lag;
  double best_abs = -1.0;
  for (int lag = -max_lag; lag <= max_lag; ++lag)
  {
    const double r = eval_corr(lag);
    const int idx = lag + max_lag;
    corrs[static_cast<std::size_t>(idx)] = r;
    if (std::abs(r) > best_abs)
    {
      best_abs = std::abs(r);
      best_idx = idx;
    }
  }

  const double zero_corr = corrs[static_cast<std::size_t>(max_lag)];
  const double peak_signed = corrs[static_cast<std::size_t>(best_idx)];
  const int best_lag_int = best_idx - max_lag;

  // Parabolic 3-point sub-sample peak interpolation on |r| when interior.
  double refined_lag = static_cast<double>(best_lag_int);
  double refined_abs = best_abs;
  if (best_idx > 0 && best_idx + 1 < num_lags)
  {
    const double y0 = std::abs(corrs[static_cast<std::size_t>(best_idx - 1)]);
    const double y1 = std::abs(corrs[static_cast<std::size_t>(best_idx)]);
    const double y2 = std::abs(corrs[static_cast<std::size_t>(best_idx + 1)]);
    const double denom = (y0 - 2.0 * y1 + y2);
    if (std::abs(denom) > 1e-12)
    {
      const double delta = std::clamp(0.5 * (y0 - y2) / denom, -0.5, 0.5);
      refined_lag += delta;
      refined_abs = std::clamp(y1 - 0.25 * (y0 - y2) * delta, 0.0, 1.0);
    }
  }

  res.valid = true;
  res.before_corr = static_cast<float>(zero_corr);
  res.after_corr = static_cast<float>(refined_abs);
  res.invert_polarity = (peak_signed < 0.0);

  // If refined_lag >= 0: b lags behind a -> delay Path A (delay_on_b = false).
  // If refined_lag < 0:  a lags behind b -> delay Path B (delay_on_b = true).
  if (refined_lag >= 0.0)
  {
    res.delay_on_b = false;
    res.delay_ms = static_cast<float>(refined_lag * 1000.0 / sample_rate);
  }
  else
  {
    res.delay_on_b = true;
    res.delay_ms = static_cast<float>(-refined_lag * 1000.0 / sample_rate);
  }
  res.delay_ms = std::clamp(res.delay_ms, 0.0f, std::max(0.0f, max_lag_ms));
  return res;
}
} // namespace namevo::core
