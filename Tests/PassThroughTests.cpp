#include "PluginProcessor.h"

#include <cstring>
#include <limits>

class PassThroughTests final : public juce::UnitTest
{
public:
    PassThroughTests() : UnitTest ("Pass-through") {}

    void runTest() override
    {
        for (const auto& layout : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
            for (const auto sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
                for (const auto blockSize : { 1, 32, 333, 512, 4096 })
                    checkBitExact (layout, sampleRate, blockSize);

        beginTest ("Adds no latency");
        expectEquals (MixCoachProcessor().getLatencySamples(), 0);

        beginTest ("Rejects layouts it cannot pass through");
        MixCoachProcessor processor;
        juce::AudioProcessor::BusesLayout monoToStereo;
        monoToStereo.inputBuses.add (juce::AudioChannelSet::mono());
        monoToStereo.outputBuses.add (juce::AudioChannelSet::stereo());
        expect (! processor.checkBusesLayoutSupported (monoToStereo));
    }

private:
    void checkBitExact (const juce::AudioChannelSet& channels, double sampleRate, int blockSize)
    {
        beginTest (channels.getDescription() + ", " + juce::String (sampleRate) + " Hz, "
                   + juce::String (blockSize) + " samples");

        MixCoachProcessor processor;
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (channels);
        layout.outputBuses.add (channels);
        expect (processor.setBusesLayout (layout));
        processor.setRateAndBufferSizeDetails (sampleRate, blockSize);
        processor.prepareToPlay (sampleRate, blockSize);

        auto random = getRandom();
        juce::MidiBuffer midi;

        for (int block = 0; block < 20; ++block)
        {
            juce::AudioBuffer<float> audio (channels.size(), blockSize);

            // Go past full scale: an analyser must not clip hot signals.
            for (int channel = 0; channel < audio.getNumChannels(); ++channel)
                for (int sample = 0; sample < blockSize; ++sample)
                    audio.setSample (channel, sample, random.nextFloat() * 8.0f - 4.0f);

            // Values that careless processing tends to alter.
            const float awkward[] { -0.0f, std::numeric_limits<float>::denorm_min(), 1.0f, -1.0f };
            audio.setSample (0, block % blockSize, awkward[block % 4]);

            const juce::AudioBuffer<float> original (audio);
            processor.processBlock (audio, midi);

            for (int channel = 0; channel < audio.getNumChannels(); ++channel)
                expect (std::memcmp (audio.getReadPointer (channel), original.getReadPointer (channel),
                                     sizeof (float) * static_cast<size_t> (blockSize)) == 0,
                        "Output differs from input");
        }

        processor.releaseResources();
    }
};

static PassThroughTests passThroughTests;

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runAllTests();

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    return failures == 0 ? 0 : 1;
}
