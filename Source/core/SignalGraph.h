#pragma once

#include <array>
#include <vector>

#include "core/Biquad.h"
#include "core/DelayLine.h"
#include "core/IrBlock.h"
#include "core/NamBlock.h"
#include "core/NoiseGate.h"
#include "core/PhaseAligner.h"
#include "core/Types.h"

namespace namevo::core
{
struct SplitSegment
{
  bool enabled = false;
  SplitMode mode = SplitMode::Y; // Y or Crossover
  int split_col = 0;             // 0..kMaxCols-1
  int merge_col = 6;             // split_col+1..kMaxCols
  float crossover_hz = 250.0f;
};

struct SplitParams
{
  SplitMode mode = SplitMode::Off;
  float crossover_hz = 250.0f; // 60..2000 Hz (used when mode == SplitMode::Crossover)
  int split_col = 0;           // 0..kMaxCols-1: column where parallel split begins
  int merge_col = 6;           // split_col+1..kMaxCols: column where parallel paths rejoin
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
  NoiseGate gate;
  bool gate_raw_di_key = true;

  void prepare(double sample_rate, int max_block_size)
  {
    nam.prepare(sample_rate, max_block_size);
    ir.prepare(sample_rate, max_block_size);
    gate.prepare(sample_rate);
  }

  void reset() noexcept
  {
    nam.reset();
    ir.reset();
    gate.reset();
  }

  void process(const float* in, float* out, int n, const float* di_key = nullptr) noexcept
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
    {
      nam.process(in, out, n);
    }
    else if (kind == BlockKind::Ir)
    {
      ir.process(in, out, n);
    }
    else
    {
      if (in != out)
      {
        for (int i = 0; i < n; ++i)
          out[i] = in[i];
      }
      const float* sc = (gate_raw_di_key && di_key != nullptr) ? di_key : out;
      gate.process(sc, sc, out, nullptr, n);
    }
  }

  [[nodiscard]] int latency_samples() const noexcept
  {
    if (!enabled)
      return 0;
    if (kind == BlockKind::Nam)
      return nam.latency_samples();
    if (kind == BlockKind::Ir)
      return ir.latency_samples();
    return 0;
  }
};

// Bounded, real-time-safe 2-row x 6-column Helix/Quad-Cortex-style signal grid:
//   Pre-Split Series [0 .. split_col-1] on Row 0
//   -> Parallel Split (Y / StereoLR / LR4 Crossover) [split_col .. merge_col-1] on Row 0 & Row 1
//      with Automatic Path Delay Compensation (PDC), Merge Phase Alignment & CorrelationMeter
//   -> Post-Merge Series [merge_col .. kMaxCols-1] on Row 0.
class SignalGraph
{
public:
  static constexpr int kMaxCols = 6;
  static constexpr int kMaxBlocksPerPath = kMaxCols;
  static constexpr int kMaxRows = 4; // 0: L/Mono A, 1: R/Mono B, 2: Stereo L Split B, 3: Stereo R Split B
  static constexpr int kMaxSplits = 3;

  void prepare(double sample_rate, int max_block_size);
  void reset() noexcept;

  // Access block slots (path 0..3; index 0..kMaxCols-1).
  BlockSlot& slot(int path, int index) noexcept;
  const BlockSlot& slot(int path, int index) const noexcept;

  // Audio-thread parameter updates (zero allocations).
  void set_split_params(const SplitParams& params) noexcept;
  void set_stereo_input(bool stereo) noexcept { stereo_input_ = stereo; }
  void set_split_segment(int idx, const SplitSegment& seg) noexcept;
  void set_stereo_lane_split(int lane, const SplitSegment& seg) noexcept;
  void set_merge_params(const MergeParams& params) noexcept;

  [[nodiscard]] const SplitParams& split_params() const noexcept { return split_; }
  [[nodiscard]] bool stereo_input() const noexcept { return stereo_input_; }
  [[nodiscard]] const SplitSegment& split_segment(int idx) const noexcept
  {
    return segments_[static_cast<std::size_t>(std::clamp(idx, 0, kMaxSplits - 1))];
  }
  [[nodiscard]] const SplitSegment& stereo_lane_split(int lane) const noexcept
  {
    return stereo_splits_[static_cast<std::size_t>(std::clamp(lane, 0, 1))];
  }
  [[nodiscard]] const MergeParams& merge_params() const noexcept { return merge_; }

  // Real-time safe stereo processing (supports in-place in_l == out_l, in_r == out_r).
  void process(const float* in_l, const float* in_r,
               float* out_l, float* out_r,
               int num_samples) noexcept;

  // Periodic maintenance for all NAM blocks (control/worker thread).
  void service();

  // Exact latency reporting (includes automatic PDC between parallel branches).
  [[nodiscard]] int path_latency_samples(int path) const noexcept;
  [[nodiscard]] int total_latency_samples() const noexcept;

  // Phase telemetry and live capture access.
  [[nodiscard]] float phase_correlation() const noexcept { return corr_meter_.correlation(); }
  PhaseCaptureBuffer& phase_capture() noexcept { return phase_capture_; }
  const PhaseCaptureBuffer& phase_capture() const noexcept { return phase_capture_; }

private:
  void process_range(int path, int col_begin, int col_end, float* buf, int n, const float* di_key) noexcept;
  void process_range_stereo(int path, int col_begin, int col_end, float* buf_l, float* buf_r, int n, const float* di_l, const float* di_r) noexcept;
  [[nodiscard]] int range_latency(int path, int col_begin, int col_end) const noexcept;
  [[nodiscard]] bool range_has_enabled(int path, int col_begin, int col_end) const noexcept;
  [[nodiscard]] bool range_has_stereo_nam(int path, int col_begin, int col_end) const noexcept;
  static void compute_pan_gains(float pan, float& gain_l, float& gain_r) noexcept;

  double sample_rate_ = 48000.0;
  int max_block_size_ = 512;

  SplitParams split_{};
  bool stereo_input_ = false;
  std::array<SplitSegment, kMaxSplits> segments_{};
  std::array<SplitSegment, 2> stereo_splits_{};
  MergeParams merge_{};

  std::array<std::array<BlockSlot, kMaxCols>, kMaxRows> paths_{};

  std::array<LinkwitzRiley4, kMaxSplits> crossovers_;
  std::array<LinkwitzRiley4, 2> stereo_crossovers_;
  std::array<DelayLine, kMaxSplits> seg_pdc_a_;
  std::array<DelayLine, kMaxSplits> seg_pdc_b_;
  std::array<DelayLine, 2> st_pdc_a_;
  std::array<DelayLine, 2> st_pdc_b_;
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
  std::vector<float> buf_sub_;
  std::vector<float> buf_di_l_;
  std::vector<float> buf_di_r_;
  std::vector<float> buf_aligned_a_;
  std::vector<float> buf_aligned_b_;
  std::vector<float> post_l_;
  std::vector<float> post_r_;
};
} // namespace namevo::core
