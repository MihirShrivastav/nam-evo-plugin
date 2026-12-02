#pragma once

#include <memory>
#include <vector>

#include "core/Biquad.h"
#include "core/IrConvolver.h"
#include "core/Types.h"

namespace namevo::core
{
struct IrParams
{
  bool bypass = false;
  float hpf_hz = 20.0f;       // 20..500 Hz (<= 20.5 Hz = off)
  float lpf_hz = 20000.0f;    // 2000..20000 Hz (>= 19950 Hz = off)
  float level_db = 0.0f;      // -24..+24 dB
  bool mute = false;
  bool polarity_invert = false;
  float delay_ms = 0.0f;      // 0.0..5.0 ms fractional phase alignment delay
  float mix = 1.0f;           // 0.0..1.0 dry/wet
};

// Mono cabinet IR block: zero-latency partitioned FFT convolver + HPF/LPF +
// fractional alignment delay (0-5 ms) + polarity invert + smoothed level & dry/wet mix.
class IrBlock
{
public:
  IrBlock() = default;
  ~IrBlock() = default;

  IrBlock(const IrBlock&) = delete;
  IrBlock& operator=(const IrBlock&) = delete;

  void prepare(double sample_rate, int max_block_size);
  void reset() noexcept;

  void set_ir(std::shared_ptr<const IrConvolver::PreparedIr> ir, bool crossfade = true) noexcept;
  void clear_ir() noexcept;

  // Audio thread (real-time safe: zero allocations, zero locks).
  void set_params(const IrParams& params) noexcept;
  void process(const float* in, float* out, int n) noexcept;

  [[nodiscard]] bool has_ir() const noexcept { return convolver_.has_ir(); }
  [[nodiscard]] int latency_samples() const noexcept { return 0; }
  [[nodiscard]] const IrParams& params() const noexcept { return params_; }

private:
  float read_fractional_delay(float delay_samples) const noexcept;

  double sample_rate_ = 48000.0;
  int max_block_size_ = 512;

  IrParams params_{};
  float last_hpf_hz_ = -1.0f;
  float last_lpf_hz_ = -1.0f;

  IrConvolver convolver_;
  Biquad hpf_;
  Biquad lpf_;
  SmoothedValue level_gain_;
  SmoothedValue mute_gain_;
  SmoothedValue mix_;
  SmoothedValue delay_samples_;

  std::vector<float> delay_buf_;
  int delay_mask_ = 0;
  int delay_write_ = 0;

  std::vector<float> scratch_wet_;
};
} // namespace namevo::core
