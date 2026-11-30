#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "core/Biquad.h"

namespace namevo::core
{
struct MeterSnapshot
{
  float peak_l_db = -120.0f;
  float peak_r_db = -120.0f;
  float true_peak_l_db = -120.0f;
  float true_peak_r_db = -120.0f;
  float rms_l_db = -120.0f;
  float rms_r_db = -120.0f;
  bool clipped = false;
};

// Real-time stereo Peak, RMS, 4x cubic-Hermite True Peak, and clip-latch meter.
class LevelMeter
{
public:
  void prepare(double sample_rate) noexcept;
  void reset() noexcept;
  void reset_clip() noexcept { clipped_.store(false, std::memory_order_relaxed); }

  // Audio thread (zero allocations, zero locks).
  void process(const float* l, const float* r, int n) noexcept;

  // UI thread safe.
  [[nodiscard]] MeterSnapshot snapshot() const noexcept;

private:
  struct ChanState
  {
    float h0 = 0.0f, h1 = 0.0f, h2 = 0.0f, h3 = 0.0f;
    float peak_env = 0.0f;
    float tp_env = 0.0f;
    double rms_sq = 0.0;
  };

  static float eval_true_peak_4x(float y0, float y1, float y2, float y3) noexcept;

  float peak_decay_ = 0.9995f;
  double rms_alpha_ = 0.001;
  ChanState st_l_{};
  ChanState st_r_{};

  std::atomic<float> peak_l_{0.0f};
  std::atomic<float> peak_r_{0.0f};
  std::atomic<float> tp_l_{0.0f};
  std::atomic<float> tp_r_{0.0f};
  std::atomic<float> rms_l_{0.0f};
  std::atomic<float> rms_r_{0.0f};
  std::atomic<bool> clipped_{false};
};

struct LufsSnapshot
{
  float momentary_lufs = -120.0f;   // 400 ms window
  float short_term_lufs = -120.0f;  // 3.0 s window
  float integrated_lufs = -120.0f;  // BS.1770-4 gated integrated
};

// ITU-R BS.1770-4 K-weighted stereo loudness meter (Momentary, Short-Term, and gated Integrated).
class LufsMeter
{
public:
  void prepare(double sample_rate);
  void reset() noexcept;
  void reset_integrated() noexcept;

  // Audio thread (zero allocations, zero locks).
  void process(const float* l, const float* r, int n) noexcept;

  // UI thread safe.
  [[nodiscard]] LufsSnapshot snapshot() const noexcept;

private:
  void design_k_weighting(double sample_rate) noexcept;
  void finish_100ms_block() noexcept;

  static constexpr int kShortTermBlocks = 30; // 30 x 100 ms = 3.0 s
  static constexpr int kMomentaryBlocks = 4;  //  4 x 100 ms = 400 ms
  // Histogram for gated integrated loudness: -70.0 LUFS to +10.0 LUFS in 0.1 LU bins (801 bins).
  static constexpr int kHistBins = 801;
  static constexpr double kHistMinLufs = -70.0;
  static constexpr double kHistStep = 0.1;

  double sample_rate_ = 48000.0;
  int samples_per_block_ = 4800; // 100 ms
  int block_pos_ = 0;
  double block_sum_sq_ = 0.0;

  Biquad pre_l_, pre_r_;
  Biquad rlb_l_, rlb_r_;

  std::array<double, kShortTermBlocks> ring_energy_{};
  int ring_pos_ = 0;
  int ring_filled_ = 0;

  // Integrated loudness histogram (exact BS.1770-4 absolute -70 LUFS + relative -10 LU gating,
  // zero dynamic memory growth even over multi-hour sessions).
  std::array<uint64_t, kHistBins> hist_counts_{};
  std::array<double, kHistBins> hist_energy_{};

  std::atomic<float> momentary_{-120.0f};
  std::atomic<float> short_term_{-120.0f};
  std::atomic<float> integrated_{-120.0f};
  std::atomic<bool> reset_int_req_{false};
};
} // namespace namevo::core
