#include "core/RigEngine.h"

#include <algorithm>

#include <namturbo/cpu.h>

namespace namevo::core
{
void RigEngine::prepare(double sample_rate, int max_block_size)
{
  sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
  max_block_size_ = std::max(1, max_block_size);
  cpu_supported_ = namturbo::check_cpu().supported;
  graph_.prepare(sample_rate_, max_block_size_);
}

void RigEngine::reset() noexcept
{
  graph_.reset();
}

void RigEngine::process(const float* in_l, const float* in_r,
                        float* out_l, float* out_r,
                        int num_samples) noexcept
{
  graph_.process(in_l, in_r, out_l, out_r, num_samples);
}

void RigEngine::service()
{
  graph_.service();
}
} // namespace namevo::core
