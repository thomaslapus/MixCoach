#pragma once

#include "PluginProcessor.h"

/** A host transport that moves forward as audio is processed. */
struct FakePlayHead final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        const auto quarters = seconds * 2.0; // 120 beats per minute
        info.setTimeInSeconds (seconds);
        info.setPpqPosition (quarters);
        info.setPpqPositionOfLastBarStart (std::floor (quarters / 4.0) * 4.0);
        info.setTimeSignature (TimeSignature { 4, 4 });
        info.setIsPlaying (playing);
        return info;
    }

    double seconds = 0;
    bool playing = true;
};

inline void prepare (MixVisualizerProcessor& processor, double sampleRate = 48000.0)
{
    processor.setRateAndBufferSizeDetails (sampleRate, 512);
    processor.prepareToPlay (sampleRate, 512);
}

/** Plays audio through the processor in blocks and returns what came out. */
inline juce::AudioBuffer<float> play (MixVisualizerProcessor& processor, const juce::AudioBuffer<float>& input,
                                      FakePlayHead* playHead = nullptr)
{
    juce::AudioBuffer<float> output (input);
    juce::MidiBuffer midi;
    processor.setPlayHead (playHead);

    for (int start = 0; start < output.getNumSamples(); start += 512)
    {
        const auto count = juce::jmin (512, output.getNumSamples() - start);
        float* channels[] { output.getWritePointer (0, start), output.getWritePointer (1, start) };
        juce::AudioBuffer<float> block (channels, 2, count);
        processor.processBlock (block, midi);

        if (playHead != nullptr)
            playHead->seconds += count / processor.getSampleRate();
    }

    processor.setPlayHead (nullptr);
    return output;
}

inline bool isIdentical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    for (int channel = 0; channel < a.getNumChannels(); ++channel)
        if (std::memcmp (a.getReadPointer (channel), b.getReadPointer (channel),
                         sizeof (float) * static_cast<std::size_t> (a.getNumSamples())) != 0)
            return false;

    return a.getNumSamples() == b.getNumSamples();
}

inline void writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio, double sampleRate)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    const auto writer = juce::WavAudioFormat().createWriterFor (
        stream, juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (audio.getNumChannels()).withBitsPerSample (24));
    writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
}

/** Waits for a background load to finish. */
inline MixVisualizerProcessor::ReferenceInfo waitForReference (const MixVisualizerProcessor& processor)
{
    for (int i = 0; i < 2000 && processor.getReference().status == MixVisualizerProcessor::ReferenceStatus::loading; ++i)
        juce::Thread::sleep (5);

    return processor.getReference();
}
