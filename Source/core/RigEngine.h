#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "core/Calibration.h"
#include "core/Metering.h"
#include "core/NoiseGate.h"
#include "core/ResourceMonitor.h"
#include "core/SafetyLimiter.h"
#include "core/SignalGraph.h"
#include "core/Tuner.h"
#include "core/Types.h"

namespace namevo::core
{
struct StereoOutputParams
{
  bool enabled = false;
  float level_l_db = 0.0f;
  float level_r_db = 0.0f;
  bool mute_l = false;
  bool mute_r = false;
  bool solo_l = false;
  bool solo_r = false;
  float width = 1.0f; // 0.0 = Mono, 1.0 = True Stereo, 1.5 = Wide
  bool invert_r = false;
};

// Pure C++20, JUCE-free audio engine for NAM Evo.
// Signal path: Input -> Meter/Tuner -> Input Calib -> SignalGraph -> Output Norm -> SafetyLimiter -> Out Meters.
class RigEngine
{
public:
  RigEngine() = default;
  ~RigEngine() = default;

  RigEngine(const RigEngine&) = delete;
  RigEngine& operator=(const RigEngine&) = delete;

  void prepare(double sample_rate, int max_block_size);
  void reset() noexcept;

  // Processes stereo audio in-place (or out-of-place when in != out).
  // Real-time safe: no allocations, no locks, no I/O.
  void process(const float* in_l, const float* in_r,
               float* out_l, float* out_r,
               int num_samples) noexcept;

  // Periodic control-thread maintenance (frees retired NAM engines, runs adaptive quality).
  void service();

  // Calibration & output normalization controls.
  void set_calibration_params(const CalibrationParams& params) noexcept;
  void set_stereo_output_params(const StereoOutputParams& params) noexcept;
  void arm_match_lr() noexcept;
  [[nodiscard]] bool is_matching_lr() const noexcept { return match_lr_armed_.load(std::memory_order_relaxed); }
  bool poll_match_lr(float& out_delta_db) noexcept;
  void set_fallback_loudness_lufs(std::optional<double> lufs) noexcept;
  void update_calibration_gains() noexcept;

  [[nodiscard]] const CalibrationParams& calibration_params() const noexcept { return calib_params_; }
  [[nodiscard]] ComputedCalibration computed_calibration() const noexcept { return computed_calib_; }

  SignalGraph& graph() noexcept { return graph_; }
  const SignalGraph& graph() const noexcept { return graph_; }

  SafetyLimiter& safety_limiter() noexcept { return limiter_; }
  const SafetyLimiter& safety_limiter() const noexcept { return limiter_; }

  NoiseGate& noise_gate() noexcept { return gate_; }
  const NoiseGate& noise_gate() const noexcept { return gate_; }
  [[nodiscard]] NoiseGateTelemetry noise_gate_telemetry() const noexcept { return gate_.telemetry(); }

  Tuner& tuner() noexcept { return tuner_; }
  const Tuner& tuner() const noexcept { return tuner_; }

  LevelMeter& input_meter() noexcept { return in_meter_; }
  LevelMeter& output_meter() noexcept { return out_meter_; }
  LufsMeter& lufs_meter() noexcept { return lufs_meter_; }

  [[nodiscard]] MeterSnapshot input_meter_snapshot() const noexcept { return in_meter_.snapshot(); }
  [[nodiscard]] MeterSnapshot output_meter_snapshot() const noexcept { return out_meter_.snapshot(); }
  [[nodiscard]] LufsSnapshot lufs_snapshot() const noexcept { return lufs_meter_.snapshot(); }
  [[nodiscard]] ResourceSnapshot resource_snapshot() const noexcept { return monitor_.snapshot(); }

  [[nodiscard]] double sample_rate() const noexcept { return sample_rate_; }
  [[nodiscard]] int max_block_size() const noexcept { return max_block_size_; }
  [[nodiscard]] int latency_samples() const noexcept { return graph_.total_latency_samples(); }
  [[nodiscard]] bool cpu_supported() const noexcept { return cpu_supported_; }

  // Lock-free live input clip recorder for TONE3000 Tone2Vec "Search by Audio" (up to 10 seconds).
  void start_clip_capture() noexcept;
  std::vector<float> stop_clip_capture(double& out_sample_rate);
  [[nodiscard]] bool is_clip_recording() const noexcept { return clip_recording_.load(std::memory_order_acquire); }
  [[nodiscard]] float clip_recorded_seconds() const noexcept;

private:
  const namturbo::ModelInfo* primary_model_info() const noexcept;

  double sample_rate_ = 48000.0;
  int max_block_size_ = 512;
  bool cpu_supported_ = false;

  CalibrationParams calib_params_{};
  std::optional<double> fallback_loudness_lufs_;
  ComputedCalibration computed_calib_{};
  SmoothedValue in_calib_gain_;
  SmoothedValue in_calib_gain_r_;
  SmoothedValue out_norm_gain_;
  StereoOutputParams stereo_out_{};
  SmoothedValue st_gain_l_;
  SmoothedValue st_gain_r_;
  SmoothedValue st_width_;

  // Lock-free 400 ms RMS L/R auto-match accumulator.
  std::atomic<bool> match_lr_armed_{false};
  std::atomic<bool> match_lr_ready_{false};
  std::atomic<float> match_lr_delta_db_{0.0f};
  double match_sum_sq_l_ = 0.0;
  double match_sum_sq_r_ = 0.0;
  int match_samples_ = 0;

  SignalGraph graph_;
  NoiseGate gate_;
  SafetyLimiter limiter_;
  LevelMeter in_meter_;
  LevelMeter out_meter_;
  LufsMeter lufs_meter_;
  Tuner tuner_;
  ResourceMonitor monitor_;

  std::vector<float> tmp_l_;
  std::vector<float> tmp_r_;

  // Pre-allocated lock-free clip capture buffer (10 s mono at host sample rate).
  std::vector<float> clip_buf_;
  std::atomic<bool> clip_recording_{false};
  std::atomic<std::size_t> clip_write_pos_{0};
};
} // namespace namevo::core
