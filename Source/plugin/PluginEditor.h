#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace namevo::plugin
{
class NamEvoAudioProcessor;

class NamEvoAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
  explicit NamEvoAudioProcessorEditor(NamEvoAudioProcessor& processor);
  ~NamEvoAudioProcessorEditor() override = default;

  void paint(juce::Graphics& g) override;
  void resized() override;

private:
  NamEvoAudioProcessor& processor_;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NamEvoAudioProcessorEditor)
};
} // namespace namevo::plugin
