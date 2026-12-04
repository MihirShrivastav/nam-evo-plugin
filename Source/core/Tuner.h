#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

namespace namevo::core
{
struct TunerResult
{
  bool valid = false;
  float freq_hz = 0.0f;
  int midi_note = 0;
  const char* note_name = "--";
  int octave = 0;
  float cents = 0.0f;   // -50.0 .. +50.0 cents
  float clarity = 0.0f; // 0.0 .. 1.0 (1.0 = pure periodic)
};

// Lightweight YIN pitch detector tapped from the raw pre-amp DI.
// Audio thread only pushes samples into a lock-free ring; UI/worker thread calls analyze() at ~20 Hz.
class Tuner
{
public:
  static constexpr int kRingSize = 8192;
  static constexpr int kMask = kRingSize - 1;

  void prepare(double sample_rate) noexcept;
  void reset() noexcept;

  void set_enabled(bool enabled) noexcept
  {
    const bool prev = enabled_.exchange(enabled, std::memory_order_relaxed);
    if (prev && !enabled)
      reset_smoothing();
  }
  [[nodiscard]] bool enabled() const noexcept { return enabled_.load(std::memory_order_relaxed); }

  void set_a4_hz(float a4_hz) noexcept { a4_hz_.store(a4_hz, std::memory_order_relaxed); }

  // Audio thread (zero allocations, zero locks).
  void push(const float* mono_in, int n) noexcept;

  // UI or worker thread: analyzes the latest window using YIN (40 Hz - 1400 Hz).
  [[nodiscard]] TunerResult analyze() const;

  // Direct stateless YIN analysis on a contiguous mono buffer (useful for unit tests).
  static TunerResult analyze_buffer(const float* samples, int count, double sample_rate, float a4_hz = 440.0f);

private:
  void reset_smoothing() const noexcept;

  double sample_rate_ = 48000.0;
  std::array<float, kRingSize> ring_{};
  std::atomic<int> write_pos_{0};
  std::atomic<bool> enabled_{false};
  std::atomic<float> a4_hz_{440.0f};

  // UI-thread temporal smoothing state (median filter + EMA + note hysteresis + hold).
  mutable std::array<float, 5> freq_hist_{};
  mutable int freq_hist_count_ = 0;
  mutable int freq_hist_idx_ = 0;
  mutable bool has_lock_ = false;
  mutable int locked_midi_ = 0;
  mutable int candidate_midi_ = 0;
  mutable int candidate_frames_ = 0;
  mutable float smooth_freq_ = 0.0f;
  mutable float smooth_cents_ = 0.0f;
  mutable float smooth_clarity_ = 0.0f;
  mutable int hold_frames_ = 0;
};
} // namespace namevo::core
