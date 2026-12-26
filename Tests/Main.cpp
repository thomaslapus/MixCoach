#include "MusicSignal.h"
#include "PluginEditor.h"
#include "ProcessorHelpers.h"

#include <chrono>
#include <iostream>

namespace
{
/** Draws the editor after playing generated audio, so the display can be checked without a host. */
int saveScreenshot (const juce::File& file, int width, int height, bool listening)
{
    const auto referenceFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                   .getNonexistentChildFile ("Reference song", ".wav");
    MusicSignal song;
    song.level = 0.3f;
    song.seed = 5;
    writeWav (referenceFile, song.create(), 48000.0);

    MixCoachProcessor processor;
    prepare (processor);
    processor.setReferenceFile (referenceFile);
    waitForReference (processor);
    referenceFile.deleteFile();

    MusicSignal mix;
    mix.seconds = 90.0;
    mix.level = 0.42f;
    mix.brightness = 0.32f;
    auto audio = mix.create();

    // Give the song sections, one loud hit and a passage that cancels in mono.
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const auto second = i / 48000;
        const auto gain = second < 16 ? 0.35f : second < 44 ? 0.75f : second < 60 ? 0.45f : second == 71 ? 1.7f : 1.0f;
        audio.setSample (0, i, audio.getSample (0, i) * gain);
        audio.setSample (1, i, audio.getSample (1, i) * (second >= 48 && second < 55 ? -gain : gain));
    }

    FakePlayHead playHead;
    play (processor, audio, &playHead);

    MixCoachEditor editor (processor);
    editor.setSize (width, height);
    processor.setListeningToReference (listening);
    editor.refresh();
    const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    return stream.openedOk() && juce::PNGImageFormat().writeImageToStream (image, stream) ? 0 : 1;
}

/** Measures how much of one processor core the audio code needs. */
int runBenchmark()
{
    for (const auto rate : { 48000.0, 96000.0 })
    {
        MixCoachProcessor processor;
        prepare (processor, rate);
        MusicSignal signal;
        signal.sampleRate = rate;
        auto audio = signal.create();
        FakePlayHead playHead;
        processor.setPlayHead (&playHead);
        juce::MidiBuffer midi;

        constexpr int blockSize = 128;
        std::vector<double> times;

        for (int start = 0; start + blockSize <= audio.getNumSamples(); start += blockSize)
        {
            float* channels[] { audio.getWritePointer (0, start), audio.getWritePointer (1, start) };
            juce::AudioBuffer<float> block (channels, 2, blockSize);
            const auto begin = std::chrono::steady_clock::now();
            processor.processBlock (block, midi);
            times.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count());
            playHead.seconds += blockSize / rate;
        }

        processor.setPlayHead (nullptr);
        double total = 0;
        for (const auto time : times)
            total += time;
        std::sort (times.begin(), times.end());
        const auto available = blockSize / rate;
        std::cout << rate << " Hz, " << blockSize << " samples: average "
                  << juce::String (100.0 * total / (available * static_cast<double> (times.size())), 2) << "%, 99.9th percentile "
                  << juce::String (100.0 * times[times.size() * 999 / 1000] / available, 1) << "% of the time available\n";
    }

    return 0;
}
}

/** Runs every test, or only the named one: MixCoachTests "Loudness"
    To draw the editor instead: MixCoachTests --screenshot file.png [width height] [listening]
    To measure CPU use instead: MixCoachTests --benchmark
*/
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const juce::StringArray arguments (argv + 1, argc - 1);

    if (arguments[0] == "--benchmark")
        return runBenchmark();

    if (arguments[0] == "--screenshot")
        return saveScreenshot (juce::File::getCurrentWorkingDirectory().getChildFile (arguments[1]),
                               arguments.size() > 3 ? arguments[2].getIntValue() : 980,
                               arguments.size() > 3 ? arguments[3].getIntValue() : 700,
                               arguments.contains ("listening"));

    juce::Array<juce::UnitTest*> tests;
    for (auto* test : juce::UnitTest::getAllTests())
        if (arguments.isEmpty() || test->getName() == arguments[0])
            tests.add (test);

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTests (tests);

    int failures = tests.isEmpty() ? 1 : 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    return failures == 0 ? 0 : 1;
}
