#pragma once

#include <algorithm>
#include <cmath>

namespace namevo::core
{
// Transposed Direct Form II biquad in double precision for low-frequency stability.
// Flushes sub-1e-12 state to exact +0.0 so downstream idle-silence detection engages cleanly.
class Biquad
{
public:
  struct Coeffs
  {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0;
    double a1 = 0.0, a2 = 0.0;
  };

  void set_coeffs(const Coeffs& c) noexcept { c_ = c; }
  void reset() noexcept { s1_ = 0.0; s2_ = 0.0; }

  [[nodiscard]] bool is_silent() const noexcept
  {
    return std::abs(s1_) < 1e-12 && std::abs(s2_) < 1e-12;
  }

  inline float process_sample(float x) noexcept
  {
    const double xd = static_cast<double>(x);
    const double y = c_.b0 * xd + s1_;
    s1_ = c_.b1 * xd - c_.a1 * y + s2_;
    s2_ = c_.b2 * xd - c_.a2 * y;
    return static_cast<float>(y);
  }

  void process_block(const float* in, float* out, int n) noexcept
  {
    for (int i = 0; i < n; ++i)
      out[i] = process_sample(in[i]);
    flush_tiny_state();
  }

  void flush_tiny_state() noexcept
  {
    if (std::abs(s1_) < 1e-12) s1_ = 0.0;
    if (std::abs(s2_) < 1e-12) s2_ = 0.0;
  }

  static Coeffs design_bypass() noexcept
  {
    return {1.0, 0.0, 0.0, 0.0, 0.0};
  }

  static Coeffs design_hpf(double sample_rate, double freq_hz, double q = 0.7071067811865476) noexcept
  {
    const double sr = std::max(1000.0, sample_rate);
    const double f = std::clamp(freq_hz, 5.0, sr * 0.45);
    const double w0 = 2.0 * kPi * f / sr;
    const double cw = std::cos(w0);
    const double sw = std::sin(w0);
    const double alpha = sw / (2.0 * std::max(0.1, q));
    const double a0 = 1.0 + alpha;
    return {
      (1.0 + cw) * 0.5 / a0,
      -(1.0 + cw) / a0,
      (1.0 + cw) * 0.5 / a0,
      (-2.0 * cw) / a0,
      (1.0 - alpha) / a0
    };
  }

  static Coeffs design_lpf(double sample_rate, double freq_hz, double q = 0.7071067811865476) noexcept
  {
    const double sr = std::max(1000.0, sample_rate);
    const double f = std::clamp(freq_hz, 5.0, sr * 0.45);
    const double w0 = 2.0 * kPi * f / sr;
    const double cw = std::cos(w0);
    const double sw = std::sin(w0);
    const double alpha = sw / (2.0 * std::max(0.1, q));
    const double a0 = 1.0 + alpha;
    return {
      (1.0 - cw) * 0.5 / a0,
      (1.0 - cw) / a0,
      (1.0 - cw) * 0.5 / a0,
      (-2.0 * cw) / a0,
      (1.0 - alpha) / a0
    };
  }

  static Coeffs design_low_shelf(double sample_rate, double freq_hz, double gain_db, double q = 0.7071067811865476) noexcept
  {
    if (std::abs(gain_db) < 1e-4)
      return design_bypass();
    const double sr = std::max(1000.0, sample_rate);
    const double f = std::clamp(freq_hz, 10.0, sr * 0.45);
    const double A = std::pow(10.0, gain_db / 40.0);
    const double w0 = 2.0 * kPi * f / sr;
    const double cw = std::cos(w0);
    const double sw = std::sin(w0);
    const double alpha = sw / (2.0 * std::max(0.1, q));
    const double two_sqrtA_alpha = 2.0 * std::sqrt(A) * alpha;
    const double a0 = (A + 1.0) + (A - 1.0) * cw + two_sqrtA_alpha;
    return {
      A * ((A + 1.0) - (A - 1.0) * cw + two_sqrtA_alpha) / a0,
      2.0 * A * ((A - 1.0) - (A + 1.0) * cw) / a0,
      A * ((A + 1.0) - (A - 1.0) * cw - two_sqrtA_alpha) / a0,
      -2.0 * ((A - 1.0) + (A + 1.0) * cw) / a0,
      ((A + 1.0) + (A - 1.0) * cw - two_sqrtA_alpha) / a0
    };
  }

  static Coeffs design_high_shelf(double sample_rate, double freq_hz, double gain_db, double q = 0.7071067811865476) noexcept
  {
    if (std::abs(gain_db) < 1e-4)
      return design_bypass();
    const double sr = std::max(1000.0, sample_rate);
    const double f = std::clamp(freq_hz, 10.0, sr * 0.45);
    const double A = std::pow(10.0, gain_db / 40.0);
    const double w0 = 2.0 * kPi * f / sr;
    const double cw = std::cos(w0);
    const double sw = std::sin(w0);
    const double alpha = sw / (2.0 * std::max(0.1, q));
    const double two_sqrtA_alpha = 2.0 * std::sqrt(A) * alpha;
    const double a0 = (A + 1.0) - (A - 1.0) * cw + two_sqrtA_alpha;
    return {
      A * ((A + 1.0) + (A - 1.0) * cw + two_sqrtA_alpha) / a0,
      -2.0 * A * ((A - 1.0) + (A + 1.0) * cw) / a0,
      A * ((A + 1.0) + (A - 1.0) * cw - two_sqrtA_alpha) / a0,
      2.0 * ((A - 1.0) - (A + 1.0) * cw) / a0,
      ((A + 1.0) - (A - 1.0) * cw - two_sqrtA_alpha) / a0
    };
  }

  static Coeffs design_peaking(double sample_rate, double freq_hz, double gain_db, double q = 0.85) noexcept
  {
    if (std::abs(gain_db) < 1e-4)
      return design_bypass();
    const double sr = std::max(1000.0, sample_rate);
    const double f = std::clamp(freq_hz, 10.0, sr * 0.45);
    const double A = std::pow(10.0, gain_db / 40.0);
    const double w0 = 2.0 * kPi * f / sr;
    const double cw = std::cos(w0);
    const double sw = std::sin(w0);
    const double alpha = sw / (2.0 * std::max(0.1, q));
    const double a0 = 1.0 + alpha / A;
    return {
      (1.0 + alpha * A) / a0,
      (-2.0 * cw) / a0,
      (1.0 - alpha * A) / a0,
      (-2.0 * cw) / a0,
      (1.0 - alpha / A) / a0
    };
  }

  static Coeffs design_allpass(double sample_rate, double freq_hz, double q = 0.7071067811865476) noexcept
  {
    const double sr = std::max(1000.0, sample_rate);
    const double f = std::clamp(freq_hz, 5.0, sr * 0.45);
    const double w0 = 2.0 * kPi * f / sr;
    const double cw = std::cos(w0);
    const double sw = std::sin(w0);
    const double alpha = sw / (2.0 * std::max(0.1, q));
    const double a0 = 1.0 + alpha;
    return {
      (1.0 - alpha) / a0,
      (-2.0 * cw) / a0,
      (1.0 + alpha) / a0,
      (-2.0 * cw) / a0,
      (1.0 - alpha) / a0
    };
  }

private:
  static constexpr double kPi = 3.14159265358979323846;
  Coeffs c_{};
  double s1_ = 0.0;
  double s2_ = 0.0;
};

// Musical 3-band guitar tone EQ (Low Shelf 110 Hz, Peaking Mid 750 Hz, High Shelf 3.5 kHz).
class ThreeBandEq
{
public:
  void prepare(double sample_rate) noexcept
  {
    sr_ = std::max(1000.0, sample_rate);
    update_coeffs(true);
    reset();
  }

  void reset() noexcept
  {
    low_.reset();
    mid_.reset();
    high_.reset();
  }

  void set_gains(float bass_db, float mid_db, float treble_db) noexcept
  {
    const bool changed = (bass_db != bass_db_) || (mid_db != mid_db_) || (treble_db != treble_db_);
    bass_db_ = bass_db;
    mid_db_ = mid_db;
    treble_db_ = treble_db;
    if (changed)
      update_coeffs(false);
  }

  [[nodiscard]] bool is_flat() const noexcept
  {
    return std::abs(bass_db_) < 1e-4f && std::abs(mid_db_) < 1e-4f && std::abs(treble_db_) < 1e-4f;
  }

  [[nodiscard]] bool is_silent() const noexcept
  {
    return low_.is_silent() && mid_.is_silent() && high_.is_silent();
  }

  void process(const float* in, float* out, int n) noexcept
  {
    if (is_flat() && is_silent())
    {
      if (in != out)
      {
        for (int i = 0; i < n; ++i)
          out[i] = in[i];
      }
      return;
    }

    for (int i = 0; i < n; ++i)
    {
      float x = low_.process_sample(in[i]);
      x = mid_.process_sample(x);
      out[i] = high_.process_sample(x);
    }
    low_.flush_tiny_state();
    mid_.flush_tiny_state();
    high_.flush_tiny_state();
  }

private:
  void update_coeffs(bool force) noexcept
  {
    (void)force;
    low_.set_coeffs(Biquad::design_low_shelf(sr_, 110.0, bass_db_, 0.7071));
    mid_.set_coeffs(Biquad::design_peaking(sr_, 750.0, mid_db_, 0.85));
    high_.set_coeffs(Biquad::design_high_shelf(sr_, 3500.0, treble_db_, 0.7071));
  }

  double sr_ = 48000.0;
  float bass_db_ = 0.0f;
  float mid_db_ = 0.0f;
  float treble_db_ = 0.0f;
  Biquad low_, mid_, high_;
};

// 4th-order Linkwitz-Riley (LR4) crossover: cascading two 2nd-order Butterworth filters.
// Low + High sum with flat magnitude response across the crossover frequency.
class LinkwitzRiley4
{
public:
  void prepare(double sample_rate, double freq_hz) noexcept
  {
    sr_ = std::max(1000.0, sample_rate);
    freq_hz_ = -1.0;
    set_frequency(freq_hz);
    reset();
  }

  void set_frequency(double freq_hz) noexcept
  {
    const double clamped = std::clamp(freq_hz, 20.0, sr_ * 0.45);
    if (std::abs(clamped - freq_hz_) < 1e-6)
      return;
    freq_hz_ = clamped;
    const auto lp = Biquad::design_lpf(sr_, freq_hz_, 0.7071067811865476);
    const auto hp = Biquad::design_hpf(sr_, freq_hz_, 0.7071067811865476);
    lp1_.set_coeffs(lp);
    lp2_.set_coeffs(lp);
    hp1_.set_coeffs(hp);
    hp2_.set_coeffs(hp);
  }

  void reset() noexcept
  {
    lp1_.reset();
    lp2_.reset();
    hp1_.reset();
    hp2_.reset();
  }

  inline void process_sample(float x, float& low_out, float& high_out) noexcept
  {
    low_out = lp2_.process_sample(lp1_.process_sample(x));
    high_out = hp2_.process_sample(hp1_.process_sample(x));
  }

  void flush_tiny_state() noexcept
  {
    lp1_.flush_tiny_state();
    lp2_.flush_tiny_state();
    hp1_.flush_tiny_state();
    hp2_.flush_tiny_state();
  }

private:
  double sr_ = 48000.0;
  double freq_hz_ = 250.0;
  Biquad lp1_, lp2_, hp1_, hp2_;
};
} // namespace namevo::core
