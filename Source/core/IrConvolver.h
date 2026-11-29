#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <vector>

#include "core/Fft.h"

namespace namevo::core
{
// Zero-latency mono impulse response convolver:
// - Direct time-domain FIR for the first kPartSize (128) samples -> exact 0-sample latency for any block size.
// - Uniformly-partitioned overlap-save (UPOLS) 256-point FFT for the tail up to kMaxIrSamples (16384 = 341 ms @ 48 kHz).
// - Supports click-free 128-sample crossfaded IR swaps using immutable PreparedIr objects built on a worker thread.
class IrConvolver
{
public:
  static constexpr int kPartSize = 128;
  static constexpr int kFftSize = kPartSize * 2;
  static constexpr int kMaxIrSamples = 16384;
  static constexpr int kMaxTailParts = (kMaxIrSamples - kPartSize) / kPartSize; // 127
  static constexpr int kSwapFadeSamples = 128;

  struct PreparedIr
  {
    int length = 0;
    int num_tail_parts = 0;
    std::array<float, kPartSize> head{};
    // Flattened tail partition spectra: num_tail_parts * kFftSize complex bins.
    std::vector<Radix2Fft::Complex> tail_spectra;
  };

  IrConvolver();

  // Build an immutable PreparedIr on any thread (e.g. background worker).
  static std::shared_ptr<const PreparedIr> prepare_ir(const float* samples, std::size_t count);

  void reset() noexcept;

  // Install a new PreparedIr (audio thread or control thread when not concurrent with process).
  // When audio is running, crossfades cleanly over kSwapFadeSamples.
  void set_ir(std::shared_ptr<const PreparedIr> ir, bool crossfade = true) noexcept;
  void clear_ir() noexcept;

  [[nodiscard]] bool has_ir() const noexcept { return active_.ir != nullptr; }
  [[nodiscard]] int latency_samples() const noexcept { return 0; }

  // Real-time safe: zero heap allocations, zero locks.
  void process(const float* in, float* out, int n) noexcept;

private:
  struct State
  {
    std::shared_ptr<const PreparedIr> ir;
    // Circular history of last kPartSize input samples for head FIR.
    std::array<float, kPartSize> head_hist{};
    int head_pos = 0;

    // Two-block overlap-save input buffer: [prev_block (0..P-1) | curr_block (P..2P-1)].
    std::array<float, kFftSize> ols_in{};
    int fill_pos = 0;

    // Pre-computed tail output for the current P-sample block.
    std::array<float, kPartSize> tail_out{};

    // Frequency-Domain Delay Line (FDL): kMaxTailParts slots of kFftSize complex bins.
    std::vector<Radix2Fft::Complex> fdl;
    int fdl_head = 0;

    void allocate();
    void reset_buffers() noexcept;
  };

  void process_state(State& st, const float* in, float* out, int n) noexcept;
  void compute_next_tail_block(State& st) noexcept;

  Radix2Fft fft_;
  State active_;
  State fading_;
  int fade_pos_ = kSwapFadeSamples; // >= kSwapFadeSamples means no fade active
  std::array<Radix2Fft::Complex, kFftSize> fft_scratch_{};
  std::array<Radix2Fft::Complex, kFftSize> accum_scratch_{};
  std::array<float, kPartSize> fade_buf_{};
};
} // namespace namevo::core
