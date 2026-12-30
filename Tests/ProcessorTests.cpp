#include "MusicSignal.h"
#include "ProcessorHelpers.h"
#include "TestSignals.h"

#include <cstdlib>
#include <new>

namespace
{
thread_local bool countAllocations = false;
thread_local int allocations = 0;
}

void* operator new (std::size_t size)
{
    if (countAllocations)
        ++allocations;

    if (auto* memory = std::malloc (size > 0 ? size : 1))
        return memory;

    throw std::bad_alloc();
}

void operator delete (void* memory) noexcept                { std::free (memory); }
void operator delete (void* memory, std::size_t) noexcept   { std::free (memory); }

class ProcessorTests final : public juce::UnitTest
{
public:
    ProcessorTests() : UnitTest ("Processor") {}

    void runTest() override
    {
        beginTest ("Publishes readings, then resets them");
        MixVisualizerProcessor processor;
        processor.setRateAndBufferSizeDetails (48000.0, 512);
        processor.prepareToPlay (48000.0, 512);
        expect (! std::isfinite (processor.getReadings().integrated));

        play (processor, -23.0, 5.0);
        expectWithinAbsoluteError (processor.getReadings().integrated, -23.0f, 0.1f);
        expectWithinAbsoluteError (processor.getReadings().momentary, -23.0f, 0.1f);
        expectWithinAbsoluteError (processor.getReadings().maximumTruePeak, -23.0f, 0.2f);
        expectWithinAbsoluteError (processor.takeRecentTruePeak(), -23.0f, 0.2f);
        expect (! std::isfinite (processor.takeRecentTruePeak()));

        processor.requestReset();
        expect (! std::isfinite (processor.getReadings().integrated), "Reset should show without more audio");
        play (processor, -30.0, 5.0);
        expectWithinAbsoluteError (processor.getReadings().integrated, -30.0f, 0.1f);

        beginTest ("Never allocates while processing");
        play (processor, -12.0, 2.0);
        processor.requestReset();
        play (processor, -12.0, 2.0);
        expectEquals (allocations, 0);

        beginTest ("The allocation counter itself works");
        countAllocations = true;
        ::operator delete (::operator new (1)); // unlike new int, this may not be optimised away
        countAllocations = false;
        expect (allocations > 0);
        allocations = 0;

        beginTest ("Never allocates while the reference plays");
        {
            const juce::TemporaryFile file (".wav");
            MusicSignal song;
            song.seconds = 5.0;
            writeWav (file.getFile(), song.create(), 48000.0);
            processor.setReferenceFile (file.getFile());
            expect (waitForReference (processor).track != nullptr);
            processor.setListeningToReference (true);
            FakePlayHead playHead;
            processor.setPlayHead (&playHead);
            play (processor, -12.0, 2.0);
            processor.setListeningToReference (false);
            play (processor, -12.0, 1.0);
            processor.setPlayHead (nullptr);
            expectEquals (allocations, 0);
        }

        beginTest ("Keeps readings when prepared again, unless the format changed");
        const auto before = processor.getReadings().integrated;
        processor.prepareToPlay (48000.0, 256);
        expectEquals (processor.getReadings().integrated, before);
        processor.prepareToPlay (96000.0, 256);
        expect (! std::isfinite (processor.getReadings().integrated));

        beginTest ("Saves and restores the peak limit");
        auto* limit = processor.parameters.getParameter (MixVisualizerProcessor::peakLimitId);
        limit->setValueNotifyingHost (limit->convertTo0to1 (-2.5f));
        juce::MemoryBlock state;
        processor.getStateInformation (state);

        MixVisualizerProcessor restored;
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        expectWithinAbsoluteError (limitOf (restored), -2.5f, 0.01f);

        beginTest ("Opens sessions saved by version 0.1 and ignores damaged ones");
        juce::MemoryBlock oldState;
        juce::XmlElement oldXml ("MixCoachState");
        oldXml.setAttribute ("version", 1);
        juce::AudioProcessor::copyXmlToBinary (oldXml, oldState);
        MixVisualizerProcessor older;
        older.setStateInformation (oldState.getData(), static_cast<int> (oldState.getSize()));
        expectWithinAbsoluteError (limitOf (older), -1.0f, 0.01f);
        older.setStateInformation ("nonsense", 8);
        expectWithinAbsoluteError (limitOf (older), -1.0f, 0.01f);
    }

private:
    static float limitOf (MixVisualizerProcessor& processor)
    {
        return processor.parameters.getRawParameterValue (MixVisualizerProcessor::peakLimitId)->load();
    }

    static void play (MixVisualizerProcessor& processor, double level, double seconds)
    {
        const auto samples = ToneBuilder (48000.0).tone (level, seconds).samples;
        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer midi;

        for (std::size_t start = 0; start + 512 <= samples.size(); start += 512)
        {
            block.copyFrom (0, 0, samples.data() + start, 512);
            block.copyFrom (1, 0, samples.data() + start, 512);
            countAllocations = true;
            processor.processBlock (block, midi);
            countAllocations = false;
        }
    }
};

static ProcessorTests processorTests;
