#include "MusicSignal.h"
#include "ProcessorHelpers.h"

class ReferenceTests final : public juce::UnitTest
{
public:
    ReferenceTests() : UnitTest ("Reference") {}

    void runTest() override
    {
        using Status = MixVisualizerProcessor::ReferenceStatus;
        const juce::TemporaryFile temporary (".wav");
        const auto file = temporary.getFile();
        MusicSignal song;
        song.seconds = 15.0;

        for (const auto fileRate : { 48000.0, 44100.0 })
        {
            beginTest ("A song compared with itself shows no difference, from a "
                       + juce::String (fileRate) + " Hz file");
            song.sampleRate = fileRate;
            const auto audio = song.create();
            writeWav (file, audio, fileRate);

            MixVisualizerProcessor processor;
            prepare (processor, fileRate);
            processor.setReferenceFile (file);
            const auto reference = waitForReference (processor);
            expect (reference.status == Status::ready, reference.error);

            if (reference.track == nullptr)
                return;

            play (processor, audio);
            const auto mix = processor.getReadings().getProfile();
            expectWithinAbsoluteError (mix.integrated, reference.track->profile.integrated, 0.01);

            for (const auto difference : mixdsp::compareTone (mix, reference.track->profile))
                expectWithinAbsoluteError (difference, 0.0f, 0.1f);
        }

        beginTest ("Resamples to the host rate without changing length or loudness");
        MixVisualizerProcessor processor;
        prepare (processor, 48000.0);
        processor.setReferenceFile (file); // still the 44.1 kHz version
        const auto track = waitForReference (processor).track;
        expect (track != nullptr);
        if (track == nullptr)
            return;
        expectWithinAbsoluteError (track->audio.getNumSamples() / 48000.0, 15.0, 0.01);
        mixdsp::LoudnessMeter resampled;
        resampled.prepare (48000.0, 2);
        resampled.process (track->audio.getArrayOfReadPointers(), track->audio.getNumSamples());
        expectWithinAbsoluteError (resampled.getIntegrated(), track->profile.integrated, 0.1);

        beginTest ("Plays the reference at the loudness of the mix");
        MusicSignal quietMix;
        quietMix.level = 0.05f;
        quietMix.seed = 7;
        const auto mix = quietMix.create();
        expect (isIdentical (play (processor, mix), mix), "The mix must pass through untouched");
        const auto mixLoudness = processor.getReadings().integrated;

        processor.setListeningToReference (true);
        const auto heard = play (processor, mix);
        expect (! isIdentical (heard, mix));
        mixdsp::LoudnessMeter output;
        output.prepare (48000.0, 2);
        output.process (heard.getArrayOfReadPointers(), heard.getNumSamples());
        expectWithinAbsoluteError (static_cast<float> (output.getIntegrated()), mixLoudness, 0.5f);
        expectWithinAbsoluteError (processor.getReadings().integrated, mixLoudness, 0.1f, "Meters must keep showing the mix");

        beginTest ("Switching over does not click");
        float largestStep = 0, usualStep = 0;
        for (int i = 1; i < 2000; ++i)
            largestStep = juce::jmax (largestStep, std::abs (heard.getSample (0, i) - heard.getSample (0, i - 1)));
        for (int i = 1; i < heard.getNumSamples(); ++i)
            usualStep = juce::jmax (usualStep, std::abs (heard.getSample (0, i) - heard.getSample (0, i - 1)));
        expect (largestStep <= usualStep * 1.5f);

        beginTest ("Returns to an untouched mix");
        processor.setListeningToReference (false);
        play (processor, mix);
        expect (isIdentical (play (processor, mix), mix));

        beginTest ("Never reaches an offline bounce");
        processor.setListeningToReference (true);
        processor.setNonRealtime (true);
        expect (isIdentical (play (processor, mix), mix));
        expect (! processor.isListeningToReference());
        processor.setNonRealtime (false);

        beginTest ("Is restored with the session, but listening is not");
        processor.setListeningToReference (true);
        juce::MemoryBlock state;
        processor.getStateInformation (state);
        MixVisualizerProcessor restored;
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        prepare (restored, 48000.0);
        expect (waitForReference (restored).status == Status::ready);
        expect (! restored.isListeningToReference());

        beginTest ("Explains missing and unreadable files, and can be removed");
        restored.setReferenceFile (file.getSiblingFile ("missing-song.wav"));
        auto info = waitForReference (restored);
        expect (info.status == Status::failed && info.error.contains ("missing-song.wav"), info.error);
        file.replaceWithText ("This is not audio");
        restored.setReferenceFile (file);
        expect (waitForReference (restored).status == Status::failed);
        restored.setListeningToReference (true);
        expect (isIdentical (play (restored, mix), mix));
        restored.setReferenceFile ({});
        expect (restored.getReference().status == Status::none);

        beginTest ("Closing while loading is safe");
        writeWav (file, song.create(), song.sampleRate);
        for (int i = 0; i < 10; ++i)
        {
            MixVisualizerProcessor shortLived;
            prepare (shortLived);
            shortLived.setReferenceFile (file);
            juce::Thread::sleep (i);
        }
    }
};

static ReferenceTests referenceTests;
