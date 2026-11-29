#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <utility>

namespace namevo::core
{
// Lock-free, wait-free single-producer single-consumer ring buffer.
// Capacity must be a power of two >= 2.
template <typename T, std::size_t Capacity>
class SpscQueue
{
  static_assert((Capacity >= 2) && ((Capacity & (Capacity - 1)) == 0),
                "SpscQueue Capacity must be a power of two >= 2");

public:
  bool push(T item) noexcept
  {
    const auto head = head_.load(std::memory_order_relaxed);
    const auto next = (head + 1) & kMask;
    if (next == tail_.load(std::memory_order_acquire))
      return false;
    storage_[head] = std::move(item);
    head_.store(next, std::memory_order_release);
    return true;
  }

  bool pop(T& out) noexcept
  {
    const auto tail = tail_.load(std::memory_order_relaxed);
    if (tail == head_.load(std::memory_order_acquire))
      return false;
    out = std::move(storage_[tail]);
    tail_.store((tail + 1) & kMask, std::memory_order_release);
    return true;
  }

  [[nodiscard]] bool empty() const noexcept
  {
    return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
  }

  void clear() noexcept
  {
    tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release);
  }

private:
  static constexpr std::size_t kMask = Capacity - 1;
  std::atomic<std::size_t> head_{0};
  char pad0_[64 - sizeof(std::atomic<std::size_t>)]{};
  std::atomic<std::size_t> tail_{0};
  char pad1_[64 - sizeof(std::atomic<std::size_t>)]{};
  std::array<T, Capacity> storage_{};
};
} // namespace namevo::core
