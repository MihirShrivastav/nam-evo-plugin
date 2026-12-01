#pragma once

#include <array>
#include <atomic>

#include "core/Biquad.h"

namespace namevo::core
{
enum class GatePreset : uint8_t
{
  Tight = 0,   // Fast djent/metal gating (0.3 ms attack, 15 ms hold, 35 ms release)
  Natural = 1, // Musical rock/blues gating (1.0 ms attack, 60 ms hold, 140 ms release)
  Custom = 2   // User-defined hold & release
};

struct NoiseGateParams
{
  bool enabled = false;
  bool advanced_multiband = false; // false = Simple DI-sidechain gate; true = + 4-band denoiser

  // Simple gate parameters (keyed from raw pre-amp DI).
  float threshold_db = -55.0f;     // -90..-10 dB
  float hysteresis_db = 3.0f;      // 0..18 dB (Tight default)
  float range_db = -120.0f;        // -120 (hard gate -> exact +0.0f) .. 0 dB
  GatePreset preset = GatePreset::Tight;
  float hold_ms = 15.0f;           // 0..500 ms (Tight default)
  float release_ms = 35.0f;        // 5..1000 ms (Tight default)

  // Advanced 4-band denoiser parameters (Bertom-style targeted band reduction):
  // Band 0: < 120 Hz (Hum/Rumble), Band 1: 120-800 Hz (Low-Mid),
  // Band 2: 800-3500 Hz (Buzz/Hiss), Band 3: > 3500 Hz (Fizz/Air)
  std::array<float, 4> band_threshold_db = {-60.0f, -65.0f, -60.0f, -55.0f};
  float band_reduction_db = -36.0f; // max per-band attenuation (-60..0 dB)
};

struct NoiseGateTelemetry
{
  float gate_gain_db = 0.0f;                  // 0.0 dB = open, -120.0 dB = closed
  bool gate_closed = false;                   // true when outputting exact +0.0f
  std::array<float, 4> band_gr_db = {0.0f, 0.0f, 0.0f, 0.0f}; // per-band reduction (<= 0 dB)
  bool learning = false;
  float learn_progress = 0.0f;                // 0.0..1.0
  bool learn_just_finished = false;
  std::array<float, 4> learned_thresholds_db = {-60.0f, -65.0f, -60.0f, -55.0f};
};

// Smart Noise Gate with:
// 1. Simple mode: raw-DI sidechain gate with hysteresis and exact +0.0f clamp when closed
//    (automatically engages namturbo v1.2.0's idle-silence fast path).
// 2. Advanced mode: phase-compensated 4-band LR4 multiband denoiser with 1-second "Learn Noise Floor".
class NoiseGate
{
public:
  static constexpr int kNumBands = 4;

  void prepare(double sample_rate) noexcept;
  void reset() noexcept;

  void set_params(const NoiseGateParams& params) noexcept;
  [[nodiscard]] const NoiseGateParams& params() const noexcept { return params_; }

  // UI/control thread: trigger a 1-second noise floor learning pass across all 4 bands.
  void start_learn() noexcept;
  void cancel_learn() noexcept;

  // Audio thread (real-time safe: zero allocations, zero locks).
  // sc_l / sc_r: raw pre-amp DI sidechain (may equal l / r).
  void process(const float* sc_l, const float* sc_r,
               float* l, float* r,
               int n) noexcept;

  // UI thread safe.
  [[nodiscard]] NoiseGateTelemetry telemetry() const noexcept;

private:
  struct MultibandChan
  {
    LinkwitzRiley4 split_mid;  // 800 Hz
    Biquad ap_for_low;         // AP2 @ 3500 Hz (phase-aligns low half with high split)
    Biquad ap_for_high;        // AP2 @ 120 Hz  (phase-aligns high half with low split)
    LinkwitzRiley4 split_low;  // 120 Hz
    LinkwitzRiley4 split_high; // 3500 Hz

    void prepare(double sr) noexcept;
    void reset() noexcept;
    void split(float x, std::array<float, kNumBands>& bands) noexcept;
    void flush_tiny_state() noexcept;
  };

  void update_timings() noexcept;

  double sample_rate_ = 48000.0;
  NoiseGateParams params_{};

  // Sidechain guitar-band filter (100 Hz - 4.5 kHz) to prevent 50/60 Hz hum false-triggers.
  Biquad sc_hpf_;
  Biquad sc_lpf_;

  // Simple gate envelope state.
  float env_ = 0.0f;
  float gate_gain_ = 1.0f;
  bool is_open_ = true;
  int hold_counter_ = 0;

  float env_attack_ = 0.0f;
  float env_release_ = 0.0f;
  float gain_attack_ = 0.0f;
  float gain_release_ = 0.0f;
  int hold_samples_ = 0;

  // Multiband denoiser state (stereo).
  MultibandChan mb_l_;
  MultibandChan mb_r_;
  std::array<float, kNumBands> band_env_{};
  std::array<float, kNumBands> band_gain_{1.0f, 1.0f, 1.0f, 1.0f};
  float band_env_att_ = 0.0f;
  float band_env_rel_ = 0.0f;
  float band_gain_att_ = 0.0f;
  float band_gain_rel_ = 0.0f;

  // 1-second Learn Noise Floor state.
  int learn_total_samples_ = 48000;
  int learn_count_ = 0;
  std::array<double, kNumBands> learn_sum_sq_{};
  std::atomic<bool> learn_req_{false};
  std::atomic<bool> learn_active_{false};
  std::atomic<float> learn_progress_{0.0f};
  std::atomic<bool> learn_finished_{false};
  std::array<std::atomic<float>, kNumBands> learned_thresh_{};

  // Live telemetry atomics.
  std::atomic<float> out_gate_gain_db_{0.0f};
  std::atomic<bool> out_gate_closed_{false};
  std::array<std::atomic<float>, kNumBands> out_band_gr_db_{};
};
} // namespace namevo::core
