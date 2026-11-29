#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

#include <namturbo/namturbo.h>

#include "core/Biquad.h"
#include "core/Fft.h"
#include "core/IrBlock.h"
#include "core/IrConvolver.h"
#include "core/NamBlock.h"
#include "core/RigEngine.h"
#include "core/SpscQueue.h"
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
} // namespace

int main(int argc, char** argv)
{
  test_version_and_runtime_linkage();
  test_spsc_queue();
  test_biquad_and_lr4();
  test_fft_roundtrip();
  test_wav_loader_and_resampler();
  test_ir_convolver_exactness();
  test_ir_block_controls();
  test_nam_block_real_model(argc > 1 ? argv[1] : nullptr);
  test_engine_passthrough();

  if (g_failures > 0)
  {
    std::fprintf(stderr, "%d test(s) failed\n", g_failures);
    return 1;
  }

  std::printf("nam_evo_core_tests: ALL PASSED (namturbo %s)\n", runtime_version_string());
  return 0;
}
