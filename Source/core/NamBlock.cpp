#include "core/NamBlock.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace namevo::core
{
namturbo::ProcessorConfig NamBlock::make_config(namturbo::Oversampling os, QualityMode quality) const noexcept
{
  namturbo::ProcessorConfig cfg{};
  cfg.sample_rate = sample_rate_;
  cfg.max_block = std::max(1, max_block_size_);
  cfg.variant = (quality == QualityMode::Lite) ? namturbo::Variant::Lite : namturbo::Variant::Full;
  cfg.resampler = namturbo::ResamplerQuality::Standard;
  cfg.oversampling = os;
  cfg.monitoring = true;
  cfg.swap_fade_ms = 10.0;
  cfg.adaptive.enabled = (quality == QualityMode::Auto);
  return cfg;
}

void NamBlock::prepare(double sample_rate, int max_block_size)
{
  sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
  max_block_size_ = std::max(1, max_block_size);

  in_gain_.prepare(sample_rate_, 10.0);
  out_gain_.prepare(sample_rate_, 10.0);
  in_gain_.reset(db_to_gain(params_.input_gain_db));
  out_gain_.reset(db_to_gain(params_.output_level_db));

  last_tight_hz_ = -1.0f;
  tight_hpf_.set_coeffs(Biquad::design_hpf(sample_rate_, params_.tight_hpf_hz));
  tight_hpf_.reset();

  eq_.prepare(sample_rate_);
  eq_.set_gains(params_.bass_db, params_.mid_db, params_.treble_db);

  scratch_.assign(static_cast<std::size_t>(max_block_size_), 0.0f);

  if (processor_)
  {
    prepared_os_ = static_cast<namturbo::Oversampling>(desired_os_.load(std::memory_order_relaxed));
    prepared_quality_ = static_cast<QualityMode>(desired_quality_.load(std::memory_order_relaxed));
    processor_->prepare(make_config(prepared_os_, prepared_quality_));
  }
}

void NamBlock::reset() noexcept
{
  tight_hpf_.reset();
  eq_.reset();
  in_gain_.reset(db_to_gain(params_.input_gain_db));
  out_gain_.reset(db_to_gain(params_.output_level_db));
  if (processor_)
    processor_->reset();
}

void NamBlock::set_model(std::shared_ptr<const namturbo::Model> model,
                         namturbo::Oversampling os,
                         QualityMode quality)
{
  params_.oversampling = os;
  params_.quality = quality;
  desired_os_.store(static_cast<int>(os), std::memory_order_relaxed);
  desired_quality_.store(static_cast<int>(quality), std::memory_order_relaxed);
  prepared_os_ = os;
  prepared_quality_ = quality;
  model_ = std::move(model);
  if (!model_)
  {
    processor_.reset();
    return;
  }

  auto proc = std::make_unique<namturbo::Processor>(model_);
  proc->prepare(make_config(os, quality));
  processor_ = std::move(proc);
}

void NamBlock::clear_model() noexcept
{
  processor_.reset();
  model_.reset();
  pending_swap_model_.reset();
}

namturbo::SwapTicket NamBlock::prepare_model_swap(std::shared_ptr<const namturbo::Model> model,
                                                  namturbo::Variant variant)
{
  if (!processor_ || !model)
    return {};
  pending_swap_model_ = model;
  return processor_->prepare_swap(std::move(model), variant);
}

bool NamBlock::commit_model_swap(namturbo::SwapTicket&& ticket)
{
  if (!processor_ || !ticket)
    return false;
  const bool ok = processor_->commit_swap(std::move(ticket));
  if (ok && pending_swap_model_)
    model_ = std::move(pending_swap_model_);
  else
    pending_swap_model_.reset();
  return ok;
}

void NamBlock::service()
{
  if (processor_)
    processor_->service();
}

bool NamBlock::needs_reprepare() const noexcept
{
  if (!processor_)
    return false;
  return desired_os_.load(std::memory_order_relaxed) != static_cast<int>(prepared_os_) ||
         desired_quality_.load(std::memory_order_relaxed) != static_cast<int>(prepared_quality_);
}

void NamBlock::reprepare_processor()
{
  if (!processor_)
    return;
  const auto next_os = static_cast<namturbo::Oversampling>(desired_os_.load(std::memory_order_relaxed));
  const auto next_qual = static_cast<QualityMode>(desired_quality_.load(std::memory_order_relaxed));
  try
  {
    processor_->prepare(make_config(next_os, next_qual));
    prepared_os_ = next_os;
    prepared_quality_ = next_qual;
  }
  catch (...)
  {
    // Keep previous prepared configuration if reprepare fails (never crash the host).
    desired_os_.store(static_cast<int>(prepared_os_), std::memory_order_relaxed);
    desired_quality_.store(static_cast<int>(prepared_quality_), std::memory_order_relaxed);
  }
}

void NamBlock::set_params(const NamParams& params) noexcept
{
  params_ = params;
  desired_os_.store(static_cast<int>(params_.oversampling), std::memory_order_relaxed);
  desired_quality_.store(static_cast<int>(params_.quality), std::memory_order_relaxed);
  in_gain_.set_target(db_to_gain(params_.input_gain_db));
  out_gain_.set_target(params_.mute ? 0.0f : db_to_gain(params_.output_level_db));
  eq_.set_gains(params_.bass_db, params_.mid_db, params_.treble_db);

  if (params_.tight_hpf_enabled && std::abs(params_.tight_hpf_hz - last_tight_hz_) > 1e-3f)
  {
    last_tight_hz_ = params_.tight_hpf_hz;
    tight_hpf_.set_coeffs(Biquad::design_hpf(sample_rate_, params_.tight_hpf_hz));
  }
}

void NamBlock::process(const float* in, float* out, int n) noexcept
{
  if (n <= 0 || !out)
    return;

  if (!in)
  {
    std::fill_n(out, n, 0.0f);
    return;
  }

  if (params_.bypass || !processor_)
  {
    if (!params_.bypass && params_.mute)
      std::fill_n(out, n, 0.0f);
    else if (in != out)
      std::memcpy(out, in, static_cast<std::size_t>(n) * sizeof(float));
    return;
  }

  // Process in chunks bounded by scratch_.size() so we never allocate even if host sends a larger block.
  const int chunk_cap = std::max(1, static_cast<int>(scratch_.size()));
  int offset = 0;
  while (offset < n)
  {
    const int k = std::min(chunk_cap, n - offset);
    float* buf = scratch_.data();
    const float* src = in + offset;
    float* dst = out + offset;

    // 1. Input gain (preserves exact +0.0f when input is +0.0f).
    if (in_gain_.is_smoothing())
    {
      for (int i = 0; i < k; ++i)
        buf[i] = src[i] * in_gain_.next();
    }
    else
    {
      const float g = in_gain_.current();
      if (g == 1.0f)
        std::memcpy(buf, src, static_cast<std::size_t>(k) * sizeof(float));
      else
      {
        for (int i = 0; i < k; ++i)
          buf[i] = src[i] * g;
      }
    }

    // 2. Optional pre-amp tight HPF.
    if (params_.tight_hpf_enabled)
      tight_hpf_.process_block(buf, buf, k);

    // 3. Optional Pre-EQ.
    if (params_.eq_placement == EqPlacement::Pre)
      eq_.process(buf, buf, k);

    // 4. NAM neural engine (namturbo v1.2.0).
    processor_->process(buf, buf, k);

    // 5. Optional Post-EQ.
    if (params_.eq_placement == EqPlacement::Post)
      eq_.process(buf, buf, k);

    // 6. Output level.
    if (out_gain_.is_smoothing())
    {
      for (int i = 0; i < k; ++i)
        dst[i] = buf[i] * out_gain_.next();
    }
    else
    {
      const float g = out_gain_.current();
      if (g == 1.0f)
        std::memcpy(dst, buf, static_cast<std::size_t>(k) * sizeof(float));
      else
      {
        for (int i = 0; i < k; ++i)
          dst[i] = buf[i] * g;
      }
    }

    offset += k;
  }
}

int NamBlock::latency_samples() const noexcept
{
  return (processor_ && !params_.bypass) ? processor_->latency_samples() : 0;
}

namturbo::Variant NamBlock::active_variant() const noexcept
{
  return processor_ ? processor_->variant() : namturbo::Variant::Full;
}

namturbo::PerfStats NamBlock::stats() const noexcept
{
  return processor_ ? processor_->stats() : namturbo::PerfStats{};
}

const namturbo::ModelInfo* NamBlock::model_info() const noexcept
{
  return processor_ ? &processor_->model_info() : nullptr;
}
} // namespace namevo::core
