#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

#include <namturbo/namturbo.h>

#include "core/Biquad.h"
#include "core/Calibration.h"
#include "core/DelayLine.h"
#include "core/Fft.h"
#include "core/IrBlock.h"
#include "core/IrConvolver.h"
#include "core/Metering.h"
#include "core/NamBlock.h"
#include "core/NoiseGate.h"
#include "core/PhaseAligner.h"
#include "core/ResourceMonitor.h"
#include "core/RigEngine.h"
#include "core/SafetyLimiter.h"
#include "core/SignalGraph.h"
#include "core/SpscQueue.h"
#include "core/Tuner.h"
#include "core/Types.h"
#include "core/Version.h"
#include "core/WavLoader.h"

namespace
{
using namespace namevo::core;
constexpr double kPi = 3.14159265358979323846;

int g_failures = 0;

void check(bool cond, const char* msg)
{
  if (!cond)
  {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

void test_version_and_runtime_linkage()
{
  const auto v = namturbo::version();
  check(v.major == 1 && v.minor >= 2, "namturbo runtime version is >= 1.2.0");
  check(std::strcmp(runtime_version_string(), namturbo::version_string()) == 0,
        "runtime_version_string matches namturbo::version_string");
}

void test_spsc_queue()
{
  SpscQueue<int, 8> q;
  check(q.empty(), "SpscQueue starts empty");
  for (int i = 0; i < 7; ++i)
    check(q.push(i + 10), "SpscQueue push succeeds up to Capacity-1");
  check(!q.push(99), "SpscQueue push fails when full");

  for (int i = 0; i < 7; ++i)
  {
    int v = -1;
    check(q.pop(v) && v == i + 10, "SpscQueue FIFO pop matches");
  }
  int dummy = 0;
  check(!q.pop(dummy) && q.empty(), "SpscQueue empty after draining");
}

void test_biquad_and_lr4()
{
  // HPF at 200 Hz should attenuate DC to near zero.
  Biquad hpf;
  hpf.set_coeffs(Biquad::design_hpf(48000.0, 200.0));
  float last = 1.0f;
  for (int i = 0; i < 4000; ++i)
    last = hpf.process_sample(1.0f);
  check(std::abs(last) < 1e-4f, "HPF rejects DC");

  // LR4 crossover at 300 Hz: Low + High must sum flat across frequencies.
  LinkwitzRiley4 lr4;
  lr4.prepare(48000.0, 300.0);
  const double freqs[] = {60.0, 300.0, 1200.0, 6000.0};
  for (double f : freqs)
  {
    lr4.reset();
    double in_sq = 0.0;
    double sum_sq = 0.0;
    for (int i = 0; i < 4800; ++i)
    {
      const float x = static_cast<float>(std::sin(2.0 * kPi * f * i / 48000.0));
      float lo = 0.0f, hi = 0.0f;
      lr4.process_sample(x, lo, hi);
      if (i >= 2400)
      {
        const float s = lo + hi;
        in_sq += static_cast<double>(x) * x;
        sum_sq += static_cast<double>(s) * s;
      }
    }
    const double ratio_db = 10.0 * std::log10(sum_sq / in_sq);
    check(std::abs(ratio_db) < 0.05, "LR4 low+high sums flat within 0.05 dB");
  }
}

void test_fft_roundtrip()
{
  Radix2Fft fft;
  fft.prepare(256);
  std::vector<Radix2Fft::Complex> buf(256);
  std::vector<float> orig(256);
  for (int i = 0; i < 256; ++i)
  {
    orig[static_cast<std::size_t>(i)] = std::sin(0.13f * i) + 0.5f * std::cos(0.41f * i);
    buf[static_cast<std::size_t>(i)] = {orig[static_cast<std::size_t>(i)], 0.0f};
  }
  fft.forward(buf.data());
  fft.inverse(buf.data());
  float max_err = 0.0f;
  for (int i = 0; i < 256; ++i)
    max_err = std::max(max_err, std::abs(buf[static_cast<std::size_t>(i)].re - orig[static_cast<std::size_t>(i)]));
  check(max_err < 1e-5f, "Radix2Fft forward+inverse roundtrip < 1e-5");
}

void test_wav_loader_and_resampler()
{
  // Build a minimal 32-bit float mono WAV in memory.
  const uint32_t sr = 44100;
  const uint32_t num_frames = 64;
  const uint32_t data_bytes = num_frames * 4;
  std::vector<uint8_t> wav(44 + data_bytes, 0);
  auto put_u16 = [&](std::size_t off, uint16_t v)
  {
    wav[off] = static_cast<uint8_t>(v & 0xFF);
    wav[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
  };
  auto put_u32 = [&](std::size_t off, uint32_t v)
  {
    wav[off] = static_cast<uint8_t>(v & 0xFF);
    wav[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    wav[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    wav[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFF);
  };
  std::memcpy(wav.data() + 0, "RIFF", 4);
  put_u32(4, 36 + data_bytes);
  std::memcpy(wav.data() + 8, "WAVE", 4);
  std::memcpy(wav.data() + 12, "fmt ", 4);
  put_u32(16, 16);
  put_u16(20, 3); // IEEE float
  put_u16(22, 1); // mono
  put_u32(24, sr);
  put_u32(28, sr * 4);
  put_u16(32, 4);
  put_u16(34, 32);
  std::memcpy(wav.data() + 36, "data", 4);
  put_u32(40, data_bytes);
  for (uint32_t i = 0; i < num_frames; ++i)
  {
    const float v = (i == 16) ? 1.0f : 0.0f;
    std::memcpy(wav.data() + 44 + i * 4, &v, 4);
  }

  const auto loaded = load_wav_memory(wav.data(), wav.size());
  check(loaded.ok(), "load_wav_memory decodes 32-bit float WAV");
  check(loaded.sample_rate == 44100.0 && loaded.num_channels == 1, "WAV metadata matches");
  check(loaded.left.size() == num_frames && loaded.left[16] == 1.0f, "WAV impulse sample exact");

  const auto resampled = resample_ir(loaded.left, 44100.0, 48000.0);
  double dc = 0.0;
  for (float s : resampled)
    dc += s;
  check(std::abs(dc - 1.0) < 0.02, "resample_ir preserves DC gain within 2%");
}

void test_ir_convolver_exactness()
{
  // Create a multi-partition synthetic IR (1500 samples: spans head + 11 tail partitions).
  constexpr int kIrLen = 1500;
  std::vector<float> h(kIrLen, 0.0f);
  for (int i = 0; i < kIrLen; ++i)
  {
    const float env = std::exp(-static_cast<float>(i) / 300.0f);
    h[static_cast<std::size_t>(i)] = env * std::cos(0.19f * i) * 0.25f;
  }
  h[0] = 0.8f;
  h[127] = -0.35f;
  h[128] = 0.42f; // exact boundary between head and tail partition 0
  h[512] = -0.2f;

  // Create a test input signal (2048 samples).
  constexpr int kSigLen = 2048;
  std::vector<float> x(kSigLen, 0.0f);
  for (int i = 0; i < kSigLen; ++i)
    x[static_cast<std::size_t>(i)] = std::sin(0.07f * i) + 0.3f * std::sin(0.53f * i);

  // Brute-force reference direct convolution.
  std::vector<float> ref(kSigLen, 0.0f);
  for (int n = 0; n < kSigLen; ++n)
  {
    double acc = 0.0;
    const int kmax = std::min(n + 1, kIrLen);
    for (int k = 0; k < kmax; ++k)
      acc += static_cast<double>(h[static_cast<std::size_t>(k)]) *
             static_cast<double>(x[static_cast<std::size_t>(n - k)]);
    ref[static_cast<std::size_t>(n)] = static_cast<float>(acc);
  }

  // Run IrConvolver with irregular block sizes (17, 64, 128, 300, ...) to prove 0-latency & block-size invariance.
  IrConvolver conv;
  auto prep = IrConvolver::prepare_ir(h.data(), h.size());
  conv.set_ir(prep, false);
  check(conv.latency_samples() == 0, "IrConvolver reports 0 latency");

  std::vector<float> y(kSigLen, 0.0f);
  const int chunks[] = {17, 64, 128, 300, 1, 73, 256};
  int pos = 0;
  int ci = 0;
  while (pos < kSigLen)
  {
    const int k = std::min(chunks[ci % 7], kSigLen - pos);
    conv.process(x.data() + pos, y.data() + pos, k);
    pos += k;
    ++ci;
  }

  float max_err = 0.0f;
  for (int i = 0; i < kSigLen; ++i)
    max_err = std::max(max_err, std::abs(y[static_cast<std::size_t>(i)] - ref[static_cast<std::size_t>(i)]));
  check(max_err < 1e-4f, "IrConvolver matches direct convolution across head + tail partitions (< 1e-4)");

  // Crossfade swap to delta IR: must remain finite and settle to unity.
  const float delta[1] = {1.0f};
  auto prep_delta = IrConvolver::prepare_ir(delta, 1);
  conv.set_ir(prep_delta, true);
  std::vector<float> y_swap(256, 0.0f);
  conv.process(x.data(), y_swap.data(), 256);
  bool all_finite = true;
  for (float v : y_swap)
    if (!std::isfinite(v)) all_finite = false;
  check(all_finite, "IrConvolver crossfade swap stays finite");
  check(std::abs(y_swap[200] - x[200]) < 1e-5f, "IrConvolver settles to new delta IR after fade");
}

void test_ir_block_controls()
{
  IrBlock block;
  block.prepare(48000.0, 256);
  const float delta[1] = {1.0f};
  block.set_ir(IrConvolver::prepare_ir(delta, 1), false);

  IrParams p{};
  p.polarity_invert = true;
  p.delay_ms = 1.0f; // exactly 48 samples at 48 kHz
  p.mix = 1.0f;
  block.set_params(p);
  block.reset(); // snap delay smoother to 48 samples immediately

  std::vector<float> in(128, 0.0f), out(128, 0.0f);
  in[0] = 1.0f;
  block.process(in.data(), out.data(), 128);
  check(std::abs(out[48] - (-1.0f)) < 1e-4f, "IrBlock applies exact 1.0 ms (48-sample) delay + polarity invert");
}

void test_nam_block_real_model(const char* model_path)
{
  if (!model_path || !std::filesystem::exists(model_path))
  {
    std::printf("  (skipping NamBlock real-model test: model path not provided)\n");
    return;
  }
  if (!namturbo::check_cpu().supported)
  {
    std::printf("  (skipping NamBlock real-model test: CPU lacks AVX2+FMA)\n");
    return;
  }

  auto model = namturbo::Model::load(model_path);
  check(model != nullptr, "loaded test .nam model");

  // Compare NamBlock (unity gain, flat EQ, no tight HPF) against raw namturbo::Processor.
  NamBlock block;
  block.prepare(48000.0, 128);
  block.set_model(model, namturbo::Oversampling::Off, QualityMode::Full);
  check(block.has_model() && block.latency_samples() == 0, "NamBlock prepared with 0 latency at 48k 1x");

  namturbo::Processor ref(model);
  namturbo::ProcessorConfig cfg{};
  cfg.sample_rate = 48000.0;
  cfg.max_block = 128;
  cfg.variant = namturbo::Variant::Full;
  ref.prepare(cfg);

  std::vector<float> in(512), out_block(512), out_ref(512);
  for (int i = 0; i < 512; ++i)
    in[static_cast<std::size_t>(i)] = 0.25f * std::sin(0.05f * i);

  for (int off = 0; off < 512; off += 128)
  {
    block.process(in.data() + off, out_block.data() + off, 128);
    ref.process(in.data() + off, out_ref.data() + off, 128);
  }

  float max_diff = 0.0f;
  for (int i = 0; i < 512; ++i)
    max_diff = std::max(max_diff, std::abs(out_block[static_cast<std::size_t>(i)] - out_ref[static_cast<std::size_t>(i)]));
  check(max_diff == 0.0f, "NamBlock flat unity matches namturbo::Processor bit-for-bit");

  // Live gapless swap Full -> Lite.
  auto ticket = block.prepare_model_swap(model, namturbo::Variant::Lite);
  check(static_cast<bool>(ticket), "prepare_model_swap returned valid ticket");
  check(block.commit_model_swap(std::move(ticket)), "commit_model_swap succeeded");

  std::vector<float> out_swap(1024, 0.0f);
  for (int off = 0; off < 1024; off += 128)
    block.process(in.data() + (off % 512), out_swap.data() + off, 128);
  block.service();

  bool finite = true;
  for (float v : out_swap)
    if (!std::isfinite(v)) finite = false;
  check(finite, "NamBlock output remains finite during and after live swap");
  check(block.active_variant() == namturbo::Variant::Lite, "NamBlock switched to Lite after swap fade");
}

void test_engine_passthrough()
{
  RigEngine engine;
  engine.prepare(48000.0, 128);
  engine.safety_limiter().set_enabled(false);
  check(engine.sample_rate() == 48000.0, "sample_rate stored");
  check(engine.max_block_size() == 128, "max_block_size stored");
  check(engine.latency_samples() == 0, "RigEngine default has 0 latency");

  std::vector<float> in_l(128), in_r(128), out_l(128, 0.0f), out_r(128, 0.0f);
  for (int i = 0; i < 128; ++i)
  {
    in_l[static_cast<std::size_t>(i)] = std::sin(0.1f * static_cast<float>(i));
    in_r[static_cast<std::size_t>(i)] = std::cos(0.1f * static_cast<float>(i));
  }

  engine.process(in_l.data(), in_r.data(), out_l.data(), out_r.data(), 128);
  bool exact = true;
  for (int i = 0; i < 128; ++i)
  {
    const auto idx = static_cast<std::size_t>(i);
    if (out_l[idx] != in_l[idx] || out_r[idx] != in_r[idx])
    {
      exact = false;
      break;
    }
  }
  check(exact, "stereo pass-through preserves samples bit-for-bit");
}

void test_crossover_split_flat()
{
  SignalGraph g;
  g.prepare(48000.0, 256);
  SplitParams sp{};
  sp.mode = SplitMode::Crossover;
  sp.crossover_hz = 300.0f;
  g.set_split_params(sp);

  const double freqs[] = {60.0, 300.0, 1200.0, 6000.0};
  for (double f : freqs)
  {
    g.reset();
    double in_sq = 0.0, out_sq = 0.0;
    std::vector<float> in(256), out_l(256), out_r(256);
    for (int blk = 0; blk < 20; ++blk)
    {
      for (int i = 0; i < 256; ++i)
        in[static_cast<std::size_t>(i)] = static_cast<float>(std::sin(2.0 * kPi * f * (blk * 256 + i) / 48000.0));
      g.process(in.data(), in.data(), out_l.data(), out_r.data(), 256);
      if (blk >= 10)
      {
        for (int i = 0; i < 256; ++i)
        {
          in_sq += static_cast<double>(in[static_cast<std::size_t>(i)]) * in[static_cast<std::size_t>(i)];
          out_sq += static_cast<double>(out_l[static_cast<std::size_t>(i)]) * out_l[static_cast<std::size_t>(i)];
        }
      }
    }
    const double diff_db = 10.0 * std::log10(out_sq / in_sq);
    check(std::abs(diff_db) < 0.05, "SignalGraph Crossover split sums flat within 0.05 dB");
  }
}

void test_merge_pan_and_solo_mute()
{
  SignalGraph g;
  g.prepare(48000.0, 128);
  SplitParams sp{};
  sp.mode = SplitMode::StereoLR;
  g.set_split_params(sp);

  MergeParams mp{};
  mp.pan_a = -1.0f; // hard left
  mp.pan_b = +1.0f; // hard right
  mp.solo_a = true;
  g.set_merge_params(mp);
  g.reset();

  std::vector<float> in_l(128, 0.5f), in_r(128, 0.25f), out_l(128, 0.0f), out_r(128, 0.0f);
  g.process(in_l.data(), in_r.data(), out_l.data(), out_r.data(), 128);
  check(std::abs(out_l[64] - 0.5f) < 1e-4f && std::abs(out_r[64]) < 1e-4f,
        "Merge hard-pan + solo_a isolates Path A on Left only");
}

void test_phase_aligner_recovery()
{
  // Build a broadband guitar-like test signal, then create B = -delay(A, +1.37 ms).
  constexpr double kSr = 48000.0;
  constexpr int kN = 14400; // 300 ms
  constexpr float kDelayMs = 1.37f;
  const float delay_samples = static_cast<float>(kDelayMs * 0.001 * kSr);

  DelayLine dl;
  dl.prepare(512);
  std::vector<float> a(kN), b(kN);
  for (int i = 0; i < kN; ++i)
  {
    const double t = static_cast<double>(i) / kSr;
    const float x = static_cast<float>(
        0.5 * std::sin(2.0 * kPi * 110.0 * t) +
        0.4 * std::sin(2.0 * kPi * 246.94 * t) +
        0.3 * std::sin(2.0 * kPi * 440.0 * t) +
        0.2 * std::sin(2.0 * kPi * 880.0 * t));
    a[static_cast<std::size_t>(i)] = x;
    b[static_cast<std::size_t>(i)] = -dl.process_fractional(x, delay_samples);
  }

  const auto res = PhaseAligner::analyze_pair(a.data(), b.data(), kN, kSr, 5.0f, true);
  check(res.valid, "PhaseAligner returns valid result");
  check(res.invert_polarity, "PhaseAligner detects polarity inversion");
  check(!res.delay_on_b, "PhaseAligner places delay on Path A because Path B lags behind A");
  check(std::abs(res.delay_ms - kDelayMs) < 0.05f, "PhaseAligner recovers fractional delay within 0.05 ms");
  check(res.after_corr > 0.99f, "PhaseAligner achieves > 0.99 post-alignment correlation");
}

void test_live_phase_capture_and_correlation()
{
  SignalGraph g;
  g.prepare(48000.0, 256);
  SplitParams sp{};
  sp.mode = SplitMode::Y;
  g.set_split_params(sp);

  // Put a delta IR on Path A (0 delay) and a 1.25 ms delayed + inverted delta IR on Path B.
  const float delta[1] = {1.0f};
  auto prep = IrConvolver::prepare_ir(delta, 1);

  auto& sA = g.slot(0, 0);
  sA.enabled = true;
  sA.kind = BlockKind::Ir;
  sA.ir.set_ir(prep, false);

  auto& sB = g.slot(1, 0);
  sB.enabled = true;
  sB.kind = BlockKind::Ir;
  sB.ir.set_ir(prep, false);
  IrParams irp{};
  irp.delay_ms = 1.25f;
  irp.polarity_invert = true;
  sB.ir.set_params(irp);
  g.reset();

  // Drive a guitar-band signal and arm PhaseCaptureBuffer.
  check(g.phase_capture().arm(), "PhaseCaptureBuffer arms cleanly");
  std::vector<float> in(256), out_l(256), out_r(256);
  int sample_idx = 0;
  for (int blk = 0; blk < 80; ++blk)
  {
    for (int i = 0; i < 256; ++i, ++sample_idx)
    {
      const double t = static_cast<double>(sample_idx) / 48000.0;
      in[static_cast<std::size_t>(i)] = static_cast<float>(
          0.5 * std::sin(2.0 * kPi * 146.83 * t) +
          0.4 * std::sin(2.0 * kPi * 329.63 * t) +
          0.3 * std::sin(2.0 * kPi * 659.25 * t));
    }
    g.process(in.data(), in.data(), out_l.data(), out_r.data(), 256);
  }

  check(g.phase_capture().state() == PhaseCaptureBuffer::State::Ready,
        "PhaseCaptureBuffer reaches Ready state after 300 ms");
  const float corr_before = g.phase_correlation();

  const auto res = PhaseAligner::analyze_pair(
      g.phase_capture().buffer_a().data(),
      g.phase_capture().buffer_b().data(),
      g.phase_capture().captured_samples(),
      g.phase_capture().sample_rate(),
      5.0f, true);
  g.phase_capture().reset_to_idle();

  check(res.valid && res.invert_polarity && std::abs(res.delay_ms - 1.25f) < 0.05f,
        "Live phase capture recovers 1.25 ms + polarity flip");

  // Apply alignment to Merge node and verify live CorrelationMeter rises > 0.98.
  MergeParams mp = g.merge_params();
  mp.apply_alignment(res);
  g.set_merge_params(mp);
  g.reset();

  for (int blk = 0; blk < 80; ++blk)
  {
    for (int i = 0; i < 256; ++i, ++sample_idx)
    {
      const double t = static_cast<double>(sample_idx) / 48000.0;
      in[static_cast<std::size_t>(i)] = static_cast<float>(
          0.5 * std::sin(2.0 * kPi * 146.83 * t) +
          0.4 * std::sin(2.0 * kPi * 329.63 * t) +
          0.3 * std::sin(2.0 * kPi * 659.25 * t));
    }
    g.process(in.data(), in.data(), out_l.data(), out_r.data(), 256);
  }
  const float corr_after = g.phase_correlation();
  check(corr_after > 0.98f && corr_after > corr_before + 0.3f,
        "Live CorrelationMeter jumps to > 0.98 after applying Auto Phase Align");
}

void test_pdc_alignment(const char* model_path)
{
  if (!model_path || !std::filesystem::exists(model_path) || !namturbo::check_cpu().supported)
    return;

  auto model = namturbo::Model::load(model_path);
  SignalGraph g;
  g.prepare(48000.0, 256);

  SplitParams sp{};
  sp.mode = SplitMode::Y;
  g.set_split_params(sp);

  // Path A: NAM with 4x Oversampling (71 samples latency). Path B: clean unity (0 latency).
  auto& sA = g.slot(0, 0);
  sA.enabled = true;
  sA.kind = BlockKind::Nam;
  sA.nam.set_model(model, namturbo::Oversampling::X4, QualityMode::Lite);

  const int expected_lat = sA.nam.latency_samples();
  check(expected_lat > 0, "4x OS NAM block reports positive latency");
  check(g.total_latency_samples() == expected_lat, "SignalGraph reports max(latA, latB) latency");

  // Solo Path B (the 0-latency path) and send an impulse: PDC must delay Path B to exact expected_lat!
  MergeParams mp{};
  mp.solo_b = true;
  g.set_merge_params(mp);
  g.reset();

  std::vector<float> in(256, 0.0f), out_l(256, 0.0f), out_r(256, 0.0f);
  in[0] = 1.0f;
  g.process(in.data(), in.data(), out_l.data(), out_r.data(), 256);

  check(std::abs(out_l[static_cast<std::size_t>(expected_lat)] - 1.0f) < 1e-6f,
        "Automatic PDC delays shorter Path B by exact Path A 4x-OS latency");
  check(std::abs(out_l[0]) < 1e-6f, "Automatic PDC zeroes unaligned sample 0 on shorter path");
}

void test_lufs_and_level_meter()
{
  // -18 dBFS peak stereo 1 kHz sine => ITU-R BS.1770-4 stereo LUFS is -18.0 LUFS (within ~0.25 dB).
  constexpr double kSr = 48000.0;
  const float amp = db_to_gain(-18.0f);
  LufsMeter lufs;
  LevelMeter level;
  lufs.prepare(kSr);
  level.prepare(kSr);

  std::vector<float> buf(480);
  int idx = 0;
  for (int blk = 0; blk < 120; ++blk) // 1.2 s
  {
    for (int i = 0; i < 480; ++i, ++idx)
      buf[static_cast<std::size_t>(i)] = amp * static_cast<float>(std::sin(2.0 * kPi * 1000.0 * idx / kSr));
    lufs.process(buf.data(), buf.data(), 480);
    level.process(buf.data(), buf.data(), 480);
  }

  const auto ls = lufs.snapshot();
  const auto ms = level.snapshot();
  check(std::abs(ls.momentary_lufs - (-18.0f)) < 0.25f, "BS.1770-4 Momentary LUFS matches -18.0 within 0.25 LU");
  check(std::abs(ls.integrated_lufs - (-18.0f)) < 0.25f, "BS.1770-4 Integrated LUFS matches -18.0 within 0.25 LU");
  check(std::abs(ms.peak_l_db - (-18.0f)) < 0.15f && !ms.clipped, "LevelMeter peak reads -18.0 dBFS without clip");
}

void test_safety_limiter()
{
  SafetyLimiter lim;
  lim.prepare(48000.0, -0.3f);
  const float ceil_lin = db_to_gain(-0.3f);

  std::vector<float> l(256, 4.0f), r(256, -4.0f); // +12 dBFS overload
  lim.process(l.data(), r.data(), 256);

  float max_abs = 0.0f;
  for (int i = 0; i < 256; ++i)
    max_abs = std::max(max_abs, std::max(std::abs(l[static_cast<std::size_t>(i)]),
                                         std::abs(r[static_cast<std::size_t>(i)])));
  check(max_abs <= ceil_lin + 1e-4f, "SafetyLimiter clamps +12 dBFS overload to <= -0.3 dBFS ceiling");
  check(lim.gain_reduction_db() < -10.0f, "SafetyLimiter reports > 10 dB gain reduction");
}

void test_calibration_and_offline_lufs(const char* model_path)
{
  namturbo::ModelInfo info{};
  info.input_level_dbu = 12.0;
  info.loudness_db = -14.0;

  CalibrationParams cp{};
  cp.input_calib_enabled = true;
  cp.interface_input_dbu = 15.0; // +3 dB input calibration
  cp.output_norm_enabled = true;
  cp.target_lufs = -18.0;        // -4 dB output normalization

  const auto c = Calibration::compute(cp, &info);
  check(c.used_input_metadata && std::abs(c.input_gain_db - 3.0f) < 1e-4f,
        "Calibration computes +3.0 dB input gain from interface dBu - model dBu");
  check(c.used_output_metadata && std::abs(c.output_gain_db - (-4.0f)) < 1e-4f,
        "Calibration computes -4.0 dB output normalization from target - model loudness");

  if (model_path && std::filesystem::exists(model_path) && namturbo::check_cpu().supported)
  {
    auto model = namturbo::Model::load(model_path);
    const auto measured = Calibration::measure_model_loudness_lufs(model, namturbo::Variant::Lite);
    check(measured.has_value() && *measured > -60.0 && *measured < 6.0,
          "Offline LUFS fallback measures sensible loudness on real a2-example.nam");
  }
}

void test_yin_tuner()
{
  constexpr double kSr = 48000.0;
  constexpr int kN = 2048;
  struct NoteCase { double hz; const char* name; int octave; };
  const NoteCase cases[] = {
    {82.4069, "E", 2},
    {110.0000, "A", 2},
    {146.8324, "D", 3},
    {195.9977, "G", 3},
    {246.9417, "B", 3},
    {329.6276, "E", 4}
  };

  std::vector<float> buf(kN);
  for (const auto& tc : cases)
  {
    for (int i = 0; i < kN; ++i)
      buf[static_cast<std::size_t>(i)] = 0.5f * static_cast<float>(std::sin(2.0 * kPi * tc.hz * i / kSr));
    const auto r = Tuner::analyze_buffer(buf.data(), kN, kSr, 440.0f);
    check(r.valid && std::strcmp(r.note_name, tc.name) == 0 && r.octave == tc.octave && std::abs(r.cents) < 0.5f,
          "YIN tuner detects standard guitar string pitch within +-0.5 cents");
  }
}

void test_resource_monitor()
{
  ResourceMonitor mon;
  mon.prepare(48000.0);
  // 128 samples @ 48 kHz => budget = 2666.67 us.
  for (int i = 0; i < 32; ++i)
    mon.record_block(i == 31 ? 3000.0 : 26.6667, 128, 71);
  const auto snap = mon.snapshot();
  check(snap.xruns == 1, "ResourceMonitor counts 1 XRun when elapsed > budget");
  check(snap.cpu_pct_p50 > 0.5 && snap.cpu_pct_p50 < 2.0, "ResourceMonitor p50 CPU ~1.0%");
  check(snap.latency_samples == 71 && snap.latency_ms > 1.4 && snap.latency_ms < 1.6,
        "ResourceMonitor reports latency samples and ms");
}

void test_noise_gate_simple_and_zero_clamp()
{
  NoiseGate gate;
  gate.prepare(48000.0);
  NoiseGateParams gp{};
  gp.enabled = true;
  gp.advanced_multiband = false;
  gp.threshold_db = -40.0f;
  gp.hysteresis_db = 6.0f;
  gp.range_db = -120.0f; // hard mute -> exact +0.0f
  gp.preset = GatePreset::Tight;
  gate.set_params(gp);

  // 1. Feed loud 440 Hz guitar tone (-12 dBFS): gate must open and pass signal cleanly.
  std::vector<float> buf(256);
  const float amp = db_to_gain(-12.0f);
  for (int blk = 0; blk < 20; ++blk)
  {
    for (int i = 0; i < 256; ++i)
      buf[static_cast<std::size_t>(i)] = amp * static_cast<float>(std::sin(2.0 * kPi * 440.0 * (blk * 256 + i) / 48000.0));
    gate.process(buf.data(), buf.data(), buf.data(), nullptr, 256);
  }
  check(!gate.telemetry().gate_closed && gate.telemetry().gate_gain_db > -0.5f,
        "NoiseGate opens cleanly on -12 dBFS guitar signal");

  // 2. Feed quiet -70 dBFS noise for 500 ms: gate must close to exact +0.0f (0x00000000).
  const float noise_amp = db_to_gain(-70.0f);
  for (int blk = 0; blk < 100; ++blk)
  {
    for (int i = 0; i < 256; ++i)
      buf[static_cast<std::size_t>(i)] = noise_amp * static_cast<float>(std::sin(2.0 * kPi * 440.0 * (blk * 256 + i) / 48000.0));
    gate.process(buf.data(), buf.data(), buf.data(), nullptr, 256);
  }

  bool exact_pos_zero = true;
  for (float v : buf)
  {
    uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    if (bits != 0u)
    {
      exact_pos_zero = false;
      break;
    }
  }
  check(gate.telemetry().gate_closed && exact_pos_zero,
        "NoiseGate clamps closed output to exact +0.0f (0x00000000) for namturbo idle fast-path");
}

void test_noise_gate_multiband_flat_and_learn()
{
  // 1. Phase-compensated 4-band LR4 must sum flat (< 0.05 dB) when thresholds are below signal.
  NoiseGate gate;
  gate.prepare(48000.0);
  NoiseGateParams gp{};
  gp.enabled = true;
  gp.advanced_multiband = true;
  gp.threshold_db = -90.0f;
  gp.band_threshold_db = {-90.0f, -90.0f, -90.0f, -90.0f};
  gate.set_params(gp);

  const double freqs[] = {60.0, 300.0, 1500.0, 8000.0};
  for (double f : freqs)
  {
    gate.reset();
    double in_sq = 0.0, out_sq = 0.0;
    std::vector<float> in(400), out(400);
    for (int blk = 0; blk < 40; ++blk)
    {
      for (int i = 0; i < 400; ++i)
      {
        const float x = 0.25f * static_cast<float>(std::sin(2.0 * kPi * f * (blk * 400 + i) / 48000.0));
        in[static_cast<std::size_t>(i)] = x;
        out[static_cast<std::size_t>(i)] = x;
      }
      gate.process(in.data(), in.data(), out.data(), nullptr, 400);
      if (blk >= 20)
      {
        for (int i = 0; i < 400; ++i)
        {
          in_sq += static_cast<double>(in[static_cast<std::size_t>(i)]) * in[static_cast<std::size_t>(i)];
          out_sq += static_cast<double>(out[static_cast<std::size_t>(i)]) * out[static_cast<std::size_t>(i)];
        }
      }
    }
    const double diff_db = 10.0 * std::log10(out_sq / in_sq);
    check(std::abs(diff_db) < 0.05, "4-band phase-compensated LR4 multiband denoiser sums flat (< 0.05 dB)");
  }

  // 2. Test 1-second Learn Noise Floor on 60 Hz hum + 6 kHz hiss (-35 dBFS).
  gate.reset();
  gp.threshold_db = -90.0f; // keep main gate open so we test pure multiband denoiser
  gp.band_reduction_db = -36.0f;
  gate.set_params(gp);
  gate.start_learn();

  const float hum_amp = db_to_gain(-35.0f);
  std::vector<float> buf(256);
  int idx = 0;
  for (int blk = 0; blk < 200; ++blk) // > 1.0 s at 48 kHz
  {
    for (int i = 0; i < 256; ++i, ++idx)
    {
      const double t = static_cast<double>(idx) / 48000.0;
      buf[static_cast<std::size_t>(i)] = hum_amp * static_cast<float>(
          std::sin(2.0 * kPi * 60.0 * t) + std::sin(2.0 * kPi * 6000.0 * t));
    }
    gate.process(buf.data(), buf.data(), buf.data(), nullptr, 256);
  }

  const auto tel = gate.telemetry();
  check(tel.learn_just_finished && !tel.learning, "Multiband Learn Noise Floor completes after 1 second");
  check(tel.learned_thresholds_db[0] > -40.0f && tel.learned_thresholds_db[3] > -40.0f,
        "Learn sets Band 0 (60 Hz hum) and Band 3 (6 kHz hiss) thresholds above noise floor");

  // Run 20 more blocks of the same hum+hiss noise and verify multiband reduction > 10 dB.
  double in_sq = 0.0, out_sq = 0.0;
  for (int blk = 0; blk < 30; ++blk)
  {
    for (int i = 0; i < 256; ++i, ++idx)
    {
      const double t = static_cast<double>(idx) / 48000.0;
      const float x = hum_amp * static_cast<float>(
          std::sin(2.0 * kPi * 60.0 * t) + std::sin(2.0 * kPi * 6000.0 * t));
      buf[static_cast<std::size_t>(i)] = x;
      if (blk >= 15)
        in_sq += static_cast<double>(x) * x;
    }
    gate.process(buf.data(), buf.data(), buf.data(), nullptr, 256);
    if (blk >= 15)
    {
      for (float y : buf)
        out_sq += static_cast<double>(y) * y;
    }
  }
  const double atten_db = 10.0 * std::log10(out_sq / std::max(1e-18, in_sq));
  check(atten_db < -10.0, "Learned multiband denoiser attenuates 60 Hz hum + 6 kHz hiss by > 10 dB");
}

void test_nam_block_multichannel_and_sequential()
{
  if (!namturbo::check_cpu().supported)
    return;

  // Build a 1->2 stereo Linear .nam model where L = +0.5*x[n], R = -0.25*x[n-1]
  const std::string stereo_lin =
      R"({"version":"0.6.0","architecture":"Linear","sample_rate":48000.0,)"
      R"("config":{"receptive_field":2,"bias":false,"in_channels":1,"out_channels":2},)"
      R"("weights":[0.5,0.0,0.0,-0.25]})";
  auto m_stereo = namturbo::Model::load(stereo_lin.data(), stereo_lin.size());
  check(m_stereo->info().in_channels == 1 && m_stereo->info().out_channels == 2,
        "Loaded 1->2 stereo Linear .nam model via namturbo v1.3.0");

  // 1. SignalGraph Mode B routes 1->2 NAM model in true stereo (distinct L and R).
  auto g = std::make_unique<SignalGraph>();
  g->prepare(48000.0, 256);
  g->slot(0, 0).enabled = true;
  g->slot(0, 0).kind = BlockKind::Nam;
  g->slot(0, 0).nam.set_model(m_stereo);

  std::vector<float> in(64, 0.0f), out_l(64, 0.0f), out_r(64, 0.0f);
  in[0] = 1.0f;
  g->process(in.data(), in.data(), out_l.data(), out_r.data(), 64);

  check(std::abs(out_l[0] - 0.5f) < 1e-4f && std::abs(out_l[1]) < 1e-4f,
        "SignalGraph stereo NAM left output matches L impulse (+0.5 at t=0)");
  check(std::abs(out_r[0]) < 1e-4f && std::abs(out_r[1] - (-0.25f)) < 1e-4f,
        "SignalGraph stereo NAM right output matches R impulse (-0.25 at t=1)");

  // 2. Offline LUFS calibration works on 1->2 multichannel models.
  const auto lufs = Calibration::measure_model_loudness_lufs(m_stereo, namturbo::Variant::Full);
  check(lufs.has_value() && *lufs > -60.0 && *lufs < 0.0,
        "Calibration::measure_model_loudness_lufs succeeds on 1->2 stereo model");

  // 3. RigEngine lock-free live clip capture records mono mix without allocating on audio thread.
  auto rig = std::make_unique<RigEngine>();
  rig->prepare(48000.0, 256);
  rig->start_clip_capture();
  check(rig->is_clip_recording(), "RigEngine::start_clip_capture activates recording");
  std::vector<float> cl(256, 0.4f), cr(256, 0.2f), ol(256, 0.0f), or_(256, 0.0f);
  for (int b = 0; b < 4; ++b)
    rig->process(cl.data(), cr.data(), ol.data(), or_.data(), 256);
  double cap_sr = 0.0;
  const auto captured = rig->stop_clip_capture(cap_sr);
  check(!rig->is_clip_recording() && std::abs(cap_sr - 48000.0) < 1.0 && captured.size() == 1024u,
        "RigEngine::stop_clip_capture returns exact recorded sample count and rate");
  check(!captured.empty() && std::abs(captured[0] - 0.3f) < 1e-4f,
        "RigEngine clip capture records stereo-averaged mono input (0.5*(0.4+0.2)=0.3)");

  // 4. Independent Stereo L/R input trim scaling when unlinked.
  auto st_rig = std::make_unique<RigEngine>();
  st_rig->prepare(48000.0, 256);
  st_rig->graph().set_stereo_input(true);
  st_rig->safety_limiter().set_enabled(false);
  CalibrationParams cp{};
  cp.input_calib_enabled = false;
  cp.output_norm_enabled = false;
  cp.input_trim_linked = false;
  cp.manual_input_trim_db = 6.0206f;   // ~2.0x
  cp.manual_input_trim_r_db = -6.0206f; // ~0.5x
  st_rig->set_calibration_params(cp);
  st_rig->reset(); // snap smoothed gains to target
  std::vector<float> stl(256, 0.25f), str(256, 0.25f), stol(256, 0.0f), stor(256, 0.0f);
  st_rig->process(stl.data(), str.data(), stol.data(), stor.data(), 256);
  check(std::abs(stol[200] - 0.5f) < 1e-3f && std::abs(stor[200] - 0.125f) < 1e-3f,
        "RigEngine applies independent L (+6 dB) and R (-6 dB) input trims when unlinked");
}
} // namespace

int main(int argc, char** argv)
{
  const char* model_path = argc > 1 ? argv[1] : nullptr;
  test_version_and_runtime_linkage();
  test_spsc_queue();
  test_biquad_and_lr4();
  test_fft_roundtrip();
  test_wav_loader_and_resampler();
  test_ir_convolver_exactness();
  test_ir_block_controls();
  test_nam_block_real_model(model_path);
  test_engine_passthrough();
  test_crossover_split_flat();
  test_merge_pan_and_solo_mute();
  test_phase_aligner_recovery();
  test_live_phase_capture_and_correlation();
  test_pdc_alignment(model_path);
  test_lufs_and_level_meter();
  test_safety_limiter();
  test_calibration_and_offline_lufs(model_path);
  test_yin_tuner();
  test_resource_monitor();
  test_noise_gate_simple_and_zero_clamp();
  test_noise_gate_multiband_flat_and_learn();
  test_nam_block_multichannel_and_sequential();

  if (g_failures > 0)
  {
    std::fprintf(stderr, "%d test(s) failed\n", g_failures);
    return 1;
  }

  std::printf("nam_evo_core_tests: ALL PASSED (namturbo %s)\n", runtime_version_string());
  return 0;
}
