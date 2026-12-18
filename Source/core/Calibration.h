#pragma once

#include <array>
#include <memory>
#include <optional>

#include <namturbo/model.h>

namespace namevo::core
{
struct InterfacePreset
{
  const char* name;
  double input_headroom_dbu; // 0 dBFS peak sine corresponds to this dBu RMS at the interface input
};

inline constexpr std::array<InterfacePreset, 7> kInterfacePresets = {{
  {"Focusrite Scarlett (3rd/4th Gen)", 12.5},
  {"Audient iD4 / iD14 / iD24", 12.0},
  {"MOTU M2 / M4", 10.0},
  {"Universal Audio Volt", 12.5},
  {"RME Babyface Pro FS", 13.0},
  {"SSL 2 / SSL 2+", 12.0},
  {"Custom", 12.0}
}};

struct CalibrationParams
{
  bool input_calib_enabled = true;
  double interface_input_dbu = 12.5;
  bool output_norm_enabled = true;
  double target_lufs = -18.0;
  float manual_input_trim_db = 0.0f;   // -24..+24 dB (Mono / Stereo Left)
  float manual_input_trim_r_db = 0.0f; // -24..+24 dB (Stereo Right when unlinked)
  bool input_trim_linked = true;
  float manual_output_trim_db = 0.0f;  // -24..+24 dB
};

struct ComputedCalibration
{
  float input_gain_db = 0.0f;
  float input_gain_r_db = 0.0f;
  float output_gain_db = 0.0f;
  bool used_input_metadata = false;
  bool used_output_metadata = false;
};

class Calibration
{
public:
  // Computes total input and output gain (dB) from CalibrationParams + optional ModelInfo
  // + optional offline-measured fallback loudness (when model.info().loudness_db is absent).
  static ComputedCalibration compute(const CalibrationParams& params,
                                     const namturbo::ModelInfo* info,
                                     std::optional<double> fallback_loudness_lufs = std::nullopt) noexcept;

  // Offline worker-thread fallback: drives a deterministic 0.5-second guitar-band probe at -18 dBFS RMS
  // through a temporary namturbo::Processor and returns its measured integrated LUFS.
  static std::optional<double> measure_model_loudness_lufs(const std::shared_ptr<const namturbo::Model>& model,
                                                           namturbo::Variant variant = namturbo::Variant::Lite);
};
} // namespace namevo::core
