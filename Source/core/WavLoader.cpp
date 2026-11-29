#include "core/WavLoader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace namevo::core
{
namespace
{
uint16_t read_u16_le(const uint8_t* p) noexcept
{
  return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t read_u32_le(const uint8_t* p) noexcept
{
  return static_cast<uint32_t>(p[0]) |
         (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}
} // namespace

WavData load_wav_file(const std::filesystem::path& path)
{
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f)
  {
    WavData res;
    res.error = "failed to open WAV file";
    return res;
  }
  const auto sz = f.tellg();
  if (sz < 44)
  {
    WavData res;
    res.error = "WAV file too small";
    return res;
  }
  std::vector<uint8_t> bytes(static_cast<std::size_t>(sz));
  f.seekg(0, std::ios::beg);
  if (!f.read(reinterpret_cast<char*>(bytes.data()), sz))
  {
    WavData res;
    res.error = "failed to read WAV file";
    return res;
  }
  return load_wav_memory(bytes.data(), bytes.size());
}

WavData load_wav_memory(const void* data, std::size_t size)
{
  WavData out;
  if (!data || size < 44)
  {
    out.error = "WAV buffer too small";
    return out;
  }

  const auto* bytes = static_cast<const uint8_t*>(data);
  if (std::memcmp(bytes, "RIFF", 4) != 0 || std::memcmp(bytes + 8, "WAVE", 4) != 0)
  {
    out.error = "not a RIFF/WAVE file";
    return out;
  }

  bool has_fmt = false;
  uint16_t audio_format = 0;
  uint16_t channels = 0;
  uint32_t sample_rate = 0;
  uint16_t bits_per_sample = 0;

  const uint8_t* pcm_data = nullptr;
  uint32_t pcm_size = 0;

  std::size_t pos = 12;
  while (pos + 8 <= size)
  {
    const uint8_t* chunk_id = bytes + pos;
    const uint32_t chunk_size = read_u32_le(bytes + pos + 4);
    pos += 8;
    if (pos + chunk_size > size)
      break;

    if (std::memcmp(chunk_id, "fmt ", 4) == 0 && chunk_size >= 16)
    {
      audio_format = read_u16_le(bytes + pos);
      channels = read_u16_le(bytes + pos + 2);
      sample_rate = read_u32_le(bytes + pos + 4);
      bits_per_sample = read_u16_le(bytes + pos + 14);
      if (audio_format == 0xFFFE && chunk_size >= 40)
      {
        // WAVE_FORMAT_EXTENSIBLE: subformat GUID starts at offset 24; first 2 bytes are format code.
        audio_format = read_u16_le(bytes + pos + 24);
      }
      has_fmt = true;
    }
    else if (std::memcmp(chunk_id, "data", 4) == 0)
    {
      pcm_data = bytes + pos;
      pcm_size = chunk_size;
    }

    pos += chunk_size + (chunk_size & 1u);
  }

  if (!has_fmt || !pcm_data || pcm_size == 0)
  {
    out.error = "missing fmt or data chunk";
    return out;
  }
  if (channels == 0 || channels > 8 || sample_rate == 0)
  {
    out.error = "unsupported WAV channel count or sample rate";
    return out;
  }
  if (audio_format != 1 && audio_format != 3)
  {
    out.error = "unsupported WAV format (only PCM and IEEE float supported)";
    return out;
  }

  const std::size_t bytes_per_sample = bits_per_sample / 8;
  const std::size_t frame_bytes = bytes_per_sample * channels;
  if (bytes_per_sample == 0 || frame_bytes == 0)
  {
    out.error = "invalid WAV bit depth";
    return out;
  }

  const std::size_t num_frames = pcm_size / frame_bytes;
  if (num_frames == 0)
  {
    out.error = "empty WAV data";
    return out;
  }

  out.sample_rate = static_cast<double>(sample_rate);
  out.num_channels = static_cast<int>(channels);
  out.left.resize(num_frames);
  if (channels >= 2)
    out.right.resize(num_frames);

  auto decode_sample = [&](const uint8_t* p) -> float
  {
    if (audio_format == 3 && bits_per_sample == 32)
    {
      float v = 0.0f;
      std::memcpy(&v, p, sizeof(float));
      return v;
    }
    if (audio_format == 3 && bits_per_sample == 64)
    {
      double v = 0.0;
      std::memcpy(&v, p, sizeof(double));
      return static_cast<float>(v);
    }
    if (audio_format == 1 && bits_per_sample == 16)
    {
      const auto s = static_cast<int16_t>(read_u16_le(p));
      return static_cast<float>(s) / 32768.0f;
    }
    if (audio_format == 1 && bits_per_sample == 24)
    {
      int32_t s = static_cast<int32_t>(p[0]) |
                  (static_cast<int32_t>(p[1]) << 8) |
                  (static_cast<int32_t>(p[2]) << 16);
      if (s & 0x800000)
        s |= ~0xFFFFFF;
      return static_cast<float>(s) / 8388608.0f;
    }
    if (audio_format == 1 && bits_per_sample == 32)
    {
      const auto s = static_cast<int32_t>(read_u32_le(p));
      return static_cast<float>(static_cast<double>(s) / 2147483648.0);
    }
    return 0.0f;
  };

  for (std::size_t i = 0; i < num_frames; ++i)
  {
    const uint8_t* frame = pcm_data + i * frame_bytes;
    out.left[i] = decode_sample(frame);
    if (channels >= 2)
      out.right[i] = decode_sample(frame + bytes_per_sample);
  }

  return out;
}

std::vector<float> resample_ir(const std::vector<float>& input, double src_sr, double dst_sr)
{
  if (input.empty() || src_sr <= 0.0 || dst_sr <= 0.0)
    return {};
  if (std::abs(src_sr - dst_sr) < 1e-3)
    return input;

  const double ratio = dst_sr / src_sr;
  const std::size_t out_len = std::max<std::size_t>(
      1, static_cast<std::size_t>(std::llround(static_cast<double>(input.size()) * ratio)));
  std::vector<float> out(out_len, 0.0f);

  constexpr int kHalfTaps = 16;
  constexpr double kPi = 3.14159265358979323846;
  const double cutoff = std::min(1.0, ratio);
  // Preserve DC gain of the impulse response: scale by src_sr / dst_sr = 1 / ratio,
  // combined with low-pass cutoff factor when downsampling.
  const double gain_scale = cutoff / ratio;

  const int in_len = static_cast<int>(input.size());
  for (std::size_t n = 0; n < out_len; ++n)
  {
    const double src_pos = static_cast<double>(n) / ratio;
    const int center = static_cast<int>(std::floor(src_pos));
    double acc = 0.0;

    for (int k = -kHalfTaps + 1; k <= kHalfTaps; ++k)
    {
      const int idx = center + k;
      if (idx < 0 || idx >= in_len)
        continue;
      const double x = src_pos - static_cast<double>(idx);
      const double sinc_arg = x * cutoff;
      const double sinc = (std::abs(sinc_arg) < 1e-9)
                              ? 1.0
                              : std::sin(kPi * sinc_arg) / (kPi * sinc_arg);
      const double win = 0.5 * (1.0 + std::cos(kPi * x / static_cast<double>(kHalfTaps)));
      acc += static_cast<double>(input[static_cast<std::size_t>(idx)]) * sinc * win;
    }

    out[n] = static_cast<float>(acc * gain_scale);
  }

  return out;
}
} // namespace namevo::core
