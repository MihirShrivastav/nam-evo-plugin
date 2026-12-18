#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include <namturbo/model.h>
#include <namturbo/processor.h>

#include "core/Biquad.h"
#include "core/Types.h"

namespace namevo::core
{
struct NamParams
{
  bool bypass = false;
  float input_gain_db = 0.0f;      // -24..+24 dB
  bool tight_hpf_enabled = false;
  float tight_hpf_hz = 80.0f;      // 20..200 Hz
  EqPlacement eq_placement = EqPlacement::Post;
  float bass_db = 0.0f;            // -12..+12 dB
  float mid_db = 0.0f;             // -12..+12 dB
  float treble_db = 0.0f;          // -12..+12 dB
  float output_level_db = 0.0f;    // -24..+24 dB
  bool mute = false;
  namturbo::Oversampling oversampling = namturbo::Oversampling::Off;
  QualityMode quality = QualityMode::Full;
};

// Mono NAM processing block wrapping namturbo::Processor with pre-amp tight HPF,
// Pre/Post 3-band EQ, smoothed input/output gain, and lock-free live model swapping.
class NamBlock
{
public:
  NamBlock() = default;
  ~NamBlock() = default;

  NamBlock(const NamBlock&) = delete;
  NamBlock& operator=(const NamBlock&) = delete;

  // Control thread (not concurrent with process).
  void prepare(double sample_rate, int max_block_size);
  void reset() noexcept;

  // Initial or offline model load (control thread, not concurrent with process).
  // Rebuilds and prepares the underlying namturbo::Processor.
  void set_model(std::shared_ptr<const namturbo::Model> model,
                 namturbo::Oversampling os = namturbo::Oversampling::Off,
                 QualityMode quality = QualityMode::Full);

  void clear_model() noexcept;

  // Live gapless swap while audio is running (control/worker thread).
  // Requires a model with the same native sample rate as the currently prepared processor.
  [[nodiscard]] namturbo::SwapTicket prepare_model_swap(std::shared_ptr<const namturbo::Model> model,
                                                        namturbo::Variant variant);
  bool commit_model_swap(namturbo::SwapTicket&& ticket);

  // Periodic maintenance on control/worker thread (frees retired engines, drives adaptive mode).
  void service();

  // Live oversampling / quality reconfiguration (control thread, under audio callback lock).
  [[nodiscard]] bool needs_reprepare() const noexcept;
  void reprepare_processor();

  // Audio thread (real-time safe: zero allocations, zero locks).
  void set_params(const NamParams& params) noexcept;
  void process(const float* in, float* out, int n) noexcept;
  void process_stereo(const float* in_l, const float* in_r, float* out_l, float* out_r, int n) noexcept;

  // Thread-safe queries.
  [[nodiscard]] bool has_model() const noexcept { return processor_ != nullptr; }
  [[nodiscard]] int in_channels() const noexcept;
  [[nodiscard]] int out_channels() const noexcept;
  [[nodiscard]] int latency_samples() const noexcept;
  [[nodiscard]] namturbo::Variant active_variant() const noexcept;
  [[nodiscard]] namturbo::PerfStats stats() const noexcept;
  [[nodiscard]] const namturbo::ModelInfo* model_info() const noexcept;
  [[nodiscard]] const NamParams& params() const noexcept { return params_; }
  [[nodiscard]] namturbo::Oversampling desired_oversampling() const noexcept
  {
    return static_cast<namturbo::Oversampling>(desired_os_.load(std::memory_order_relaxed));
  }
  [[nodiscard]] QualityMode desired_quality() const noexcept
  {
    return static_cast<QualityMode>(desired_quality_.load(std::memory_order_relaxed));
  }

private:
  namturbo::ProcessorConfig make_config(namturbo::Oversampling os, QualityMode quality) const noexcept;

  double sample_rate_ = 48000.0;
  int max_block_size_ = 512;

  NamParams params_{};
  std::atomic<int> desired_os_{static_cast<int>(namturbo::Oversampling::Off)};
  std::atomic<int> desired_quality_{static_cast<int>(QualityMode::Full)};
  namturbo::Oversampling prepared_os_ = namturbo::Oversampling::Off;
  QualityMode prepared_quality_ = QualityMode::Full;
  float last_tight_hz_ = -1.0f;

  SmoothedValue in_gain_;
  SmoothedValue out_gain_;
  Biquad tight_hpf_;
  Biquad tight_hpf_r_;
  ThreeBandEq eq_;
  ThreeBandEq eq_r_;

  std::shared_ptr<const namturbo::Model> model_;
  std::shared_ptr<const namturbo::Model> pending_swap_model_;
  std::unique_ptr<namturbo::Processor> processor_;
  std::vector<float> scratch_;
  std::vector<float> scratch_r_;
  std::vector<float> scratch_extra_[6]; // for models with > 2 output channels (up to 8)
};
} // namespace namevo::core
