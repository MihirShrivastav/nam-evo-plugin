#include "core/SignalGraph.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace namevo::core
{
void SignalGraph::prepare(double sample_rate, int max_block_size)
{
  sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
  max_block_size_ = std::max(1, max_block_size);

  for (int p = 0; p < 2; ++p)
    for (int i = 0; i < kMaxBlocksPerPath; ++i)
      paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)].prepare(sample_rate_, max_block_size_);

  crossover_.prepare(sample_rate_, split_.crossover_hz);

  // PDC delay lines: support up to 30 ms of latency difference at any host rate.
  const int max_pdc_samples = static_cast<int>(std::ceil(sample_rate_ * 0.030));
  pdc_a_.prepare(max_pdc_samples);
  pdc_b_.prepare(max_pdc_samples);

  // Phase alignment delay lines: support up to 10 ms fractional delay.
  const int max_align_samples = static_cast<int>(std::ceil(sample_rate_ * 0.010));
  align_a_.prepare(max_align_samples);
  align_b_.prepare(max_align_samples);

  gain_a_.prepare(sample_rate_, 10.0);
  gain_b_.prepare(sample_rate_, 10.0);
  align_a_samples_.prepare(sample_rate_, 15.0);
  align_b_samples_.prepare(sample_rate_, 15.0);

  corr_meter_.prepare(sample_rate_, 150.0);
  phase_capture_.prepare(sample_rate_, 300.0);

  buf_a_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  buf_b_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  buf_aligned_a_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  buf_aligned_b_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);

  reset();
}

void SignalGraph::reset() noexcept
{
  for (int p = 0; p < 2; ++p)
    for (int i = 0; i < kMaxBlocksPerPath; ++i)
      paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)].reset();

  crossover_.reset();
  pdc_a_.reset();
  pdc_b_.reset();
  align_a_.reset();
  align_b_.reset();
  corr_meter_.reset();
  phase_capture_.reset();

  const float ba = std::min(1.0f, 2.0f * (1.0f - std::clamp(merge_.blend, 0.0f, 1.0f)));
  const float bb = std::min(1.0f, 2.0f * std::clamp(merge_.blend, 0.0f, 1.0f));
  const bool a_active = !merge_.mute_a && (!merge_.solo_b || merge_.solo_a);
  const bool b_active = !merge_.mute_b && (!merge_.solo_a || merge_.solo_b);
  gain_a_.reset(a_active ? db_to_gain(merge_.level_a_db) * ba : 0.0f);
  gain_b_.reset(b_active ? db_to_gain(merge_.level_b_db) * bb : 0.0f);

  align_a_samples_.reset(static_cast<float>(std::clamp(merge_.align_delay_a_ms, 0.0f, 5.0f) * 0.001 * sample_rate_));
  align_b_samples_.reset(static_cast<float>(std::clamp(merge_.align_delay_b_ms, 0.0f, 5.0f) * 0.001 * sample_rate_));
}

BlockSlot& SignalGraph::slot(int path, int index) noexcept
{
  const int p = std::clamp(path, 0, 1);
  const int idx = std::clamp(index, 0, kMaxBlocksPerPath - 1);
  return paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(idx)];
}

const BlockSlot& SignalGraph::slot(int path, int index) const noexcept
{
  const int p = std::clamp(path, 0, 1);
  const int idx = std::clamp(index, 0, kMaxBlocksPerPath - 1);
  return paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(idx)];
}

void SignalGraph::set_split_params(const SplitParams& params) noexcept
{
  split_ = params;
  split_.crossover_hz = std::clamp(split_.crossover_hz, 60.0f, 2000.0f);
  crossover_.set_frequency(split_.crossover_hz);
}

void SignalGraph::set_merge_params(const MergeParams& params) noexcept
{
  merge_ = params;
  const float blend = std::clamp(merge_.blend, 0.0f, 1.0f);
  const float ba = std::min(1.0f, 2.0f * (1.0f - blend));
  const float bb = std::min(1.0f, 2.0f * blend);
  const bool a_active = !merge_.mute_a && (!merge_.solo_b || merge_.solo_a);
  const bool b_active = !merge_.mute_b && (!merge_.solo_a || merge_.solo_b);

  gain_a_.set_target(a_active ? db_to_gain(merge_.level_a_db) * ba : 0.0f);
  gain_b_.set_target(b_active ? db_to_gain(merge_.level_b_db) * bb : 0.0f);

  align_a_samples_.set_target(static_cast<float>(std::clamp(merge_.align_delay_a_ms, 0.0f, 5.0f) * 0.001 * sample_rate_));
  align_b_samples_.set_target(static_cast<float>(std::clamp(merge_.align_delay_b_ms, 0.0f, 5.0f) * 0.001 * sample_rate_));
}

void SignalGraph::service()
{
  for (int p = 0; p < 2; ++p)
    for (int i = 0; i < kMaxBlocksPerPath; ++i)
      paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)].nam.service();
}

int SignalGraph::path_latency_samples(int path) const noexcept
{
  const int p = std::clamp(path, 0, 1);
  int sum = 0;
  for (int i = 0; i < kMaxBlocksPerPath; ++i)
    sum += paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)].latency_samples();
  return sum;
}

int SignalGraph::total_latency_samples() const noexcept
{
  const int lat_a = path_latency_samples(0);
  if (split_.mode == SplitMode::Off)
    return lat_a;
  const int lat_b = path_latency_samples(1);
  return std::max(lat_a, lat_b);
}

void SignalGraph::process_path(int path, float* buf, int n) noexcept
{
  auto& chain = paths_[static_cast<std::size_t>(path)];
  for (int i = 0; i < kMaxBlocksPerPath; ++i)
    chain[static_cast<std::size_t>(i)].process(buf, buf, n);
}

void SignalGraph::compute_pan_gains(float pan, float& gain_l, float& gain_r) noexcept
{
  // Cosine 0-dB-center pan law: exact 1.0 unity at center, never exceeds 1.0 at hard pan.
  constexpr float kHalfPi = 1.5707963267948966f;
  const float p = std::clamp(pan, -1.0f, 1.0f);
  if (p < 0.0f)
  {
    gain_l = 1.0f;
    gain_r = std::cos(-p * kHalfPi);
  }
  else if (p > 0.0f)
  {
    gain_l = std::cos(p * kHalfPi);
    gain_r = 1.0f;
  }
  else
  {
    gain_l = 1.0f;
    gain_r = 1.0f;
  }
}

void SignalGraph::process(const float* in_l, const float* in_r,
                          float* out_l, float* out_r,
                          int num_samples) noexcept
{
  if (num_samples <= 0)
    return;

  const int chunk_cap = std::max(1, static_cast<int>(buf_a_.size()));
  const int lat_a = path_latency_samples(0);
  const int lat_b = (split_.mode == SplitMode::Off) ? 0 : path_latency_samples(1);
  const int pdc_delay_a = (split_.mode == SplitMode::Off) ? 0 : std::max(0, lat_b - lat_a);
  const int pdc_delay_b = (split_.mode == SplitMode::Off) ? 0 : std::max(0, lat_a - lat_b);

  float pan_al = 1.0f, pan_ar = 1.0f, pan_bl = 1.0f, pan_br = 1.0f;
  compute_pan_gains(merge_.pan_a, pan_al, pan_ar);
  compute_pan_gains(merge_.pan_b, pan_bl, pan_br);
  const float pol_b = merge_.invert_b ? -1.0f : 1.0f;

  int offset = 0;
  while (offset < num_samples)
  {
    const int k = std::min(chunk_cap, num_samples - offset);
    float* a = buf_a_.data();
    float* b = buf_b_.data();

    const float* src_l = in_l ? (in_l + offset) : nullptr;
    const float* src_r = in_r ? (in_r + offset) : src_l;

    // 1. Split stage.
    if (split_.mode == SplitMode::Off)
    {
      if (src_l)
        std::memcpy(a, src_l, static_cast<std::size_t>(k) * sizeof(float));
      else
        std::fill_n(a, k, 0.0f);

      process_path(0, a, k);

      const bool has_r_passthrough = (src_r && src_r != src_l && out_r && lat_a == 0 &&
                                      !paths_[0][0].enabled && !paths_[0][1].enabled &&
                                      !paths_[0][2].enabled && !paths_[0][3].enabled);
      if (has_r_passthrough)
      {
        if (out_l)
          std::memcpy(out_l + offset, a, static_cast<std::size_t>(k) * sizeof(float));
        if (out_r && out_r != src_r)
          std::memcpy(out_r + offset, src_r, static_cast<std::size_t>(k) * sizeof(float));
      }
      else
      {
        for (int i = 0; i < k; ++i)
        {
          const float v = a[i] * gain_a_.next();
          if (out_l) out_l[offset + i] = v * pan_al;
          if (out_r) out_r[offset + i] = v * pan_ar;
        }
      }

      offset += k;
      continue;
    }

    if (split_.mode == SplitMode::Y)
    {
      if (src_l)
      {
        std::memcpy(a, src_l, static_cast<std::size_t>(k) * sizeof(float));
        std::memcpy(b, src_l, static_cast<std::size_t>(k) * sizeof(float));
      }
      else
      {
        std::fill_n(a, k, 0.0f);
        std::fill_n(b, k, 0.0f);
      }
    }
    else if (split_.mode == SplitMode::StereoLR)
    {
      if (src_l)
        std::memcpy(a, src_l, static_cast<std::size_t>(k) * sizeof(float));
      else
        std::fill_n(a, k, 0.0f);

      if (src_r)
        std::memcpy(b, src_r, static_cast<std::size_t>(k) * sizeof(float));
      else
        std::fill_n(b, k, 0.0f);
    }
    else // SplitMode::Crossover
    {
      for (int i = 0; i < k; ++i)
      {
        const float x = src_l ? src_l[i] : 0.0f;
        crossover_.process_sample(x, a[i], b[i]);
      }
      crossover_.flush_tiny_state();
    }

    // 2. Process Path A and Path B independently.
    process_path(0, a, k);
    process_path(1, b, k);

    // 3. Automatic Path Delay Compensation (exact integer delay on the shorter path).
    if (pdc_delay_a > 0)
    {
      for (int i = 0; i < k; ++i)
        a[i] = pdc_a_.process_integer(a[i], pdc_delay_a);
    }
    if (pdc_delay_b > 0)
    {
      for (int i = 0; i < k; ++i)
        b[i] = pdc_b_.process_integer(b[i], pdc_delay_b);
    }

    // 4. Feed PhaseCaptureBuffer with post-PDC, pre-user-align signals (so Auto Phase Align
    //    always computes absolute alignment and never double-applies prior offsets).
    phase_capture_.push(a, b, k);

    // 5. Apply Merge fractional phase alignment delay & polarity, feed live CorrelationMeter,
    //    then pan and sum to stereo output.
    float* aa = buf_aligned_a_.data();
    float* bb = buf_aligned_b_.data();
    const bool use_align_a = (align_a_samples_.current() > 1e-4f || align_a_samples_.is_smoothing());
    const bool use_align_b = (align_b_samples_.current() > 1e-4f || align_b_samples_.is_smoothing());

    for (int i = 0; i < k; ++i)
    {
      const float da = align_a_samples_.next();
      const float db = align_b_samples_.next();
      const float va = use_align_a ? align_a_.process_fractional(a[i], da) : a[i];
      const float vb = (use_align_b ? align_b_.process_fractional(b[i], db) : b[i]) * pol_b;
      aa[i] = va;
      bb[i] = vb;

      const float sa = va * gain_a_.next();
      const float sb = vb * gain_b_.next();
      if (out_l) out_l[offset + i] = sa * pan_al + sb * pan_bl;
      if (out_r) out_r[offset + i] = sa * pan_ar + sb * pan_br;
    }

    corr_meter_.process(aa, bb, k);

    offset += k;
  }
}
} // namespace namevo::core
