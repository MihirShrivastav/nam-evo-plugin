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
  core::NoiseGateParams gate{};
  bool gate_raw_di_key = true;
};

struct RigPreset
{
  juce::String name = "Default";
  core::NoiseGateParams gate{};
  core::CalibrationParams calibration{};
  bool input_mute = false;
  bool output_mute = false;
  bool safety_limiter_enabled = true;
  float limiter_ceiling_db = -0.3f;
  bool stereo_input = false;
  core::SplitParams split{};
  std::array<core::SplitSegment, core::SignalGraph::kMaxSplits> mono_splits{};
  std::array<core::SplitSegment, 2> stereo_splits{};
  core::MergeParams merge{};
  std::array<std::array<SlotState, core::SignalGraph::kMaxBlocksPerPath>, core::SignalGraph::kMaxRows> slots{};
};

// Human-readable JSON preset serialization (v2, backward-compatible with v1) with
// portable relative library paths, real OS preset folders, and 4 starting Rig Templates.
class PresetManager
{
public:
  static constexpr const char* kExtension = ".namevo";

  static juce::File default_presets_dir();
  static void ensure_default_folders();

  static juce::Array<juce::File> list_folders(const juce::File& root = default_presets_dir());
  static juce::Array<juce::File> list_presets_in(const juce::File& dir);
  static juce::Array<juce::File> list_all_presets(const juce::File& root = default_presets_dir());
  static juce::File create_folder(const juce::File& root, const juce::String& name);
  static juce::File duplicate_preset_file(const juce::File& file);
  static bool delete_preset_file(const juce::File& file);
  static juce::String sanitize_filename(const juce::String& name);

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
