#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace namevo::core
{
struct ResourceSnapshot
{
  double cpu_pct_p50 = 0.0;
  double cpu_pct_p99 = 0.0;
  double last_us = 0.0;
  double budget_us = 0.0;
  uint64_t xruns = 0;
  int latency_samples = 0;
  double latency_ms = 0.0;
  double sample_rate = 48000.0;
  int block_size = 0;
};

// Real-time audio-thread CPU load & XRun monitor (allocation-free, lock-free).
class ResourceMonitor
{
public:
  static constexpr int kWindow = 128;

  void prepare(double sample_rate) noexcept
  {
    sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
    reset();
  }

  void reset() noexcept
  {
    loads_.fill(0.0f);
    pos_ = 0;
    filled_ = 0;
    cpu_p50_.store(0.0f, std::memory_order_relaxed);
    cpu_p99_.store(0.0f, std::memory_order_relaxed);
    last_us_.store(0.0f, std::memory_order_relaxed);
    budget_us_.store(0.0f, std::memory_order_relaxed);
    xruns_.store(0, std::memory_order_relaxed);
    latency_samples_.store(0, std::memory_order_relaxed);
    block_size_.store(0, std::memory_order_relaxed);
  }

  // Audio thread: record one process() block duration in microseconds.
  void record_block(double elapsed_us, int num_samples, int latency_samples) noexcept
  {
    if (num_samples <= 0)
      return;
    const double budget = (static_cast<double>(num_samples) / sample_rate_) * 1e6;
    const float load_pct = budget > 1e-6 ? static_cast<float>((elapsed_us / budget) * 100.0) : 0.0f;

    loads_[static_cast<std::size_t>(pos_)] = load_pct;
    pos_ = (pos_ + 1) & (kWindow - 1);
    if (filled_ < kWindow)
      ++filled_;

    last_us_.store(static_cast<float>(elapsed_us), std::memory_order_relaxed);
    budget_us_.store(static_cast<float>(budget), std::memory_order_relaxed);
    latency_samples_.store(latency_samples, std::memory_order_relaxed);
    block_size_.store(num_samples, std::memory_order_relaxed);

    if (elapsed_us > budget)
      xruns_.fetch_add(1, std::memory_order_relaxed);

    // Publish p50 / p99 every 8 blocks to keep audio-thread overhead near zero.
    if ((pos_ & 7) == 0 && filled_ > 0)
    {
      std::array<float, kWindow> sorted{};
      for (int i = 0; i < filled_; ++i)
        sorted[static_cast<std::size_t>(i)] = loads_[static_cast<std::size_t>(i)];
      std::sort(sorted.begin(), sorted.begin() + filled_);
      const int idx50 = filled_ / 2;
      const int idx99 = std::min(filled_ - 1, (filled_ * 99) / 100);
      cpu_p50_.store(sorted[static_cast<std::size_t>(idx50)], std::memory_order_relaxed);
      cpu_p99_.store(sorted[static_cast<std::size_t>(idx99)], std::memory_order_relaxed);
    }
  }

  // UI thread safe.
  [[nodiscard]] ResourceSnapshot snapshot() const noexcept
  {
    ResourceSnapshot s{};
    s.cpu_pct_p50 = static_cast<double>(cpu_p50_.load(std::memory_order_relaxed));
    s.cpu_pct_p99 = static_cast<double>(cpu_p99_.load(std::memory_order_relaxed));
    s.last_us = static_cast<double>(last_us_.load(std::memory_order_relaxed));
    s.budget_us = static_cast<double>(budget_us_.load(std::memory_order_relaxed));
    s.xruns = xruns_.load(std::memory_order_relaxed);
    s.latency_samples = latency_samples_.load(std::memory_order_relaxed);
    s.latency_ms = sample_rate_ > 0.0 ? (static_cast<double>(s.latency_samples) * 1000.0 / sample_rate_) : 0.0;
    s.sample_rate = sample_rate_;
    s.block_size = block_size_.load(std::memory_order_relaxed);
    return s;
  }

private:
  double sample_rate_ = 48000.0;
  std::array<float, kWindow> loads_{};
  int pos_ = 0;
  int filled_ = 0;

  std::atomic<float> cpu_p50_{0.0f};
  std::atomic<float> cpu_p99_{0.0f};
  std::atomic<float> last_us_{0.0f};
  std::atomic<float> budget_us_{0.0f};
  std::atomic<uint64_t> xruns_{0};
  std::atomic<int> latency_samples_{0};
  std::atomic<int> block_size_{0};
};
} // namespace namevo::core
