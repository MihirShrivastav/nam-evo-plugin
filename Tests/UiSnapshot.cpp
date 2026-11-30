#include <cstdio>
#include <filesystem>

#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>

#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

namespace
{
void save_snapshot(namevo::plugin::NamEvoAudioProcessorEditor& ed, const juce::File& out_file)
{
  ed.setSize(1120, 640);
  juce::Image img(juce::Image::ARGB, 1120, 640, true);
  {
    juce::Graphics g(img);
    ed.paintEntireComponent(g, false);
  }
  out_file.getParentDirectory().createDirectory();
  out_file.deleteFile();
  juce::FileOutputStream os(out_file);
  if (os.openedOk())
  {
    juce::PNGImageFormat png;
    png.writeImageToStream(img, os);
    std::printf("Wrote snapshot: %s\n", out_file.getFullPathName().toRawUTF8());
  }
}
} // namespace

int main(int argc, char** argv)
{
  juce::ScopedJuceInitialiser_GUI juce_init;

  const juce::File out_dir = (argc > 1)
      ? juce::File(argv[1])
      : juce::File::getCurrentWorkingDirectory().getChildFile("ui_snapshots");

  namevo::plugin::NamEvoAudioProcessor proc;
  proc.prepareToPlay(48000.0, 256);

  juce::AudioBuffer<float> buf(2, 256);
  juce::MidiBuffer midi;
  for (int blk = 0; blk < 20; ++blk)
  {
    for (int i = 0; i < 256; ++i)
    {
      const float v = 0.22f * std::sin(0.08f * static_cast<float>(blk * 256 + i));
      buf.setSample(0, i, v);
      buf.setSample(1, i, v);
    }
    proc.processBlock(buf, midi);
  }

  namevo::plugin::NamEvoAudioProcessorEditor ed(proc);

  // 1. Series Single Amp + Cab (compact inspector + rounded colored borders + icons).
  proc.apply_template(namevo::plugin::RigTemplate::SingleAmpCab);
  ed.set_snapshot_view(namevo::ui::InspectorTarget::Slot, 0, 0, namevo::ui::OverlayKind::None, "Single Amp + Cab");
  save_snapshot(ed, out_dir.getChildFile("01_series_nam.png"));

  // 2. Mid-Chain Split: Single NAM Amp at Col 0 -> Parallel Dual Blended IRs at Col 1 -> Merge at Col 2!
  proc.apply_template(namevo::plugin::RigTemplate::DualBlendedCab);
  proc.processBlock(buf, midi);
  ed.set_snapshot_view(namevo::ui::InspectorTarget::SplitMerge, 0, 0, namevo::ui::OverlayKind::None, "Dual Blended Cab");
  save_snapshot(ed, out_dir.getChildFile("02_parallel_phase.png"));

  // 3. Dual Stereo Amp + 4-Band Multiband Gate + Resource Monitor overlay.
  proc.apply_template(namevo::plugin::RigTemplate::DualStereoAmp);
  if (auto* p = proc.apvts().getParameter("gate_on")) p->setValueNotifyingHost(1.0f);
  if (auto* p = proc.apvts().getParameter("gate_multiband")) p->setValueNotifyingHost(1.0f);
  proc.processBlock(buf, midi);
  ed.set_snapshot_view(namevo::ui::InspectorTarget::InputGate, 0, 0, namevo::ui::OverlayKind::CpuMonitor, "Dual Stereo Amp");
  save_snapshot(ed, out_dir.getChildFile("03_multiband_cpu.png"));

  // 4. Native Library overlay.
  ed.set_snapshot_view(namevo::ui::InspectorTarget::Slot, 0, 0, namevo::ui::OverlayKind::Library, "Dual Stereo Amp");
  save_snapshot(ed, out_dir.getChildFile("04_library_overlay.png"));

  return 0;
}
