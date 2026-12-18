#include "core/RigEngine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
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
  in_calib_gain_r_.prepare(sample_rate_, 10.0);
  out_norm_gain_.prepare(sample_rate_, 10.0);
  st_gain_l_.prepare(sample_rate_, 10.0);
  st_gain_r_.prepare(sample_rate_, 10.0);
  st_width_.prepare(sample_rate_, 10.0);
  st_gain_l_.reset(1.0f);
  st_gain_r_.reset(1.0f);
  st_width_.reset(1.0f);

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
  clip_recording_.store(false, std::memory_order_release);
  clip_write_pos_.store(0, std::memory_order_release);
  clip_buf_.assign(static_cast<std::size_t>(std::ceil(sample_rate_ * 10.0)), 0.0f);

  update_calibration_gains();
  in_calib_gain_.reset(db_to_gain(computed_calib_.input_gain_db));
  in_calib_gain_r_.reset(db_to_gain(computed_calib_.input_gain_r_db));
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
  in_calib_gain_r_.reset(db_to_gain(computed_calib_.input_gain_r_db));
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

void RigEngine::set_stereo_output_params(const StereoOutputParams& params) noexcept
{
  stereo_out_ = params;
  if (!stereo_out_.enabled)
  {
    st_gain_l_.set_target(1.0f);
    st_gain_r_.set_target(1.0f);
    st_width_.set_target(1.0f);
    return;
  }
  const bool any_solo = stereo_out_.solo_l || stereo_out_.solo_r;
  const bool on_l = !stereo_out_.mute_l && (!any_solo || stereo_out_.solo_l);
  const bool on_r = !stereo_out_.mute_r && (!any_solo || stereo_out_.solo_r);
  st_gain_l_.set_target(on_l ? db_to_gain(stereo_out_.level_l_db) : 0.0f);
  st_gain_r_.set_target(on_r ? db_to_gain(stereo_out_.level_r_db) : 0.0f);
  st_width_.set_target(std::clamp(stereo_out_.width, 0.0f, 1.5f));
}

void RigEngine::arm_match_lr() noexcept
{
  match_sum_sq_l_ = 0.0;
  match_sum_sq_r_ = 0.0;
  match_samples_ = 0;
  match_lr_ready_.store(false, std::memory_order_relaxed);
  match_lr_armed_.store(true, std::memory_order_release);
}

bool RigEngine::poll_match_lr(float& out_delta_db) noexcept
{
  if (!match_lr_ready_.exchange(false, std::memory_order_acq_rel))
    return false;
  out_delta_db = match_lr_delta_db_.load(std::memory_order_relaxed);
  return true;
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
  in_calib_gain_r_.set_target(db_to_gain(computed_calib_.input_gain_r_db));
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

    // 1. Raw pre-amp input metering, DI tuner tap, and optional Tone2Vec clip capture.
    in_meter_.process(src_l, src_r, k);
    tuner_.push(src_l, k);
    if (clip_recording_.load(std::memory_order_acquire) && !clip_buf_.empty())
    {
      const std::size_t pos = clip_write_pos_.load(std::memory_order_relaxed);
      const std::size_t cap = clip_buf_.size();
      if (pos < cap)
      {
        const std::size_t n_copy = std::min(static_cast<std::size_t>(k), cap - pos);
        for (std::size_t i = 0; i < n_copy; ++i)
        {
          const float l = src_l ? src_l[i] : 0.0f;
          const float r = src_r ? src_r[i] : l;
          clip_buf_[pos + i] = 0.5f * (l + r);
        }
        const std::size_t next = pos + n_copy;
        clip_write_pos_.store(next, std::memory_order_release);
        if (next >= cap)
          clip_recording_.store(false, std::memory_order_release);
      }
      else
      {
        clip_recording_.store(false, std::memory_order_release);
      }
    }

    // 2. Apply input calibration & L/R trim gain into pre-allocated scratch buffers.
    float* wl = tmp_l_.data();
    float* wr = tmp_r_.data();
    if (in_calib_gain_.is_smoothing() || in_calib_gain_r_.is_smoothing())
    {
      for (int i = 0; i < k; ++i)
      {
        const float gl = in_calib_gain_.next();
        const float gr = in_calib_gain_r_.next();
        const float sl = src_l ? src_l[i] : 0.0f;
        const float sr = src_r ? src_r[i] : sl;
        wl[i] = sl * gl;
        wr[i] = sr * gr;
      }
    }
    else
    {
      const float gl = in_calib_gain_.current();
      const float gr = in_calib_gain_r_.current();
      if (gl == 1.0f && gr == 1.0f)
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
          const float sl = src_l ? src_l[i] : 0.0f;
          const float sr = src_r ? src_r[i] : sl;
          wl[i] = sl * gl;
          wr[i] = sr * gr;
        }
      }
    }

    // 2b. Smart Noise Gate (keyed from raw pre-amp DI, clamps to exact +0.0f when closed).
    gate_.process(src_l, src_r, wl, wr, k);

    // 3. Core signal graph (Series or Parallel Split/Merge + Automatic PDC + Phase Align).
    graph_.process(wl, wr, wl, wr, k);

    // 3b. Stereo Output Mixer (L/R Level, Mute/Solo, 400 ms Auto-Match L/R, Invert R, M/S Width).
    if (stereo_out_.enabled)
    {
      if (match_lr_armed_.load(std::memory_order_acquire))
      {
        const int target_samples = std::max(1, static_cast<int>(sample_rate_ * 0.4));
        for (int i = 0; i < k; ++i)
        {
          const double sl = static_cast<double>(wl[i]);
          const double sr = static_cast<double>(wr[i]);
          if (sl * sl + sr * sr > 1e-7) // Only accumulate while guitar signal is present
          {
            match_sum_sq_l_ += sl * sl;
            match_sum_sq_r_ += sr * sr;
            ++match_samples_;
          }
        }
        if (match_samples_ >= target_samples)
        {
          const double rms_l = std::sqrt(match_sum_sq_l_ / static_cast<double>(match_samples_) + 1e-12);
          const double rms_r = std::sqrt(match_sum_sq_r_ / static_cast<double>(match_samples_) + 1e-12);
          const float delta = std::clamp(static_cast<float>(20.0 * std::log10(rms_l / rms_r)), -18.0f, 18.0f);
          match_lr_delta_db_.store(delta, std::memory_order_relaxed);
          match_lr_armed_.store(false, std::memory_order_relaxed);
          match_lr_ready_.store(true, std::memory_order_release);
        }
      }

      const float pol_r = stereo_out_.invert_r ? -1.0f : 1.0f;
      for (int i = 0; i < k; ++i)
      {
        const float gl = st_gain_l_.next();
        const float gr = st_gain_r_.next() * pol_r;
        const float w = st_width_.next();
        const float l = wl[i] * gl;
        const float r = wr[i] * gr;
        if (std::abs(w - 1.0f) > 1e-4f)
        {
          const float mid = 0.5f * (l + r);
          const float side = 0.5f * (l - r) * w;
          wl[i] = mid + side;
          wr[i] = mid - side;
        }
        else
        {
          wl[i] = l;
          wr[i] = r;
        }
      }
    }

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

void RigEngine::start_clip_capture() noexcept
{
  clip_recording_.store(false, std::memory_order_release);
  clip_write_pos_.store(0, std::memory_order_release);
  if (!clip_buf_.empty())
    clip_recording_.store(true, std::memory_order_release);
}

std::vector<float> RigEngine::stop_clip_capture(double& out_sample_rate)
{
  clip_recording_.store(false, std::memory_order_release);
  out_sample_rate = sample_rate_;
  const std::size_t n = std::min(clip_write_pos_.load(std::memory_order_acquire), clip_buf_.size());
  return std::vector<float>(clip_buf_.begin(), clip_buf_.begin() + static_cast<std::ptrdiff_t>(n));
}

float RigEngine::clip_recorded_seconds() const noexcept
{
  const std::size_t n = clip_write_pos_.load(std::memory_order_acquire);
  return sample_rate_ > 0.0 ? static_cast<float>(static_cast<double>(n) / sample_rate_) : 0.0f;
}
} // namespace namevo::core
