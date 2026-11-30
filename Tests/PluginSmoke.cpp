#include <cmath>
#include <cstdio>
#include <filesystem>
#include <thread>

#include <juce_events/juce_events.h>

#include "plugin/AssetLibrary.h"
#include "plugin/PluginProcessor.h"
#include "plugin/PresetManager.h"

namespace
{
using namespace namevo::plugin;

int g_failures = 0;

void check(bool cond, const char* msg)
{
  if (!cond)
  {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

void test_asset_library_and_portable_paths(const char* model_path)
{
  if (!model_path || !std::filesystem::exists(model_path))
    return;

  const juce::File model_file(model_path);
  const juce::File root_dir = model_file.getParentDirectory();

  AssetLibrary lib;
  check(lib.add_root(AssetKind::Nam, root_dir), "AssetLibrary adds NAM root folder");
  lib.rescan(AssetKind::Nam);

  const auto results = lib.search(AssetKind::Nam, "a2-example");
  check(!results.empty(), "AssetLibrary search finds a2-example.nam");

  const auto portable = lib.to_portable_path(AssetKind::Nam, model_file.getFullPathName());
  check(!juce::File::isAbsolutePath(portable), "to_portable_path returns relative path under root");
  const auto resolved = lib.resolve_portable_path(AssetKind::Nam, portable);
  check(juce::File(resolved) == model_file, "resolve_portable_path recovers exact file");

  check(lib.toggle_favorite(model_file.getFullPathName()), "toggle_favorite marks entry");
  check(lib.is_favorite(model_file.getFullPathName()), "is_favorite returns true");
}

void test_presets_and_templates()
{
  const auto tmpl = PresetManager::make_template(RigTemplate::DualStereoAmp);
  check(tmpl.split.mode == namevo::core::SplitMode::Y, "DualStereoAmp template uses Y-Split");
  check(std::abs(tmpl.merge.pan_a - (-0.85f)) < 1e-4f && std::abs(tmpl.merge.pan_b - 0.85f) < 1e-4f,
        "DualStereoAmp template pans L/R");

  const auto json = PresetManager::to_json(tmpl);
  RigPreset roundtrip{};
  check(PresetManager::from_json(json, roundtrip), "PresetManager JSON round-trip succeeds");
  check(roundtrip.name == tmpl.name && roundtrip.split.mode == tmpl.split.mode,
        "PresetManager preserves name and split mode");
  check(std::abs(roundtrip.merge.pan_a - tmpl.merge.pan_a) < 1e-4f,
        "PresetManager preserves merge pan");
}

void test_processor_smoke(const char* model_path)
{
  NamEvoAudioProcessor proc;
  proc.prepareToPlay(48000.0, 256);

  // Apply DualStereoAmp template, process stereo audio, verify finite output.
  proc.apply_template(RigTemplate::DualStereoAmp);

  juce::AudioBuffer<float> buf(2, 256);
  juce::MidiBuffer midi;
  for (int i = 0; i < 256; ++i)
  {
    const float v = 0.25f * std::sin(0.08f * static_cast<float>(i));
    buf.setSample(0, i, v);
    buf.setSample(1, i, v);
  }
  proc.processBlock(buf, midi);

  bool finite = true;
  for (int c = 0; c < 2; ++c)
    for (int i = 0; i < 256; ++i)
      if (!std::isfinite(buf.getSample(c, i)))
        finite = false;
  check(finite, "NamEvoAudioProcessor::processBlock produces finite stereo audio");

  // Test A/B snapshot toggle.
  check(proc.active_ab() == 0, "Starts on snapshot A");
  proc.toggle_ab();
  check(proc.active_ab() == 1, "Toggles to snapshot B");
  proc.apply_template(RigTemplate::BassCrossoverSplit);
  check(proc.engine().graph().split_params().mode == namevo::core::SplitMode::Crossover,
        "Snapshot B applies BassCrossoverSplit");
  proc.toggle_ab();
  check(proc.active_ab() == 0 && proc.engine().graph().split_params().mode == namevo::core::SplitMode::Y,
        "Toggling back to A restores DualStereoAmp Y-Split");

  // Test DAW state save/restore.
  juce::MemoryBlock state;
  proc.getStateInformation(state);
  check(state.getSize() > 32, "getStateInformation serializes non-empty JSON state");

  NamEvoAudioProcessor proc2;
  proc2.prepareToPlay(48000.0, 256);
  proc2.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
  check(proc2.engine().graph().split_params().mode == namevo::core::SplitMode::Y,
        "setStateInformation restores SplitMode::Y");

  // Optional async NAM load smoke test when test model is provided.
  if (model_path && std::filesystem::exists(model_path) && proc.engine().cpu_supported())
  {
    proc.load_nam_async(0, 0, juce::String(model_path));
    for (int iter = 0; iter < 100 && !proc.engine().graph().slot(0, 0).nam.has_model(); ++iter)
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    check(proc.engine().graph().slot(0, 0).nam.has_model(),
          "load_nam_async loads a2-example.nam onto Path A Slot 0");
    proc.processBlock(buf, midi);
  }
}
} // namespace

int main(int argc, char** argv)
{
  juce::ScopedJuceInitialiser_GUI juce_init;

  const char* model_path = argc > 1 ? argv[1] : nullptr;
  test_asset_library_and_portable_paths(model_path);
  test_presets_and_templates();
  test_processor_smoke(model_path);

  if (g_failures > 0)
  {
    std::fprintf(stderr, "%d plugin smoke test(s) failed\n", g_failures);
    return 1;
  }

  std::printf("nam_evo_plugin_smoke: ALL PASSED\n");
  return 0;
}
