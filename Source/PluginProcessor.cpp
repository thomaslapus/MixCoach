#include "PluginProcessor.h"
#include "PluginEditor.h"

MixCoachProcessor::MixCoachProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

void MixCoachProcessor::prepareToPlay (double, int) {}
void MixCoachProcessor::releaseResources() {}

bool MixCoachProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();

    return output == layouts.getMainInputChannelSet()
        && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
}

void MixCoachProcessor::processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&)
{
    // JUCE processes in place and our input and output layouts always match,
    // so leaving the buffer alone passes the audio through bit for bit.
}

juce::AudioProcessorEditor* MixCoachProcessor::createEditor()
{
    return new MixCoachEditor (*this);
}

// There are no settings to save yet. Writing a versioned, empty state now means
// later releases can recognise sessions saved by this one.
void MixCoachProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    juce::XmlElement state ("MixCoachState");
    state.setAttribute ("version", 1);
    copyXmlToBinary (state, destination);
}

void MixCoachProcessor::setStateInformation (const void*, int) {}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MixCoachProcessor();
}
