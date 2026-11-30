#pragma once

#include <array>

#include <juce_core/juce_core.h>

#include "core/Calibration.h"
#include "core/IrBlock.h"
#include "core/NamBlock.h"
#include "core/NoiseGate.h"
#include "core/SignalGraph.h"
#include "plugin/AssetLibrary.h"

namespace namevo::plugin
{
enum class RigTemplate
{
  SingleAmpCab = 0,
  DualStereoAmp = 1,
  DualBlendedCab = 2,
  BassCrossoverSplit = 3
};

struct SlotState
{
  bool enabled = false;
  core::BlockKind kind = core::BlockKind::Nam;
  juce::String asset_path; // portable or absolute path to .nam or .wav
  core::NamParams nam{};
  core::IrParams ir{};
};

struct RigPreset
{
  juce::String name = "Default";
  core::NoiseGateParams gate{};
  core::CalibrationParams calibration{};
  bool safety_limiter_enabled = true;
  core::SplitParams split{};
  core::MergeParams merge{};
  std::array<std::array<SlotState, core::SignalGraph::kMaxBlocksPerPath>, 2> slots{};
};

// Human-readable JSON preset serialization with portable relative library paths
// and 4 one-click starting Rig Templates.
class PresetManager
{
public:
  static juce::File default_presets_dir();

  static RigPreset make_template(RigTemplate tmpl);

  static juce::String to_json(const RigPreset& preset, const AssetLibrary* library = nullptr);
  static bool from_json(const juce::String& json_text,
                        RigPreset& out_preset,
                        const AssetLibrary* library = nullptr);

  static bool save_to_file(const RigPreset& preset,
                           const juce::File& file,
                           const AssetLibrary* library = nullptr);
  static bool load_from_file(const juce::File& file,
                             RigPreset& out_preset,
                             const AssetLibrary* library = nullptr);
};
} // namespace namevo::plugin
