#include "core/RigEngine.h"

#include <algorithm>
#include <cstring>

#include <namturbo/cpu.h>

namespace namevo::core
{
void RigEngine::prepare(double sample_rate, int max_block_size) noexcept
{
  sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
  max_block_size_ = std::max(1, max_block_size);
  latency_samples_ = 0;
  cpu_supported_ = namturbo::check_cpu().supported;
}

void RigEngine::reset() noexcept
{
}

void RigEngine::process(const float* in_l, const float* in_r,
                        float* out_l, float* out_r,
                        int num_samples) noexcept
{
  if (num_samples <= 0)
    return;

  if (out_l && in_l && out_l != in_l)
    std::memcpy(out_l, in_l, static_cast<size_t>(num_samples) * sizeof(float));
  else if (out_l && !in_l)
    std::fill_n(out_l, num_samples, 0.0f);

  if (out_r && in_r && out_r != in_r)
    std::memcpy(out_r, in_r, static_cast<size_t>(num_samples) * sizeof(float));
  else if (out_r && !in_r)
  {
    if (out_l)
      std::memcpy(out_r, out_l, static_cast<size_t>(num_samples) * sizeof(float));
    else
      std::fill_n(out_r, num_samples, 0.0f);
  }
}
} // namespace namevo::core
