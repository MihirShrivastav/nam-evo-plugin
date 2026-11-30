#include "core/RigEngine.h"

#include <algorithm>
#include <chrono>
#include <cstring>

#include <namturbo/cpu.h>

namespace namevo::core
{
void RigEngine::prepare(double sample_rate, int max_block_size)
{
  sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
  max_block_size_ = std::max(1, max_block_size);
  cpu_supported_ = namturbo::check_cpu().supported;

  in_calib_gain_.prepare(sample_rate_, 10.0);
  out_norm_gain_.prepare(sample_rate_, 10.0);

  graph_.prepare(sample_rate_, max_block_size_);
  gate_.prepare(sample_rate_);
  limiter_.prepare(sample_rate_, -0.3f);
  in_meter_.prepare(sample_rate_);
  out_meter_.prepare(sample_rate_);
  lufs_meter_.prepare(sample_rate_);
  tuner_.prepare(sample_rate_);
  monitor_.prepare(sample_rate_);

  tmp_l_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);
  tmp_r_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);

  update_calibration_gains();
  in_calib_gain_.reset(db_to_gain(computed_calib_.input_gain_db));
  out_norm_gain_.reset(db_to_gain(computed_calib_.output_gain_db));
}

void RigEngine::reset() noexcept
{
  graph_.reset();
  gate_.reset();
  limiter_.reset();
  in_meter_.reset();
  out_meter_.reset();
  lufs_meter_.reset();
  tuner_.reset();
  monitor_.reset();
  in_calib_gain_.reset(db_to_gain(computed_calib_.input_gain_db));
  out_norm_gain_.reset(db_to_gain(computed_calib_.output_gain_db));
}

const namturbo::ModelInfo* RigEngine::primary_model_info() const noexcept
{
  for (int i = 0; i < SignalGraph::kMaxBlocksPerPath; ++i)
  {
    const auto& s = graph_.slot(0, i);
    if (s.enabled && s.kind == BlockKind::Nam && s.nam.has_model())
      return s.nam.model_info();
  }
  return nullptr;
}

void RigEngine::set_calibration_params(const CalibrationParams& params) noexcept
{
  calib_params_ = params;
  update_calibration_gains();
}

void RigEngine::set_fallback_loudness_lufs(std::optional<double> lufs) noexcept
{
  fallback_loudness_lufs_ = lufs;
  update_calibration_gains();
}

void RigEngine::update_calibration_gains() noexcept
{
  computed_calib_ = Calibration::compute(calib_params_, primary_model_info(), fallback_loudness_lufs_);
  in_calib_gain_.set_target(db_to_gain(computed_calib_.input_gain_db));
  out_norm_gain_.set_target(db_to_gain(computed_calib_.output_gain_db));
}

void RigEngine::process(const float* in_l, const float* in_r,
                        float* out_l, float* out_r,
                        int num_samples) noexcept
{
  if (num_samples <= 0)
    return;

  const auto t0 = std::chrono::steady_clock::now();

  const int chunk_cap = std::max(1, static_cast<int>(tmp_l_.size()));
  int offset = 0;
  while (offset < num_samples)
  {
    const int k = std::min(chunk_cap, num_samples - offset);
    const float* src_l = in_l ? (in_l + offset) : nullptr;
    const float* src_r = in_r ? (in_r + offset) : nullptr;
    float* dst_l = out_l ? (out_l + offset) : nullptr;
    float* dst_r = out_r ? (out_r + offset) : nullptr;

    // 1. Raw pre-amp input metering & DI tuner tap.
    in_meter_.process(src_l, src_r, k);
    tuner_.push(src_l, k);

    // 2. Apply input calibration gain into pre-allocated scratch buffers.
    float* wl = tmp_l_.data();
    float* wr = tmp_r_.data();
    if (in_calib_gain_.is_smoothing())
    {
      for (int i = 0; i < k; ++i)
      {
        const float g = in_calib_gain_.next();
        wl[i] = src_l ? (src_l[i] * g) : 0.0f;
        wr[i] = src_r ? (src_r[i] * g) : wl[i];
      }
    }
    else
    {
      const float g = in_calib_gain_.current();
      if (g == 1.0f)
      {
        if (src_l) std::memcpy(wl, src_l, static_cast<std::size_t>(k) * sizeof(float));
        else std::fill_n(wl, k, 0.0f);
        if (src_r) std::memcpy(wr, src_r, static_cast<std::size_t>(k) * sizeof(float));
        else std::memcpy(wr, wl, static_cast<std::size_t>(k) * sizeof(float));
      }
      else
      {
        for (int i = 0; i < k; ++i)
        {
          wl[i] = src_l ? (src_l[i] * g) : 0.0f;
          wr[i] = src_r ? (src_r[i] * g) : wl[i];
        }
      }
    }

    // 2b. Smart Noise Gate (keyed from raw pre-amp DI, clamps to exact +0.0f when closed).
    gate_.process(src_l, src_r, wl, wr, k);

    // 3. Core signal graph (Series or Parallel Split/Merge + Automatic PDC + Phase Align).
    graph_.process(wl, wr, wl, wr, k);

    // 4. Smart output normalization gain.
    if (out_norm_gain_.is_smoothing())
    {
      for (int i = 0; i < k; ++i)
      {
        const float g = out_norm_gain_.next();
        wl[i] *= g;
        wr[i] *= g;
      }
    }
    else
    {
      const float g = out_norm_gain_.current();
      if (g != 1.0f)
      {
        for (int i = 0; i < k; ++i)
        {
          wl[i] *= g;
          wr[i] *= g;
        }
      }
    }

    // 5. Zero-latency output safety limiter (-0.3 dBFS ceiling when enabled).
    limiter_.process(wl, wr, k);

    // 6. Output peak/true-peak + BS.1770-4 LUFS metering.
    out_meter_.process(wl, wr, k);
    lufs_meter_.process(wl, wr, k);

    // 7. Write to host output buffers.
    if (dst_l)
      std::memcpy(dst_l, wl, static_cast<std::size_t>(k) * sizeof(float));
    if (dst_r)
      std::memcpy(dst_r, wr, static_cast<std::size_t>(k) * sizeof(float));

    offset += k;
  }

  const auto t1 = std::chrono::steady_clock::now();
  const double elapsed_us = std::chrono::duration<double, std::micro>(t1 - t0).count();
  monitor_.record_block(elapsed_us, num_samples, graph_.total_latency_samples());
}

void RigEngine::service()
{
  graph_.service();
}
} // namespace namevo::core
