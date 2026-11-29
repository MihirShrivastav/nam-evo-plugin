#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"

namespace namevo::plugin
{
NamEvoAudioProcessor::NamEvoAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

void NamEvoAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
  engine_.prepare(sampleRate, samplesPerBlock);
  setLatencySamples(engine_.latency_samples());
}

void NamEvoAudioProcessor::releaseResources()
{
  engine_.reset();
}

bool NamEvoAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
  const auto out = layouts.getMainOutputChannelSet();
  if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
    return false;

  const auto in = layouts.getMainInputChannelSet();
  if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo())
    return false;

  return true;
}

void NamEvoAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
  juce::ScopedNoDenormals noDenormals;

  const int numSamples = buffer.getNumSamples();
  const int numChannels = buffer.getNumChannels();
  if (numSamples <= 0 || numChannels <= 0)
    return;

  float* ch0 = buffer.getWritePointer(0);
  float* ch1 = numChannels > 1 ? buffer.getWritePointer(1) : nullptr;
  engine_.process(ch0, ch1, ch0, ch1, numSamples);
}

juce::AudioProcessorEditor* NamEvoAudioProcessor::createEditor()
{
  return new NamEvoAudioProcessorEditor(*this);
}

void NamEvoAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
  juce::ignoreUnused(destData);
}

void NamEvoAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
  juce::ignoreUnused(data, sizeInBytes);
}
} // namespace namevo::plugin

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
  return new namevo::plugin::NamEvoAudioProcessor();
}
