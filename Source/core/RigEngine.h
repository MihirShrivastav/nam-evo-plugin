#pragma once

#include <cstdint>

#include "core/SignalGraph.h"

namespace namevo::core
{
// Pure C++20, JUCE-free audio engine for NAM Evo.
// Owns the SignalGraph (and in M3-M4: calibration, metering, limiter, tuner, noise gate).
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

  SignalGraph& graph() noexcept { return graph_; }
  const SignalGraph& graph() const noexcept { return graph_; }

  [[nodiscard]] double sample_rate() const noexcept { return sample_rate_; }
  [[nodiscard]] int max_block_size() const noexcept { return max_block_size_; }
  [[nodiscard]] int latency_samples() const noexcept { return graph_.total_latency_samples(); }
  [[nodiscard]] bool cpu_supported() const noexcept { return cpu_supported_; }

private:
  double sample_rate_ = 48000.0;
  int max_block_size_ = 512;
  bool cpu_supported_ = false;
  SignalGraph graph_;
};
} // namespace namevo::core
