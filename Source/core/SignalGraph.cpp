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

  for (int p = 0; p < kMaxRows; ++p)
    for (int i = 0; i < kMaxCols; ++i)
      paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)].prepare(sample_rate_, max_block_size_);

  const int max_pdc_samples = static_cast<int>(std::ceil(sample_rate_ * 0.030));
  for (int i = 0; i < kMaxSplits; ++i)
  {
    crossovers_[static_cast<std::size_t>(i)].prepare(sample_rate_, segments_[static_cast<std::size_t>(i)].crossover_hz);
    seg_pdc_a_[static_cast<std::size_t>(i)].prepare(max_pdc_samples);
    seg_pdc_b_[static_cast<std::size_t>(i)].prepare(max_pdc_samples);
  }
  for (int i = 0; i < 2; ++i)
  {
    stereo_crossovers_[static_cast<std::size_t>(i)].prepare(sample_rate_, stereo_splits_[static_cast<std::size_t>(i)].crossover_hz);
    st_pdc_a_[static_cast<std::size_t>(i)].prepare(max_pdc_samples);
    st_pdc_b_[static_cast<std::size_t>(i)].prepare(max_pdc_samples);
  }
  pdc_a_.prepare(max_pdc_samples);
  pdc_b_.prepare(max_pdc_samples);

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
  buf_sub_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  buf_di_l_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  buf_di_r_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  buf_aligned_a_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  buf_aligned_b_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  post_l_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  post_r_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);

  reset();
}

void SignalGraph::reset() noexcept
{
  for (int p = 0; p < kMaxRows; ++p)
    for (int i = 0; i < kMaxCols; ++i)
      paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)].reset();

  for (int i = 0; i < kMaxSplits; ++i)
  {
    crossovers_[static_cast<std::size_t>(i)].reset();
    seg_pdc_a_[static_cast<std::size_t>(i)].reset();
    seg_pdc_b_[static_cast<std::size_t>(i)].reset();
  }
  for (int i = 0; i < 2; ++i)
  {
    stereo_crossovers_[static_cast<std::size_t>(i)].reset();
    st_pdc_a_[static_cast<std::size_t>(i)].reset();
    st_pdc_b_[static_cast<std::size_t>(i)].reset();
  }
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
  const int p = std::clamp(path, 0, kMaxRows - 1);
  const int idx = std::clamp(index, 0, kMaxCols - 1);
  return paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(idx)];
}

const BlockSlot& SignalGraph::slot(int path, int index) const noexcept
{
  const int p = std::clamp(path, 0, kMaxRows - 1);
  const int idx = std::clamp(index, 0, kMaxCols - 1);
  return paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(idx)];
}

void SignalGraph::set_split_params(const SplitParams& params) noexcept
{
  split_ = params;
  split_.crossover_hz = std::clamp(split_.crossover_hz, 60.0f, 2000.0f);
  split_.split_col = std::clamp(split_.split_col, 0, kMaxCols - 1);
  split_.merge_col = std::clamp(split_.merge_col, split_.split_col + 1, kMaxCols);

  if (split_.mode == SplitMode::StereoLR)
  {
    stereo_input_ = true;
    segments_[0].enabled = false;
  }
  else
  {
    segments_[0].enabled = (split_.mode != SplitMode::Off);
    segments_[0].mode = (split_.mode == SplitMode::Crossover) ? SplitMode::Crossover : SplitMode::Y;
    segments_[0].split_col = split_.split_col;
    segments_[0].merge_col = split_.merge_col;
    segments_[0].crossover_hz = split_.crossover_hz;
    crossovers_[0].set_frequency(split_.crossover_hz);
  }
}

void SignalGraph::set_split_segment(int idx, const SplitSegment& seg) noexcept
{
  const int i = std::clamp(idx, 0, kMaxSplits - 1);
  auto& dst = segments_[static_cast<std::size_t>(i)];
  dst = seg;
  dst.crossover_hz = std::clamp(dst.crossover_hz, 60.0f, 2000.0f);
  dst.split_col = std::clamp(dst.split_col, 0, kMaxCols - 1);
  dst.merge_col = std::clamp(dst.merge_col, dst.split_col + 1, kMaxCols);
  crossovers_[static_cast<std::size_t>(i)].set_frequency(dst.crossover_hz);
}

void SignalGraph::set_stereo_lane_split(int lane, const SplitSegment& seg) noexcept
{
  const int i = std::clamp(lane, 0, 1);
  auto& dst = stereo_splits_[static_cast<std::size_t>(i)];
  dst = seg;
  dst.crossover_hz = std::clamp(dst.crossover_hz, 60.0f, 2000.0f);
  dst.split_col = std::clamp(dst.split_col, 0, kMaxCols - 1);
  dst.merge_col = std::clamp(dst.merge_col, dst.split_col + 1, kMaxCols);
  stereo_crossovers_[static_cast<std::size_t>(i)].set_frequency(dst.crossover_hz);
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
  for (int p = 0; p < kMaxRows; ++p)
    for (int i = 0; i < kMaxCols; ++i)
      paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)].nam.service();
}

int SignalGraph::range_latency(int path, int col_begin, int col_end) const noexcept
{
  const int p = std::clamp(path, 0, kMaxRows - 1);
  const int b = std::clamp(col_begin, 0, kMaxCols);
  const int e = std::clamp(col_end, b, kMaxCols);
  int sum = 0;
  for (int i = b; i < e; ++i)
    sum += paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)].latency_samples();
  return sum;
}

bool SignalGraph::range_has_enabled(int path, int col_begin, int col_end) const noexcept
{
  const int p = std::clamp(path, 0, kMaxRows - 1);
  const int b = std::clamp(col_begin, 0, kMaxCols);
  const int e = std::clamp(col_end, b, kMaxCols);
  for (int i = b; i < e; ++i)
    if (paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)].enabled)
      return true;
  return false;
}

bool SignalGraph::range_has_stereo_nam(int path, int col_begin, int col_end) const noexcept
{
  const int p = std::clamp(path, 0, kMaxRows - 1);
  const int b = std::clamp(col_begin, 0, kMaxCols);
  const int e = std::clamp(col_end, b, kMaxCols);
  for (int i = b; i < e; ++i)
  {
    const auto& s = paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)];
    if (s.enabled && s.kind == BlockKind::Nam && s.nam.has_model() &&
        !s.nam.params().bypass && (s.nam.in_channels() >= 2 || s.nam.out_channels() >= 2))
      return true;
  }
  return false;
}

void SignalGraph::process_range_stereo(int path, int col_begin, int col_end,
                                       float* buf_l, float* buf_r, int n,
                                       const float* di_l, const float* di_r) noexcept
{
  const int p = std::clamp(path, 0, kMaxRows - 1);
  const int b = std::clamp(col_begin, 0, kMaxCols);
  const int e = std::clamp(col_end, b, kMaxCols);
  bool is_stereo = (di_r && di_r != di_l);
  for (int i = b; i < e; ++i)
  {
    auto& s = paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)];
    if (!s.enabled)
      continue;
    if (s.kind == BlockKind::Nam)
    {
      const bool block_multi = s.nam.has_model() && !s.nam.params().bypass &&
                               (s.nam.in_channels() >= 2 || s.nam.out_channels() >= 2);
      if (block_multi)
      {
        s.nam.process_stereo(buf_l, buf_r, buf_l, buf_r, n);
        is_stereo = (s.nam.out_channels() >= 2);
      }
      else
      {
        if (is_stereo)
        {
          for (int k = 0; k < n; ++k)
            buf_l[k] = 0.5f * (buf_l[k] + buf_r[k]);
        }
        s.nam.process(buf_l, buf_l, n);
        std::memcpy(buf_r, buf_l, static_cast<std::size_t>(n) * sizeof(float));
        is_stereo = false;
      }
    }
    else if (s.kind == BlockKind::Gate)
    {
      s.gate.process(di_l, is_stereo ? di_r : di_l, buf_l, buf_r, n);
    }
    else if (s.kind == BlockKind::Ir)
    {
      if (is_stereo)
      {
        for (int k = 0; k < n; ++k)
          buf_l[k] = 0.5f * (buf_l[k] + buf_r[k]);
        is_stereo = false;
      }
      s.ir.process(buf_l, buf_l, n);
      std::memcpy(buf_r, buf_l, static_cast<std::size_t>(n) * sizeof(float));
    }
  }
}

int SignalGraph::path_latency_samples(int path) const noexcept
{
  return range_latency(path, 0, kMaxCols);
}

int SignalGraph::total_latency_samples() const noexcept
{
  if (stereo_input_)
  {
    auto stereo_lane_lat = [&](int lane, int main_row, int sub_row) -> int
    {
      const auto& seg = stereo_splits_[static_cast<std::size_t>(lane)];
      if (!seg.enabled || seg.merge_col <= seg.split_col)
        return range_latency(main_row, 0, kMaxCols);
      const int la = range_latency(main_row, seg.split_col, seg.merge_col);
      const int lb = range_latency(sub_row,  seg.split_col, seg.merge_col);
      return range_latency(main_row, 0, seg.split_col) + std::max(la, lb) + range_latency(main_row, seg.merge_col, kMaxCols);
    };
    return std::max(stereo_lane_lat(0, 0, 2), stereo_lane_lat(1, 1, 3));
  }

  int sum = 0;
  int col = 0;
  while (col < kMaxCols)
  {
    int seg_idx = -1;
    for (int i = 0; i < kMaxSplits; ++i)
    {
      const auto& s = segments_[static_cast<std::size_t>(i)];
      if (s.enabled && s.split_col == col && s.merge_col > col)
      {
        seg_idx = i;
        break;
      }
    }
    if (seg_idx >= 0)
    {
      const auto& s = segments_[static_cast<std::size_t>(seg_idx)];
      sum += std::max(range_latency(0, s.split_col, s.merge_col),
                      range_latency(1, s.split_col, s.merge_col));
      col = s.merge_col;
    }
    else
    {
      sum += range_latency(0, col, col + 1);
      ++col;
    }
  }
  return sum;
}

void SignalGraph::process_range(int path, int col_begin, int col_end, float* buf, int n, const float* di_key) noexcept
{
  const int p = std::clamp(path, 0, kMaxRows - 1);
  const int b = std::clamp(col_begin, 0, kMaxCols);
  const int e = std::clamp(col_end, b, kMaxCols);
  auto& chain = paths_[static_cast<std::size_t>(p)];
  for (int i = b; i < e; ++i)
    chain[static_cast<std::size_t>(i)].process(buf, buf, n, di_key);
}

void SignalGraph::compute_pan_gains(float pan, float& gain_l, float& gain_r) noexcept
{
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

  float pan_al = 1.0f, pan_ar = 1.0f, pan_bl = 1.0f, pan_br = 1.0f;
  compute_pan_gains(merge_.pan_a, pan_al, pan_ar);
  compute_pan_gains(merge_.pan_b, pan_bl, pan_br);
  const float pol_b = merge_.invert_b ? -1.0f : 1.0f;

  // Collect sorted, non-overlapping enabled split segments for Mono multi-split mode.
  std::array<int, kMaxSplits> active_segs{};
  int num_active_segs = 0;
  if (!stereo_input_)
  {
    for (int i = 0; i < kMaxSplits; ++i)
    {
      if (segments_[static_cast<std::size_t>(i)].enabled)
        active_segs[static_cast<std::size_t>(num_active_segs++)] = i;
    }
    // Simple insertion sort over at most kMaxSplits (3) elements (avoids GCC 13 std::sort array-bounds false positive).
    for (int i = 1; i < num_active_segs; ++i)
    {
      const int key = active_segs[static_cast<std::size_t>(i)];
      const int key_col = segments_[static_cast<std::size_t>(key)].split_col;
      int j = i - 1;
      while (j >= 0 && segments_[static_cast<std::size_t>(active_segs[static_cast<std::size_t>(j)])].split_col > key_col)
      {
        active_segs[static_cast<std::size_t>(j + 1)] = active_segs[static_cast<std::size_t>(j)];
        --j;
      }
      active_segs[static_cast<std::size_t>(j + 1)] = key;
    }
  }

  int offset = 0;
  while (offset < num_samples)
  {
    const int k = std::min(chunk_cap, num_samples - offset);
    float* a = buf_a_.data();
    float* b = buf_b_.data();

    const float* src_l = in_l ? (in_l + offset) : nullptr;
    const float* src_r = in_r ? (in_r + offset) : src_l;

    // Capture raw DI sidechain before any block modifies the audio.
    float* di_l = buf_di_l_.data();
    float* di_r = buf_di_r_.data();
    if (src_l)
      std::memcpy(di_l, src_l, static_cast<std::size_t>(k) * sizeof(float));
    else
      std::fill_n(di_l, k, 0.0f);
    if (src_r)
      std::memcpy(di_r, src_r, static_cast<std::size_t>(k) * sizeof(float));
    else
      std::memcpy(di_r, di_l, static_cast<std::size_t>(k) * sizeof(float));

    // Mode A: True Stereo 2-Lane Parallel Chains (with optional independent splits on Lane L -> Row 2 and Lane R -> Row 3).
    if (stereo_input_)
    {
      auto run_stereo_lane = [&](int lane, int main_row, int sub_row, float* buf, const float* di) -> int
      {
        const auto& seg = stereo_splits_[static_cast<std::size_t>(lane)];
        if (!seg.enabled || seg.merge_col <= seg.split_col)
        {
          process_range(main_row, 0, kMaxCols, buf, k, di);
          return range_latency(main_row, 0, kMaxCols);
        }

        if (seg.split_col > 0)
          process_range(main_row, 0, seg.split_col, buf, k, di);

        float* sub = buf_sub_.data();
        if (seg.mode == SplitMode::Crossover)
        {
          auto& xo = stereo_crossovers_[static_cast<std::size_t>(lane)];
          for (int i = 0; i < k; ++i)
          {
            const float x = buf[i];
            xo.process_sample(x, buf[i], sub[i]);
          }
          xo.flush_tiny_state();
        }
        else
        {
          std::memcpy(sub, buf, static_cast<std::size_t>(k) * sizeof(float));
        }

        process_range(main_row, seg.split_col, seg.merge_col, buf, k, di);
        process_range(sub_row,  seg.split_col, seg.merge_col, sub, k, di);

        const int la = range_latency(main_row, seg.split_col, seg.merge_col);
        const int lb = range_latency(sub_row,  seg.split_col, seg.merge_col);
        const int pa = std::max(0, lb - la);
        const int pb = std::max(0, la - lb);
        for (int i = 0; i < k; ++i) buf[i] = st_pdc_a_[static_cast<std::size_t>(lane)].process_integer(buf[i], pa);
        for (int i = 0; i < k; ++i) sub[i] = st_pdc_b_[static_cast<std::size_t>(lane)].process_integer(sub[i], pb);

        for (int i = 0; i < k; ++i)
          buf[i] = 0.5f * (buf[i] + sub[i]);

        if (seg.merge_col < kMaxCols)
          process_range(main_row, seg.merge_col, kMaxCols, buf, k, di);

        return range_latency(main_row, 0, seg.split_col) + std::max(la, lb) + range_latency(main_row, seg.merge_col, kMaxCols);
      };

      std::memcpy(a, di_l, static_cast<std::size_t>(k) * sizeof(float));
      std::memcpy(b, di_r, static_cast<std::size_t>(k) * sizeof(float));

      const int lat_a = run_stereo_lane(0, 0, 2, a, di_l);
      const int lat_b = run_stereo_lane(1, 1, 3, b, di_r);
      const int pdc_a = std::max(0, lat_b - lat_a);
      const int pdc_b = std::max(0, lat_a - lat_b);
      for (int i = 0; i < k; ++i) a[i] = pdc_a_.process_integer(a[i], pdc_a);
      for (int i = 0; i < k; ++i) b[i] = pdc_b_.process_integer(b[i], pdc_b);

      phase_capture_.push(a, b, k);
      corr_meter_.process(a, b, k);

      for (int i = 0; i < k; ++i)
      {
        const float sa = a[i] * gain_a_.next();
        const float sb = b[i] * gain_b_.next() * pol_b;
        if (out_l) out_l[offset + i] = sa;
        if (out_r) out_r[offset + i] = sb;
      }

      offset += k;
      continue;
    }

    // Mode B: Pure Series (zero active split segments).
    if (num_active_segs == 0)
    {
      std::memcpy(a, di_l, static_cast<std::size_t>(k) * sizeof(float));

      const bool any_enabled = range_has_enabled(0, 0, kMaxCols);
      if (!any_enabled && src_r && src_r != src_l && out_r)
      {
        if (out_l && out_l != src_l)
          std::memcpy(out_l + offset, a, static_cast<std::size_t>(k) * sizeof(float));
        if (out_r != src_r)
          std::memcpy(out_r + offset, di_r, static_cast<std::size_t>(k) * sizeof(float));
      }
      else if (range_has_stereo_nam(0, 0, kMaxCols))
      {
        std::memcpy(b, di_r, static_cast<std::size_t>(k) * sizeof(float));
        process_range_stereo(0, 0, kMaxCols, a, b, k, di_l, di_r);
        for (int i = 0; i < k; ++i)
        {
          const float g = gain_a_.next();
          if (out_l) out_l[offset + i] = a[i] * g * pan_al;
          if (out_r) out_r[offset + i] = b[i] * g * pan_ar;
        }
      }
      else
      {
        process_range(0, 0, kMaxCols, a, k, di_l);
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

    // Mode C: Mono Multi-Split (up to 3 sequential non-overlapping parallel segments across cols 0..5).
    std::memcpy(a, di_l, static_cast<std::size_t>(k) * sizeof(float));
    float* pl = post_l_.data();
    float* pr = post_r_.data();
    bool stereo_out_valid = false;
    int col = 0;

    for (int s_ord = 0; s_ord < num_active_segs; ++s_ord)
    {
      const int seg_idx = active_segs[static_cast<std::size_t>(s_ord)];
      const auto& seg = segments_[static_cast<std::size_t>(seg_idx)];
      if (seg.split_col < col || seg.merge_col <= seg.split_col)
        continue;

      if (seg.split_col > col)
        process_range(0, col, seg.split_col, a, k, di_l);

      // Split into Row 0 (a) and Row 1 (b).
      if (seg.mode == SplitMode::Crossover)
      {
        auto& xo = crossovers_[static_cast<std::size_t>(seg_idx)];
        for (int i = 0; i < k; ++i)
        {
          const float x = a[i];
          xo.process_sample(x, a[i], b[i]);
        }
        xo.flush_tiny_state();
      }
      else
      {
        std::memcpy(b, a, static_cast<std::size_t>(k) * sizeof(float));
      }

      process_range(0, seg.split_col, seg.merge_col, a, k, di_l);
      process_range(1, seg.split_col, seg.merge_col, b, k, di_l);

      // Automatic PDC for this segment (always feed rings so latency changes never replay stale samples).
      const int par_lat_a = range_latency(0, seg.split_col, seg.merge_col);
      const int par_lat_b = range_latency(1, seg.split_col, seg.merge_col);
      const int pdc_a = std::max(0, par_lat_b - par_lat_a);
      const int pdc_b = std::max(0, par_lat_a - par_lat_b);
      {
        auto& dl = seg_pdc_a_[static_cast<std::size_t>(seg_idx)];
        for (int i = 0; i < k; ++i) a[i] = dl.process_integer(a[i], pdc_a);
      }
      {
        auto& dl = seg_pdc_b_[static_cast<std::size_t>(seg_idx)];
        for (int i = 0; i < k; ++i) b[i] = dl.process_integer(b[i], pdc_b);
      }

      const bool is_last_seg = (s_ord == num_active_segs - 1);
      if (is_last_seg)
      {
        phase_capture_.push(a, b, k);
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
          pl[i] = sa * pan_al + sb * pan_bl;
          pr[i] = sa * pan_ar + sb * pan_br;
        }
        corr_meter_.process(aa, bb, k);
        stereo_out_valid = true;
      }
      else
      {
        // Intermediate segment merges back to mono Row 0 for downstream blocks/splits.
        for (int i = 0; i < k; ++i)
          a[i] = 0.5f * (a[i] + b[i]);
      }

      col = seg.merge_col;
    }

    const bool has_post = (col < kMaxCols) && range_has_enabled(0, col, kMaxCols);
    if (has_post && stereo_out_valid)
    {
      for (int i = 0; i < k; ++i)
        a[i] = 0.5f * (pl[i] + pr[i]);
      process_range(0, col, kMaxCols, a, k, di_l);
      if (out_l) std::memcpy(out_l + offset, a, static_cast<std::size_t>(k) * sizeof(float));
      if (out_r) std::memcpy(out_r + offset, a, static_cast<std::size_t>(k) * sizeof(float));
    }
    else if (stereo_out_valid)
    {
      if (out_l) std::memcpy(out_l + offset, pl, static_cast<std::size_t>(k) * sizeof(float));
      if (out_r) std::memcpy(out_r + offset, pr, static_cast<std::size_t>(k) * sizeof(float));
    }
    else
    {
      if (col < kMaxCols)
        process_range(0, col, kMaxCols, a, k, di_l);
      if (out_l) std::memcpy(out_l + offset, a, static_cast<std::size_t>(k) * sizeof(float));
      if (out_r) std::memcpy(out_r + offset, a, static_cast<std::size_t>(k) * sizeof(float));
    }

    offset += k;
  }
}
} // namespace namevo::core
