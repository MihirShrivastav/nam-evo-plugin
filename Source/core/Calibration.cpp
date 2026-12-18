#include "core/Calibration.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <namturbo/cpu.h>
#include <namturbo/processor.h>

#include "core/Metering.h"

namespace namevo::core
{
ComputedCalibration Calibration::compute(const CalibrationParams& params,
                                         const namturbo::ModelInfo* info,
                                         std::optional<double> fallback_loudness_lufs) noexcept
{
  ComputedCalibration out{};
  double in_db = static_cast<double>(params.manual_input_trim_db);
  double in_r_db = params.input_trim_linked ? in_db : static_cast<double>(params.manual_input_trim_r_db);
  double out_db = static_cast<double>(params.manual_output_trim_db);

  if (info && params.input_calib_enabled)
  {
    if (auto cal = namturbo::input_calibration_db(*info, params.interface_input_dbu))
    {
      const double clamped = std::clamp(*cal, -24.0, 24.0);
      in_db += clamped;
      in_r_db += clamped;
      out.used_input_metadata = true;
    }
  }

  if (params.output_norm_enabled)
  {
    if (info)
    {
      if (auto norm = namturbo::output_normalization_db(*info, params.target_lufs))
      {
        out_db += std::clamp(*norm, -30.0, 30.0);
        out.used_output_metadata = true;
      }
      else if (fallback_loudness_lufs && std::isfinite(*fallback_loudness_lufs))
      {
        out_db += std::clamp(params.target_lufs - *fallback_loudness_lufs, -30.0, 30.0);
      }
    }
    else if (fallback_loudness_lufs && std::isfinite(*fallback_loudness_lufs))
    {
      out_db += std::clamp(params.target_lufs - *fallback_loudness_lufs, -30.0, 30.0);
    }
  }

  out.input_gain_db = static_cast<float>(std::clamp(in_db, -36.0, 36.0));
  out.input_gain_r_db = static_cast<float>(std::clamp(in_r_db, -36.0, 36.0));
  out.output_gain_db = static_cast<float>(std::clamp(out_db, -36.0, 36.0));
  return out;
}

std::optional<double> Calibration::measure_model_loudness_lufs(
    const std::shared_ptr<const namturbo::Model>& model,
    namturbo::Variant variant)
{
  if (!model || !namturbo::check_cpu().supported)
    return std::nullopt;

  const double sr = model->info().sample_rate > 0.0 ? model->info().sample_rate : 48000.0;
  constexpr int kBlock = 256;
  const int total_samples = static_cast<int>(std::round(sr * 0.6)); // 100 ms settle + 500 ms measure

  namturbo::Processor proc(model);
  namturbo::ProcessorConfig cfg{};
  cfg.sample_rate = sr;
  cfg.max_block = kBlock;
  cfg.variant = model->has(variant) ? variant : (model->has(namturbo::Variant::Full) ? namturbo::Variant::Full : namturbo::Variant::Lite);
  cfg.oversampling = namturbo::Oversampling::Off;
  cfg.monitoring = false;
  proc.prepare(cfg);

  // Build deterministic guitar-chord-spectrum probe normalized to -18 dBFS RMS.
  constexpr double kTwoPi = 6.28318530717958647692;
  constexpr double kFreqs[5] = {110.0, 164.81, 220.0, 329.63, 659.25};
  std::vector<float> probe(static_cast<std::size_t>(total_samples), 0.0f);
  double sum_sq = 0.0;
  for (int i = 0; i < total_samples; ++i)
  {
    const double t = static_cast<double>(i) / sr;
    double v = 0.0;
    for (int f = 0; f < 5; ++f)
      v += std::sin(kTwoPi * kFreqs[f] * t) / static_cast<double>(f + 1);
    probe[static_cast<std::size_t>(i)] = static_cast<float>(v);
    sum_sq += v * v;
  }
  const double rms = std::sqrt(sum_sq / static_cast<double>(total_samples));
  const double target_rms = namturbo::db_to_linear(-18.0);
  const float scale = rms > 1e-9 ? static_cast<float>(target_rms / rms) : 1.0f;
  for (float& s : probe)
    s *= scale;

  LufsMeter lufs;
  lufs.prepare(sr);

  const int in_ch = std::clamp(model->info().in_channels, 1, 8);
  const int out_ch = std::clamp(model->info().out_channels, 1, 8);
  std::vector<std::vector<float>> out_bufs(static_cast<std::size_t>(out_ch), std::vector<float>(kBlock, 0.0f));
  const float* in_ptrs[8] = {};
  float* out_ptrs[8] = {};
  for (int oc = 0; oc < out_ch; ++oc)
    out_ptrs[oc] = out_bufs[static_cast<std::size_t>(oc)].data();

  const int settle = static_cast<int>(std::round(sr * 0.1));
  for (int off = 0; off < total_samples; off += kBlock)
  {
    const int k = std::min(kBlock, total_samples - off);
    for (int ic = 0; ic < in_ch; ++ic)
      in_ptrs[ic] = probe.data() + off;
    proc.process_multi(in_ptrs, out_ptrs, k);
    if (off >= settle)
      lufs.process(out_ptrs[0], out_ch >= 2 ? out_ptrs[1] : out_ptrs[0], k);
  }

  const auto snap = lufs.snapshot();
  if (snap.integrated_lufs > -100.0f)
    return static_cast<double>(snap.integrated_lufs);
  if (snap.momentary_lufs > -100.0f)
    return static_cast<double>(snap.momentary_lufs);
  return std::nullopt;
}
} // namespace namevo::core
