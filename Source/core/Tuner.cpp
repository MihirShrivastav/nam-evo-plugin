#include "core/Tuner.h"

#include <algorithm>
#include <cmath>

namespace namevo::core
{
namespace
{
constexpr const char* kNoteNames[12] = {
  "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};
} // namespace

void Tuner::prepare(double sample_rate) noexcept
{
  sample_rate_ = std::max(8000.0, sample_rate);
  reset();
}

void Tuner::reset() noexcept
{
  ring_.fill(0.0f);
  write_pos_.store(0, std::memory_order_release);
  reset_smoothing();
}

void Tuner::reset_smoothing() const noexcept
{
  freq_hist_.fill(0.0f);
  freq_hist_count_ = 0;
  freq_hist_idx_ = 0;
  has_lock_ = false;
  locked_midi_ = 0;
  candidate_midi_ = 0;
  candidate_frames_ = 0;
  smooth_freq_ = 0.0f;
  smooth_cents_ = 0.0f;
  smooth_clarity_ = 0.0f;
  hold_frames_ = 0;
}

void Tuner::push(const float* mono_in, int n) noexcept
{
  if (!enabled_.load(std::memory_order_relaxed) || !mono_in || n <= 0)
    return;

  int pos = write_pos_.load(std::memory_order_relaxed);
  for (int i = 0; i < n; ++i)
  {
    ring_[static_cast<std::size_t>(pos)] = mono_in[i];
    pos = (pos + 1) & kMask;
  }
  write_pos_.store(pos, std::memory_order_release);
}

TunerResult Tuner::analyze() const
{
  if (!enabled_.load(std::memory_order_relaxed))
    return {};

  // Snapshot the latest 4096 samples from the ring (~85 ms @ 48 kHz for rock-solid low-E/drop-A lock).
  constexpr int kWin = 4096;
  std::array<float, kWin> buf{};
  const int end = write_pos_.load(std::memory_order_acquire);
  int pos = (end - kWin) & kMask;
  for (int i = 0; i < kWin; ++i)
  {
    buf[static_cast<std::size_t>(i)] = ring_[static_cast<std::size_t>(pos)];
    pos = (pos + 1) & kMask;
  }

  const float a4 = a4_hz_.load(std::memory_order_relaxed);
  const TunerResult raw = analyze_buffer(buf.data(), kWin, sample_rate_, a4);

  auto make_result = [&](int midi, float freq, float cents, float clarity) -> TunerResult
  {
    TunerResult out{};
    int note_idx = midi % 12;
    if (note_idx < 0)
      note_idx += 12;
    out.valid = true;
    out.freq_hz = freq;
    out.midi_note = midi;
    out.note_name = kNoteNames[note_idx];
    out.octave = (midi / 12) - 1;
    out.cents = cents;
    out.clarity = clarity;
    return out;
  };

  if (!raw.valid)
  {
    if (has_lock_ && hold_frames_ > 0)
    {
      --hold_frames_;
      return make_result(locked_midi_, smooth_freq_, smooth_cents_, smooth_clarity_);
    }
    reset_smoothing();
    return {};
  }

  // Reject single-frame octave jumps or pick-attack spikes via 5-frame median filter on frequency.
  freq_hist_[static_cast<std::size_t>(freq_hist_idx_)] = raw.freq_hz;
  freq_hist_idx_ = (freq_hist_idx_ + 1) % static_cast<int>(freq_hist_.size());
  if (freq_hist_count_ < static_cast<int>(freq_hist_.size()))
    ++freq_hist_count_;

  std::array<float, 5> sorted = freq_hist_;
  const int n = std::clamp(freq_hist_count_, 1, static_cast<int>(sorted.size()));
  for (int i = 1; i < n; ++i)
  {
    const float key = sorted[static_cast<std::size_t>(i)];
    int j = i - 1;
    while (j >= 0 && sorted[static_cast<std::size_t>(j)] > key)
    {
      sorted[static_cast<std::size_t>(j + 1)] = sorted[static_cast<std::size_t>(j)];
      --j;
    }
    sorted[static_cast<std::size_t>(j + 1)] = key;
  }
  const float med_freq = sorted[static_cast<std::size_t>(n / 2)];

  const double ref_a4 = std::clamp(static_cast<double>(a4), 415.0, 465.0);
  const double midi_exact = 69.0 + 12.0 * std::log2(static_cast<double>(med_freq) / ref_a4);
  const int med_midi = static_cast<int>(std::llround(midi_exact));

  // Note-change hysteresis: require 3 consistent frames (or very high clarity) before switching locked note.
  bool switched_note = false;
  if (!has_lock_)
  {
    has_lock_ = true;
    locked_midi_ = med_midi;
    candidate_midi_ = med_midi;
    candidate_frames_ = 0;
    switched_note = true;
  }
  else if (med_midi != locked_midi_)
  {
    if (med_midi == candidate_midi_)
      ++candidate_frames_;
    else
    {
      candidate_midi_ = med_midi;
      candidate_frames_ = 1;
    }
    if (candidate_frames_ >= 3 || (raw.clarity > 0.94f && candidate_frames_ >= 2))
    {
      locked_midi_ = med_midi;
      candidate_frames_ = 0;
      switched_note = true;
    }
  }
  else
  {
    candidate_frames_ = 0;
  }

  const float target_cents = std::clamp(static_cast<float>((midi_exact - static_cast<double>(locked_midi_)) * 100.0), -50.0f, 50.0f);
  if (switched_note)
  {
    smooth_freq_ = med_freq;
    smooth_cents_ = target_cents;
    smooth_clarity_ = raw.clarity;
  }
  else
  {
    // Calm, jitter-free needle glide (~120 ms time constant at 60 Hz).
    constexpr float kAlpha = 0.16f;
    smooth_freq_ += kAlpha * (med_freq - smooth_freq_);
    smooth_cents_ += kAlpha * (target_cents - smooth_cents_);
    smooth_clarity_ += kAlpha * (raw.clarity - smooth_clarity_);
  }

  hold_frames_ = 24; // ~400 ms hold at 60 Hz after string decays
  return make_result(locked_midi_, smooth_freq_, smooth_cents_, smooth_clarity_);
}

TunerResult Tuner::analyze_buffer(const float* samples, int count, double sample_rate, float a4_hz)
{
  TunerResult res{};
  if (!samples || count < 512 || sample_rate <= 0.0)
    return res;

  // Reject silence / weak noise floor (< -50 dBFS RMS) so ambient hum doesn't jitter the needle.
  double sum_sq = 0.0;
  for (int i = 0; i < count; ++i)
    sum_sq += static_cast<double>(samples[i]) * samples[i];
  const double rms = std::sqrt(sum_sq / static_cast<double>(count));
  if (rms < 0.0032)
    return res;

  const int half = count / 2;
  const int min_tau = std::max(2, static_cast<int>(std::floor(sample_rate / 1400.0)));
  const int max_tau = std::min(half - 2, static_cast<int>(std::ceil(sample_rate / 40.0)));
  if (max_tau <= min_tau)
    return res;

  std::vector<double> diff(static_cast<std::size_t>(max_tau + 1), 0.0);
  std::vector<double> cmnd(static_cast<std::size_t>(max_tau + 1), 1.0);

  // Step 1 & 2: Difference function and cumulative mean normalized difference (YIN).
  double running_sum = 0.0;
  for (int tau = 1; tau <= max_tau; ++tau)
  {
    double d = 0.0;
    for (int j = 0; j < half; ++j)
    {
      const double delta = static_cast<double>(samples[j]) - static_cast<double>(samples[j + tau]);
      d += delta * delta;
    }
    diff[static_cast<std::size_t>(tau)] = d;
    running_sum += d;
    cmnd[static_cast<std::size_t>(tau)] = (running_sum > 1e-12) ? (d * static_cast<double>(tau) / running_sum) : 1.0;
  }

  // Step 3: Absolute threshold (0.12) to pick first local minimum.
  constexpr double kThreshold = 0.12;
  int tau_est = -1;
  for (int tau = min_tau; tau <= max_tau; ++tau)
  {
    if (cmnd[static_cast<std::size_t>(tau)] < kThreshold)
    {
      while (tau + 1 <= max_tau && cmnd[static_cast<std::size_t>(tau + 1)] < cmnd[static_cast<std::size_t>(tau)])
        ++tau;
      tau_est = tau;
      break;
    }
  }

  // Fallback: global minimum if below 0.22 (rejects noisy pick attacks).
  if (tau_est < 0)
  {
    double best = 1.0;
    for (int tau = min_tau; tau <= max_tau; ++tau)
    {
      if (cmnd[static_cast<std::size_t>(tau)] < best)
      {
        best = cmnd[static_cast<std::size_t>(tau)];
        tau_est = tau;
      }
    }
    if (best > 0.22 || tau_est < 0)
      return res;
  }

  // Step 4: Parabolic interpolation around tau_est for sub-sample precision (< 0.5 cents).
  double better_tau = static_cast<double>(tau_est);
  if (tau_est > 1 && tau_est < max_tau)
  {
    const double s0 = cmnd[static_cast<std::size_t>(tau_est - 1)];
    const double s1 = cmnd[static_cast<std::size_t>(tau_est)];
    const double s2 = cmnd[static_cast<std::size_t>(tau_est + 1)];
    const double denom = 2.0 * (s0 - 2.0 * s1 + s2);
    if (std::abs(denom) > 1e-12)
    {
      const double delta = std::clamp((s0 - s2) / denom, -0.5, 0.5);
      better_tau += delta;
    }
  }

  const double freq = sample_rate / better_tau;
  if (freq < 35.0 || freq > 1500.0)
    return res;

  const double ref_a4 = std::clamp(static_cast<double>(a4_hz), 415.0, 465.0);
  const double midi_exact = 69.0 + 12.0 * std::log2(freq / ref_a4);
  const int midi_round = static_cast<int>(std::llround(midi_exact));
  const double cents = (midi_exact - static_cast<double>(midi_round)) * 100.0;

  int note_idx = midi_round % 12;
  if (note_idx < 0)
    note_idx += 12;

  res.valid = true;
  res.freq_hz = static_cast<float>(freq);
  res.midi_note = midi_round;
  res.note_name = kNoteNames[note_idx];
  res.octave = (midi_round / 12) - 1;
  res.cents = static_cast<float>(cents);
  res.clarity = static_cast<float>(std::clamp(1.0 - cmnd[static_cast<std::size_t>(tau_est)], 0.0, 1.0));
  return res;
}
} // namespace namevo::core
