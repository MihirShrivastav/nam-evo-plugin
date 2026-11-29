#pragma once

#include <atomic>
#include <cstddef>
#include <vector>

namespace namevo::core
{
// Real-time normalized phase correlation meter (r in [-1.0, +1.0]) between Path A and Path B.
class CorrelationMeter
{
public:
  void prepare(double sample_rate, double smoothing_ms = 150.0) noexcept;
  void reset() noexcept;

  // Audio thread (zero allocations, zero locks).
  void process(const float* a, const float* b, int n) noexcept;

  // Safe to read from UI thread at any time.
  [[nodiscard]] float correlation() const noexcept
  {
    return corr_.load(std::memory_order_relaxed);
  }

private:
  double alpha_ = 0.001;
  double ab_ = 0.0;
  double aa_ = 0.0;
  double bb_ = 0.0;
  std::atomic<float> corr_{1.0f};
};

// Lock-free dual-channel capture buffer for live Auto Phase Align.
// UI/worker calls arm(); audio thread fills until Ready; worker analyzes and calls reset_to_idle().
class PhaseCaptureBuffer
{
public:
  enum class State : int
  {
    Idle = 0,
    Armed = 1,
    Capturing = 2,
    Ready = 3
  };

  void prepare(double sample_rate, double capture_ms = 300.0);
  void reset() noexcept;

  // Control/worker thread: arm a new capture (ignored if already armed/capturing).
  bool arm() noexcept;

  // Audio thread: if Armed/Capturing, copies samples into pre-allocated buffers.
  void push(const float* a, const float* b, int n) noexcept;

  // Worker thread: inspect state and read captured samples when State == Ready.
  [[nodiscard]] State state() const noexcept
  {
    return static_cast<State>(state_.load(std::memory_order_acquire));
  }

  [[nodiscard]] const std::vector<float>& buffer_a() const noexcept { return buf_a_; }
  [[nodiscard]] const std::vector<float>& buffer_b() const noexcept { return buf_b_; }
  [[nodiscard]] int captured_samples() const noexcept { return write_pos_; }
  [[nodiscard]] double sample_rate() const noexcept { return sample_rate_; }

  void reset_to_idle() noexcept
  {
    write_pos_ = 0;
    state_.store(static_cast<int>(State::Idle), std::memory_order_release);
  }

private:
  double sample_rate_ = 48000.0;
  int capacity_ = 0;
  int write_pos_ = 0;
  std::vector<float> buf_a_;
  std::vector<float> buf_b_;
  std::atomic<int> state_{static_cast<int>(State::Idle)};
};

struct AlignmentResult
{
  bool valid = false;
  float delay_ms = 0.0f;       // non-negative delay to apply (0..max_lag_ms)
  bool delay_on_b = false;     // false => delay Path A; true => delay Path B
  bool invert_polarity = false; // true => invert Path B polarity
  float before_corr = 0.0f;    // zero-lag correlation before alignment
  float after_corr = 0.0f;     // peak correlation after alignment (always >= 0 when valid)
};

// Cross-correlation phase alignment engine for both:
// 1. Offline instant IR-to-IR alignment (band_limit = false)
// 2. Live-capture parallel NAM / mixed path alignment (band_limit = true: 80 Hz - 1.5 kHz)
class PhaseAligner
{
public:
  static AlignmentResult analyze_pair(const float* a,
                                      const float* b,
                                      int count,
                                      double sample_rate,
                                      float max_lag_ms = 5.0f,
                                      bool band_limit = true);
};
} // namespace namevo::core
