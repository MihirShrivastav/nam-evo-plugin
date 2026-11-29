#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace namevo::core
{
struct WavData
{
  double sample_rate = 48000.0;
  int num_channels = 0;
  std::vector<float> left;
  std::vector<float> right; // empty if mono
  std::string error;

  [[nodiscard]] bool ok() const noexcept { return error.empty() && !left.empty(); }
};

// Pure C++ WAV loader supporting 16/24/32-bit PCM and 32/64-bit IEEE float (mono or stereo).
WavData load_wav_file(const std::filesystem::path& path);
WavData load_wav_memory(const void* data, std::size_t size);

// Windowed-sinc resampler for impulse responses; scales by src_sr / dst_sr to preserve DC gain.
std::vector<float> resample_ir(const std::vector<float>& input, double src_sr, double dst_sr);
} // namespace namevo::core
