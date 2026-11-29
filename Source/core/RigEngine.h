#pragma once

#include <cstdint>

namespace namevo::core
{
// Pure C++20, JUCE-free audio engine for NAM Evo.
// M0 establishes the lifecycle, stereo buffer contract, and namturbo linkage;
// M1-M4 populate the NAM/IR blocks, parallel graph, calibration, metering, and gate.
class RigEngine
{
public:
  RigEngine() noexcept = default;
  ~RigEngine() = default;

  RigEngine(const RigEngine&) = delete;
  RigEngine& operator=(const RigEngine&) = delete;

  void prepare(double sample_rate, int max_block_size) noexcept;
  void reset() noexcept;

  // Processes stereo audio in-place (or out-of-place when in != out).
  // Real-time safe: no allocations, no locks, no I/O.
  void process(const float* in_l, const float* in_r,
               float* out_l, float* out_r,
               int num_samples) noexcept;

  [[nodiscard]] double sample_rate() const noexcept { return sample_rate_; }
  [[nodiscard]] int max_block_size() const noexcept { return max_block_size_; }
  [[nodiscard]] int latency_samples() const noexcept { return latency_samples_; }
  [[nodiscard]] bool cpu_supported() const noexcept { return cpu_supported_; }

private:
  double sample_rate_ = 48000.0;
  int max_block_size_ = 512;
  int latency_samples_ = 0;
  bool cpu_supported_ = false;
};
} // namespace namevo::core
