#pragma once

#include <array>
#include <vector>

#include "core/Biquad.h"
#include "core/DelayLine.h"
#include "core/IrBlock.h"
#include "core/NamBlock.h"
#include "core/PhaseAligner.h"
#include "core/Types.h"

namespace namevo::core
{
struct SplitParams
{
  SplitMode mode = SplitMode::Off;
  float crossover_hz = 250.0f; // 60..2000 Hz (used when mode == SplitMode::Crossover)
};

struct MergeParams
{
  float level_a_db = 0.0f;       // -24..+24 dB
  float level_b_db = 0.0f;       // -24..+24 dB
  float pan_a = 0.0f;            // -1.0 (L) .. 0.0 (C) .. +1.0 (R)
  float pan_b = 0.0f;            // -1.0 (L) .. 0.0 (C) .. +1.0 (R)
  bool mute_a = false;
  bool mute_b = false;
  bool solo_a = false;
  bool solo_b = false;
  bool invert_b = false;         // invert Path B polarity
  float align_delay_a_ms = 0.0f; // 0.0..5.0 ms fractional alignment delay on Path A
  float align_delay_b_ms = 0.0f; // 0.0..5.0 ms fractional alignment delay on Path B
  float blend = 0.5f;            // 0.0 = 100% A, 0.5 = 100% A + 100% B, 1.0 = 100% B

  void apply_alignment(const AlignmentResult& r) noexcept
  {
    if (!r.valid)
      return;
    invert_b = r.invert_polarity;
    if (r.delay_on_b)
    {
      align_delay_a_ms = 0.0f;
      align_delay_b_ms = r.delay_ms;
    }
    else
    {
      align_delay_a_ms = r.delay_ms;
      align_delay_b_ms = 0.0f;
    }
  }
};

struct BlockSlot
{
  bool enabled = false;
  BlockKind kind = BlockKind::Nam;
  NamBlock nam;
  IrBlock ir;

  void prepare(double sample_rate, int max_block_size)
  {
    nam.prepare(sample_rate, max_block_size);
    ir.prepare(sample_rate, max_block_size);
  }

  void reset() noexcept
  {
    nam.reset();
    ir.reset();
  }

  void process(const float* in, float* out, int n) noexcept
  {
    if (!enabled)
    {
      if (in != out)
      {
        for (int i = 0; i < n; ++i)
          out[i] = in[i];
      }
      return;
    }
    if (kind == BlockKind::Nam)
      nam.process(in, out, n);
    else
      ir.process(in, out, n);
  }

  [[nodiscard]] int latency_samples() const noexcept
  {
    if (!enabled)
      return 0;
    return (kind == BlockKind::Nam) ? nam.latency_samples() : ir.latency_samples();
  }
};

// Bounded, real-time-safe two-path signal chain supporting Series, Y-Split,
// Stereo L/R Split, and LR4 Crossover Split, with Automatic Path Delay Compensation (PDC),
// fractional Merge phase alignment, live CorrelationMeter, and lock-free PhaseCaptureBuffer.
class SignalGraph
{
public:
  static constexpr int kMaxBlocksPerPath = 4;

  void prepare(double sample_rate, int max_block_size);
  void reset() noexcept;

  // Access block slots (path 0 = Path A, path 1 = Path B; slot 0..kMaxBlocksPerPath-1).
  BlockSlot& slot(int path, int index) noexcept;
  const BlockSlot& slot(int path, int index) const noexcept;

  // Audio-thread parameter updates (zero allocations).
  void set_split_params(const SplitParams& params) noexcept;
  void set_merge_params(const MergeParams& params) noexcept;

  [[nodiscard]] const SplitParams& split_params() const noexcept { return split_; }
  [[nodiscard]] const MergeParams& merge_params() const noexcept { return merge_; }

  // Real-time safe stereo processing (supports in-place in_l == out_l, in_r == out_r).
  void process(const float* in_l, const float* in_r,
               float* out_l, float* out_r,
               int num_samples) noexcept;

  // Periodic maintenance for all NAM blocks (control/worker thread).
  void service();

  // Exact latency reporting (includes automatic PDC between parallel paths).
  [[nodiscard]] int path_latency_samples(int path) const noexcept;
  [[nodiscard]] int total_latency_samples() const noexcept;

  // Phase telemetry and live capture access.
  [[nodiscard]] float phase_correlation() const noexcept { return corr_meter_.correlation(); }
  PhaseCaptureBuffer& phase_capture() noexcept { return phase_capture_; }
  const PhaseCaptureBuffer& phase_capture() const noexcept { return phase_capture_; }

private:
  void process_path(int path, float* buf, int n) noexcept;
  static void compute_pan_gains(float pan, float& gain_l, float& gain_r) noexcept;

  double sample_rate_ = 48000.0;
  int max_block_size_ = 512;

  SplitParams split_{};
  MergeParams merge_{};

  std::array<std::array<BlockSlot, kMaxBlocksPerPath>, 2> paths_{};

  LinkwitzRiley4 crossover_;
  DelayLine pdc_a_;
  DelayLine pdc_b_;
  DelayLine align_a_;
  DelayLine align_b_;

  SmoothedValue gain_a_;
  SmoothedValue gain_b_;
  SmoothedValue align_a_samples_;
  SmoothedValue align_b_samples_;

  CorrelationMeter corr_meter_;
  PhaseCaptureBuffer phase_capture_;

  std::vector<float> buf_a_;
  std::vector<float> buf_b_;
  std::vector<float> buf_aligned_a_;
  std::vector<float> buf_aligned_b_;
};
} // namespace namevo::core
