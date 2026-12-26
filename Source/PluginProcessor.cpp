#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
float gainToDecibels (float gain) noexcept
{
    return gain > 0.0f ? 20.0f * std::log10 (gain) : MeterReadings::silence;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameters()
{
    return { std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { MixCoachProcessor::peakLimitId, 1 },
        "True Peak Limit",
        juce::NormalisableRange<float> (-6.0f, 0.0f, 0.1f),
        -1.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dBTP").withAutomatable (false)) };
}
}

MixCoachProcessor::MixCoachProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "MixCoachState", createParameters())
{
}

void MixCoachProcessor::prepareToPlay (double sampleRate, int)
{
    loudness.prepare (sampleRate, getTotalNumInputChannels());
    truePeak.prepare (sampleRate, getTotalNumInputChannels());
    recentPeakGain = 0.0f;
    resetPending = false;
    publishReadings();
}

void MixCoachProcessor::releaseResources() {}

bool MixCoachProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();

    return output == layouts.getMainInputChannelSet()
        && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
}

void MixCoachProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // The meters only read the buffer. JUCE processes in place and our input and
    // output layouts always match, so the audio passes through bit for bit.
    const juce::ScopedNoDenormals noDenormals;

    if (buffer.getNumChannels() < getTotalNumInputChannels())
        return;

    if (resetPending.load())
    {
        loudness.reset();
        truePeak.reset();
        recentPeakGain = 0.0f;
        publishReadings();
        resetPending = false;
    }

    const auto* const* channels = buffer.getArrayOfReadPointers();
    loudness.process (channels, buffer.getNumSamples());
    const auto blockPeak = truePeak.process (channels, buffer.getNumSamples());

    // The editor may swap this back to zero at any moment, so retry until ours lands.
    auto previous = recentPeakGain.load();
    while (blockPeak > previous && ! recentPeakGain.compare_exchange_weak (previous, blockPeak)) {}

    publishReadings();
    blockCount.fetch_add (1, std::memory_order_relaxed);
}

void MixCoachProcessor::publishReadings() noexcept
{
    momentary = static_cast<float> (loudness.getMomentary());
    shortTerm = static_cast<float> (loudness.getShortTerm());
    integrated = static_cast<float> (loudness.getIntegrated());
    maximumTruePeak = gainToDecibels (truePeak.getMaximum());
}

MeterReadings MixCoachProcessor::getReadings() const noexcept
{
    // Hosts can stop sending audio, so show a reset at once instead of waiting for it.
    if (resetPending.load())
        return {};

    return { momentary.load(), shortTerm.load(), integrated.load(), maximumTruePeak.load() };
}

float MixCoachProcessor::takeRecentTruePeak() noexcept
{
    return gainToDecibels (recentPeakGain.exchange (0.0f));
}

juce::AudioProcessorEditor* MixCoachProcessor::createEditor()
{
    return new MixCoachEditor (*this);
}

void MixCoachProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    if (const auto state = parameters.copyState().createXml())
    {
        state->setAttribute ("version", 2);
        copyXmlToBinary (*state, destination);
    }
}

void MixCoachProcessor::setStateInformation (const void* data, int size)
{
    if (const auto state = getXmlFromBinary (data, size))
        if (state->hasTagName (parameters.state.getType()))
            parameters.replaceState (juce::ValueTree::fromXml (*state));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MixCoachProcessor();
}
