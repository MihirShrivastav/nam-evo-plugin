#include "core/NoiseGate.h"

#include <algorithm>
#include <cmath>

#include "core/Types.h"

namespace namevo::core
{
void NoiseGate::MultibandChan::prepare(double sr) noexcept
{
  split_mid.prepare(sr, 800.0);
  ap_for_low.set_coeffs(Biquad::design_allpass(sr, 3500.0, 0.7071067811865476));
  ap_for_high.set_coeffs(Biquad::design_allpass(sr, 120.0, 0.7071067811865476));
  split_low.prepare(sr, 120.0);
  split_high.prepare(sr, 3500.0);
  reset();
}

void NoiseGate::MultibandChan::reset() noexcept
{
  split_mid.reset();
  ap_for_low.reset();
  ap_for_high.reset();
  split_low.reset();
  split_high.reset();
}

void NoiseGate::MultibandChan::split(float x, std::array<float, kNumBands>& bands) noexcept
{
  float lo_half = 0.0f, hi_half = 0.0f;
  split_mid.process_sample(x, lo_half, hi_half);

  lo_half = ap_for_low.process_sample(lo_half);
  hi_half = ap_for_high.process_sample(hi_half);

  split_low.process_sample(lo_half, bands[0], bands[1]);
  split_high.process_sample(hi_half, bands[2], bands[3]);
}

void NoiseGate::MultibandChan::flush_tiny_state() noexcept
{
  split_mid.flush_tiny_state();
  ap_for_low.flush_tiny_state();
  ap_for_high.flush_tiny_state();
  split_low.flush_tiny_state();
  split_high.flush_tiny_state();
}

void NoiseGate::prepare(double sample_rate) noexcept
{
  sample_rate_ = std::max(8000.0, sample_rate);
  sc_hpf_.set_coeffs(Biquad::design_hpf(sample_rate_, 100.0));
  sc_lpf_.set_coeffs(Biquad::design_lpf(sample_rate_, 4500.0));

  mb_l_.prepare(sample_rate_);
  mb_r_.prepare(sample_rate_);

  learn_total_samples_ = std::max(1024, static_cast<int>(std::round(sample_rate_ * 1.0)));

  env_attack_ = static_cast<float>(std::exp(-1.0 / (sample_rate_ * 0.0005)));
  env_release_ = static_cast<float>(std::exp(-1.0 / (sample_rate_ * 0.015)));
  band_env_att_ = static_cast<float>(std::exp(-1.0 / (sample_rate_ * 0.002)));
  band_env_rel_ = static_cast<float>(std::exp(-1.0 / (sample_rate_ * 0.040)));
  band_gain_att_ = static_cast<float>(std::exp(-1.0 / (sample_rate_ * 0.003)));
  band_gain_rel_ = static_cast<float>(std::exp(-1.0 / (sample_rate_ * 0.060)));

  update_timings();
  reset();
}

void NoiseGate::reset() noexcept
{
  sc_hpf_.reset();
  sc_lpf_.reset();
  mb_l_.reset();
  mb_r_.reset();

  env_ = 0.0f;
  gate_gain_ = 1.0f;
  is_open_ = true;
  hold_counter_ = 0;

  band_env_.fill(0.0f);
  band_gain_.fill(1.0f);

  learn_count_ = 0;
  learn_sum_sq_.fill(0.0);
  learn_req_.store(false, std::memory_order_relaxed);
  learn_active_.store(false, std::memory_order_relaxed);
  learn_progress_.store(0.0f, std::memory_order_relaxed);
  learn_finished_.store(false, std::memory_order_relaxed);

  out_gate_gain_db_.store(0.0f, std::memory_order_relaxed);
  out_gate_closed_.store(false, std::memory_order_relaxed);
  for (int b = 0; b < kNumBands; ++b)
  {
    out_band_gr_db_[static_cast<std::size_t>(b)].store(0.0f, std::memory_order_relaxed);
    learned_thresh_[static_cast<std::size_t>(b)].store(
        params_.band_threshold_db[static_cast<std::size_t>(b)], std::memory_order_relaxed);
  }
}

void NoiseGate::update_timings() noexcept
{
  double att_ms = 0.3;
  double hold_ms = 15.0;
  double rel_ms = 35.0;

  if (params_.preset == GatePreset::Natural)
  {
    att_ms = 1.0;
    hold_ms = 60.0;
    rel_ms = 140.0;
  }
  else if (params_.preset == GatePreset::Custom)
  {
    att_ms = 0.5;
    hold_ms = std::clamp(static_cast<double>(params_.hold_ms), 0.0, 500.0);
    rel_ms = std::clamp(static_cast<double>(params_.release_ms), 5.0, 1000.0);
  }

  gain_attack_ = static_cast<float>(std::exp(-1.0 / (sample_rate_ * att_ms * 0.001)));
  gain_release_ = static_cast<float>(std::exp(-1.0 / (sample_rate_ * rel_ms * 0.001)));
  hold_samples_ = static_cast<int>(std::round(sample_rate_ * hold_ms * 0.001));
}

void NoiseGate::set_params(const NoiseGateParams& params) noexcept
{
  params_ = params;
  params_.threshold_db = std::clamp(params_.threshold_db, -90.0f, -10.0f);
  params_.hysteresis_db = std::clamp(params_.hysteresis_db, 0.0f, 18.0f);
  params_.range_db = std::clamp(params_.range_db, -120.0f, 0.0f);
  params_.band_reduction_db = std::clamp(params_.band_reduction_db, -60.0f, 0.0f);
  update_timings();
}

void NoiseGate::start_learn() noexcept
{
  learn_finished_.store(false, std::memory_order_relaxed);
  learn_req_.store(true, std::memory_order_release);
}

void NoiseGate::cancel_learn() noexcept
{
  learn_req_.store(false, std::memory_order_release);
  learn_active_.store(false, std::memory_order_release);
  learn_progress_.store(0.0f, std::memory_order_relaxed);
}

void NoiseGate::process(const float* sc_l, const float* sc_r,
                        float* l, float* r,
                        int n) noexcept
{
  if (n <= 0 || !l)
    return;

  if (!params_.enabled)
  {
    out_gate_gain_db_.store(0.0f, std::memory_order_relaxed);
    out_gate_closed_.store(false, std::memory_order_relaxed);
    for (int b = 0; b < kNumBands; ++b)
      out_band_gr_db_[static_cast<std::size_t>(b)].store(0.0f, std::memory_order_relaxed);
    return;
  }

  if (learn_req_.exchange(false, std::memory_order_acquire))
  {
    learn_count_ = 0;
    learn_sum_sq_.fill(0.0);
    learn_active_.store(true, std::memory_order_release);
    learn_progress_.store(0.0f, std::memory_order_relaxed);
  }

  const bool learning = learn_active_.load(std::memory_order_relaxed);
  const float open_lin = db_to_gain(params_.threshold_db);
  const float close_lin = db_to_gain(params_.threshold_db - params_.hysteresis_db);
  const bool hard_mute = (params_.range_db <= -100.0f);
  const float min_gate_gain = hard_mute ? 0.0f : db_to_gain(params_.range_db);

  const float max_band_floor = db_to_gain(params_.band_reduction_db);
  std::array<float, kNumBands> band_thresh_lin{};
  for (int b = 0; b < kNumBands; ++b)
    band_thresh_lin[static_cast<std::size_t>(b)] = db_to_gain(params_.band_threshold_db[static_cast<std::size_t>(b)]);

  bool closed_all = true;
  float last_gate_gain = gate_gain_;
  std::array<float, kNumBands> min_band_gain = {1.0f, 1.0f, 1.0f, 1.0f};

  for (int i = 0; i < n; ++i)
  {
    // 1. Raw DI sidechain detection (guitar-band filtered).
    const float raw_sc = sc_l ? (sc_r ? 0.5f * (sc_l[i] + sc_r[i]) : sc_l[i]) : l[i];
    const float sc_filt = sc_lpf_.process_sample(sc_hpf_.process_sample(raw_sc));
    const float det = std::abs(sc_filt);

    if (det > env_)
      env_ = det + env_attack_ * (env_ - det);
    else
      env_ = det + env_release_ * (env_ - det);

    if (is_open_)
    {
      if (env_ < close_lin)
      {
        if (hold_counter_ > 0)
          --hold_counter_;
        else
          is_open_ = false;
      }
      else
      {
        hold_counter_ = hold_samples_;
      }
    }
    else
    {
      if (env_ >= open_lin)
      {
        is_open_ = true;
        hold_counter_ = hold_samples_;
      }
    }

    const float target_g = is_open_ ? 1.0f : min_gate_gain;
    const float coeff = (target_g > gate_gain_) ? gain_attack_ : gain_release_;
    gate_gain_ = target_g + coeff * (gate_gain_ - target_g);
    last_gate_gain = gate_gain_;

    // Exact +0.0f clamp when hard-muted and fully closed -> engages namturbo idle-silence fast path!
    const bool sample_closed = hard_mute && !is_open_ && (gate_gain_ < 1e-5f);
    if (!sample_closed)
      closed_all = false;

    float xl = l[i];
    float xr = r ? r[i] : xl;

    // 2. Optional 4-band Multiband Denoiser (or noise floor learning pass).
    if (params_.advanced_multiband || learning)
    {
      std::array<float, kNumBands> bl{}, br{};
      mb_l_.split(xl, bl);
      if (r && r != l)
        mb_r_.split(xr, br);
      else
        br = bl;

      if (learning)
      {
        for (int b = 0; b < kNumBands; ++b)
        {
          const auto idx = static_cast<std::size_t>(b);
          const double v = 0.5 * (static_cast<double>(bl[idx]) * bl[idx] +
                                  static_cast<double>(br[idx]) * br[idx]);
          learn_sum_sq_[idx] += v;
        }
        ++learn_count_;
        if (learn_count_ >= learn_total_samples_)
        {
          for (int b = 0; b < kNumBands; ++b)
          {
            const auto idx = static_cast<std::size_t>(b);
            const double rms = std::sqrt(learn_sum_sq_[idx] / static_cast<double>(learn_total_samples_));
            // Peak-to-RMS crest (+3 dB for sine, ~6-9 dB for noise) + 6 dB margin above noise floor.
            const float thresh = std::clamp(gain_to_db(static_cast<float>(rms)) + 9.0f, -85.0f, -15.0f);
            params_.band_threshold_db[idx] = thresh;
            band_thresh_lin[idx] = db_to_gain(thresh);
            learned_thresh_[idx].store(thresh, std::memory_order_relaxed);
          }
          learn_active_.store(false, std::memory_order_release);
          learn_progress_.store(1.0f, std::memory_order_relaxed);
          learn_finished_.store(true, std::memory_order_release);
        }
      }

      if (params_.advanced_multiband)
      {
        float sum_l = 0.0f;
        float sum_r = 0.0f;
        for (int b = 0; b < kNumBands; ++b)
        {
          const auto idx = static_cast<std::size_t>(b);
          const float bdet = std::max(std::abs(bl[idx]), std::abs(br[idx]));
          const float ec = (bdet > band_env_[idx]) ? band_env_att_ : band_env_rel_;
          band_env_[idx] = bdet + ec * (band_env_[idx] - bdet);

          // Smooth 4:1 downward expansion below band threshold down to max_band_floor.
          float bg_target = 1.0f;
          const float th = band_thresh_lin[idx];
          if (th > 1e-6f && band_env_[idx] < th)
          {
            const float ratio = band_env_[idx] / th; // 0..1
            const float r2 = ratio * ratio;
            bg_target = std::max(max_band_floor, r2 * r2);
          }
          const float gc = (bg_target > band_gain_[idx]) ? band_gain_att_ : band_gain_rel_;
          band_gain_[idx] = bg_target + gc * (band_gain_[idx] - bg_target);
          min_band_gain[idx] = std::min(min_band_gain[idx], band_gain_[idx]);

          sum_l += bl[idx] * band_gain_[idx];
          sum_r += br[idx] * band_gain_[idx];
        }
        xl = sum_l;
        xr = sum_r;
      }
    }

    // 3. Apply main gate gain (exact +0.0f when fully closed).
    if (sample_closed)
    {
      l[i] = 0.0f;
      if (r)
        r[i] = 0.0f;
    }
    else
    {
      l[i] = xl * gate_gain_;
      if (r)
        r[i] = xr * gate_gain_;
    }
  }

  sc_hpf_.flush_tiny_state();
  sc_lpf_.flush_tiny_state();
  if (params_.advanced_multiband || learning)
  {
    mb_l_.flush_tiny_state();
    mb_r_.flush_tiny_state();
  }

  if (learn_active_.load(std::memory_order_relaxed))
  {
    learn_progress_.store(
        std::clamp(static_cast<float>(learn_count_) / static_cast<float>(learn_total_samples_), 0.0f, 1.0f),
        std::memory_order_relaxed);
  }

  out_gate_gain_db_.store(closed_all ? -120.0f : gain_to_db(last_gate_gain), std::memory_order_relaxed);
  out_gate_closed_.store(closed_all, std::memory_order_relaxed);
  for (int b = 0; b < kNumBands; ++b)
  {
    const auto idx = static_cast<std::size_t>(b);
    out_band_gr_db_[idx].store(params_.advanced_multiband ? gain_to_db(min_band_gain[idx]) : 0.0f,
                               std::memory_order_relaxed);
  }
}

NoiseGateTelemetry NoiseGate::telemetry() const noexcept
{
  NoiseGateTelemetry t{};
  t.gate_gain_db = out_gate_gain_db_.load(std::memory_order_relaxed);
  t.gate_closed = out_gate_closed_.load(std::memory_order_relaxed);
  t.learning = learn_active_.load(std::memory_order_relaxed);
  t.learn_progress = learn_progress_.load(std::memory_order_relaxed);
  t.learn_just_finished = learn_finished_.load(std::memory_order_acquire);
  for (int b = 0; b < kNumBands; ++b)
  {
    const auto idx = static_cast<std::size_t>(b);
    t.band_gr_db[idx] = out_band_gr_db_[idx].load(std::memory_order_relaxed);
    t.learned_thresholds_db[idx] = learned_thresh_[idx].load(std::memory_order_relaxed);
  }
  return t;
}
} // namespace namevo::core
