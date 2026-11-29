#include "core/IrConvolver.h"

#include <algorithm>
#include <cstring>

namespace namevo::core
{
void IrConvolver::State::allocate()
{
  fdl.assign(static_cast<std::size_t>(kMaxTailParts) * static_cast<std::size_t>(kFftSize), {0.0f, 0.0f});
  reset_buffers();
}

void IrConvolver::State::reset_buffers() noexcept
{
  head_hist.fill(0.0f);
  head_pos = 0;
  ols_in.fill(0.0f);
  fill_pos = 0;
  tail_out.fill(0.0f);
  std::fill(fdl.begin(), fdl.end(), Radix2Fft::Complex{0.0f, 0.0f});
  fdl_head = 0;
}

IrConvolver::IrConvolver()
{
  fft_.prepare(kFftSize);
  active_.allocate();
  fading_.allocate();
}

std::shared_ptr<const IrConvolver::PreparedIr> IrConvolver::prepare_ir(const float* samples, std::size_t count)
{
  if (!samples || count == 0)
    return {};

  auto ir = std::make_shared<PreparedIr>();
  const int len = static_cast<int>(std::min<std::size_t>(count, static_cast<std::size_t>(kMaxIrSamples)));
  ir->length = len;

  const int head_len = std::min(len, kPartSize);
  for (int i = 0; i < head_len; ++i)
    ir->head[static_cast<std::size_t>(i)] = samples[i];

  if (len > kPartSize)
  {
    const int tail_len = len - kPartSize;
    const int num_parts = (tail_len + kPartSize - 1) / kPartSize;
    ir->num_tail_parts = std::min(num_parts, kMaxTailParts);
    ir->tail_spectra.resize(static_cast<std::size_t>(ir->num_tail_parts) * static_cast<std::size_t>(kFftSize));

    Radix2Fft fft;
    fft.prepare(kFftSize);
    std::array<float, kFftSize> padded{};
    for (int m = 0; m < ir->num_tail_parts; ++m)
    {
      padded.fill(0.0f);
      const int start = kPartSize + m * kPartSize;
      const int copy_n = std::min(kPartSize, len - start);
      for (int j = 0; j < copy_n; ++j)
        padded[static_cast<std::size_t>(j)] = samples[start + j];

      fft.forward_real(padded.data(),
                       ir->tail_spectra.data() + static_cast<std::size_t>(m) * static_cast<std::size_t>(kFftSize));
    }
  }

  return ir;
}

void IrConvolver::reset() noexcept
{
  active_.reset_buffers();
  fading_.reset_buffers();
  fading_.ir.reset();
  fade_pos_ = kSwapFadeSamples;
}

void IrConvolver::set_ir(std::shared_ptr<const PreparedIr> ir, bool crossfade) noexcept
{
  if (!ir)
  {
    clear_ir();
    return;
  }

  if (crossfade && active_.ir)
  {
    // Move current active state into fading_ (preserving its ring buffers for a seamless fade-out).
    std::swap(fading_, active_);
    active_.ir = std::move(ir);
    active_.reset_buffers();
    fade_pos_ = 0;
  }
  else
  {
    active_.ir = std::move(ir);
    active_.reset_buffers();
    fading_.ir.reset();
    fade_pos_ = kSwapFadeSamples;
  }
}

void IrConvolver::clear_ir() noexcept
{
  active_.ir.reset();
  active_.reset_buffers();
  fading_.ir.reset();
  fading_.reset_buffers();
  fade_pos_ = kSwapFadeSamples;
}

void IrConvolver::compute_next_tail_block(State& st) noexcept
{
  const auto& ir = *st.ir;
  if (ir.num_tail_parts <= 0)
  {
    st.tail_out.fill(0.0f);
    return;
  }

  // Advance FDL slot and store FFT([prev_block | curr_block]).
  st.fdl_head = (st.fdl_head + 1) % kMaxTailParts;
  Radix2Fft::Complex* fdl_slot =
      st.fdl.data() + static_cast<std::size_t>(st.fdl_head) * static_cast<std::size_t>(kFftSize);
  fft_.forward_real(st.ols_in.data(), fdl_slot);

  // Complex multiply-accumulate across all tail partitions.
  accum_scratch_.fill({0.0f, 0.0f});
  for (int m = 0; m < ir.num_tail_parts; ++m)
  {
    int slot_idx = st.fdl_head - m;
    if (slot_idx < 0)
      slot_idx += kMaxTailParts;

    const Radix2Fft::Complex* X =
        st.fdl.data() + static_cast<std::size_t>(slot_idx) * static_cast<std::size_t>(kFftSize);
    const Radix2Fft::Complex* H =
        ir.tail_spectra.data() + static_cast<std::size_t>(m) * static_cast<std::size_t>(kFftSize);

    for (int k = 0; k < kFftSize; ++k)
    {
      const float xr = X[k].re;
      const float xi = X[k].im;
      const float hr = H[k].re;
      const float hi = H[k].im;
      accum_scratch_[static_cast<std::size_t>(k)].re += xr * hr - xi * hi;
      accum_scratch_[static_cast<std::size_t>(k)].im += xr * hi + xi * hr;
    }
  }

  // Inverse FFT; keep the second half (valid linear convolution samples for the next P samples).
  fft_.inverse(accum_scratch_.data());
  for (int i = 0; i < kPartSize; ++i)
    st.tail_out[static_cast<std::size_t>(i)] = accum_scratch_[static_cast<std::size_t>(kPartSize + i)].re;
}

void IrConvolver::process_state(State& st, const float* in, float* out, int n) noexcept
{
  const auto& ir = *st.ir;
  const int head_len = std::min(ir.length, kPartSize);
  const float* h = ir.head.data();
  float* hist = st.head_hist.data();
  constexpr int kMask = kPartSize - 1;

  for (int i = 0; i < n; ++i)
  {
    const float x = in[i];

    // Write current sample into circular head history.
    hist[st.head_pos] = x;

    // Direct time-domain FIR for the first head_len samples (exact 0-sample latency).
    float y_head = 0.0f;
    int idx = st.head_pos;
    for (int k = 0; k < head_len; ++k)
    {
      y_head += h[k] * hist[idx];
      idx = (idx - 1) & kMask;
    }
    st.head_pos = (st.head_pos + 1) & kMask;

    // Add already-computed tail output sample for this position.
    const float y_tail = st.tail_out[static_cast<std::size_t>(st.fill_pos)];
    out[i] = y_head + y_tail;

    // Accumulate sample into second half of overlap-save input buffer.
    st.ols_in[static_cast<std::size_t>(kPartSize + st.fill_pos)] = x;
    ++st.fill_pos;

    if (st.fill_pos == kPartSize)
    {
      compute_next_tail_block(st);
      // Shift curr_block -> prev_block for the next overlap-save frame.
      std::memcpy(st.ols_in.data(), st.ols_in.data() + kPartSize,
                  static_cast<std::size_t>(kPartSize) * sizeof(float));
      st.fill_pos = 0;
    }
  }
}

void IrConvolver::process(const float* in, float* out, int n) noexcept
{
  if (n <= 0 || !out)
    return;
  if (!in)
  {
    std::fill_n(out, n, 0.0f);
    return;
  }
  if (!active_.ir)
  {
    if (in != out)
      std::memcpy(out, in, static_cast<std::size_t>(n) * sizeof(float));
    return;
  }

  if (fade_pos_ >= kSwapFadeSamples || !fading_.ir)
  {
    process_state(active_, in, out, n);
    return;
  }

  // Active crossfade from fading_ -> active_ in chunks up to kPartSize.
  int offset = 0;
  while (offset < n)
  {
    const int k = std::min(kPartSize, n - offset);
    if (fade_pos_ < kSwapFadeSamples && fading_.ir)
    {
      process_state(fading_, in + offset, fade_buf_.data(), k);
      process_state(active_, in + offset, out + offset, k);
      for (int i = 0; i < k; ++i)
      {
        if (fade_pos_ < kSwapFadeSamples)
        {
          const float w = static_cast<float>(fade_pos_) / static_cast<float>(kSwapFadeSamples);
          out[offset + i] = out[offset + i] * w + fade_buf_[static_cast<std::size_t>(i)] * (1.0f - w);
          ++fade_pos_;
        }
      }
      if (fade_pos_ >= kSwapFadeSamples)
        fading_.ir.reset();
    }
    else
    {
      process_state(active_, in + offset, out + offset, k);
    }
    offset += k;
  }
}
} // namespace namevo::core
