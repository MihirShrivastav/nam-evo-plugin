#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "core/Version.h"

namespace namevo::plugin
{
NamEvoAudioProcessorEditor::NamEvoAudioProcessorEditor(NamEvoAudioProcessor& processor)
    : AudioProcessorEditor(&processor), processor_(processor)
{
  setResizable(true, true);
  setResizeLimits(800, 460, 2240, 1280);
  setSize(1120, 640);
}

void NamEvoAudioProcessorEditor::paint(juce::Graphics& g)
{
  g.fillAll(juce::Colour(0xFF141518));

  auto area = getLocalBounds().reduced(32);
  g.setColour(juce::Colour(0xFFECEEF2));
  g.setFont(juce::FontOptions(28.0f, juce::Font::bold));
  g.drawText("NAM Evo", area.removeFromTop(40), juce::Justification::centredLeft);

  g.setColour(juce::Colour(0xFF8B909A));
  g.setFont(juce::FontOptions(14.0f));
  const auto subtitle = juce::String("namturbo ") + core::runtime_version_string() +
                        (processor_.engine().cpu_supported() ? "  |  AVX2+FMA ready" : "  |  CPU check pending");
  g.drawText(subtitle, area.removeFromTop(24), juce::Justification::centredLeft);
}

void NamEvoAudioProcessorEditor::resized()
{
}
} // namespace namevo::plugin
