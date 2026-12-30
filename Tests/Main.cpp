#include "MusicSignal.h"
#include "PluginEditor.h"
#include "ProcessorHelpers.h"

#include <chrono>
#include <iostream>

namespace
{
/** Plays the start of the audio in step with the visualizer, as a host would. */
template <typename Type>
void animate (Type& view, MixVisualizerProcessor& processor, const juce::AudioBuffer<float>& audio, int frames)
{
    for (int frame = 0; frame < frames; ++frame)
    {
        juce::AudioBuffer<float> part (2, 800);
        for (int channel = 0; channel < 2; ++channel)
            part.copyFrom (channel, 0, audio, channel, audio.getNumSamples() - (frames - frame) * 800, 800);
        play (processor, part);
        view.advance (1.0 / 60.0);
    }
}

/** Draws the editor after playing generated audio, so the display can be checked without a host. */
int saveScreenshot (const juce::File& file, int width, int height, const juce::StringArray& options)
{
    const auto referenceFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                   .getNonexistentChildFile ("Reference song", ".wav");
    MusicSignal song;
    song.level = 0.3f;
    song.seed = 5;
    writeWav (referenceFile, song.create(), 48000.0);

    MixVisualizerProcessor processor;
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

    MixVisualizerEditor editor (processor);
    editor.setSize (width, height);
    processor.setListeningToReference (options.contains ("listening"));

    if (options.contains ("visualizer"))
    {
        VisualSettings settings;
        settings.open = true;
        settings.customising = options.contains ("customize");
        settings.colourMode = static_cast<VisualSettings::ColourMode> (options.contains ("level") ? 1 : 0);
        settings.style = static_cast<VisualSettings::Style> (juce::jmax (0, options.indexOf ("style") < 0 ? 0
                             : VisualSettings::getStyleNames().indexOf (options[options.indexOf ("style") + 1])));
        for (const auto& palette : VisualSettings::getPalettes())
            if (options.contains (palette.name))
                settings.colours = palette.colours;
        processor.setVisualSettings (settings);
    }

    editor.refresh();
    animate (editor, processor, audio, 150);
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
        MixVisualizerProcessor processor;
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

    // Drawing happens on the window's thread, so it cannot interrupt the sound, but it should still keep up.
    MixVisualizerProcessor processor;
    prepare (processor);
    const auto audio = MusicSignal().create();

    for (const auto& [width, height] : { std::pair<int, int> { 780, 640 }, { 1450, 1140 } })
    {
        for (int style = 0; style < VisualSettings::getStyleNames().size(); ++style)
        {
            VisualSettings settings;
            settings.style = static_cast<VisualSettings::Style> (style);
            VisualizerView view (processor);
            view.setSettings (settings);
            view.setSize (width, height);
            animate (view, processor, audio, 150);
            juce::Image image (juce::Image::ARGB, width * 2, height * 2, true);
            const auto begin = std::chrono::steady_clock::now();
            for (int i = 0; i < 20; ++i)
            {
                view.advance (0.001);
                juce::Graphics g (image);
                g.addTransform (juce::AffineTransform::scale (2.0f));
                view.paint (g);
            }
            const auto milliseconds = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - begin).count() / 20.0;
            std::cout << VisualSettings::getStyleNames()[style] << ": " << juce::String (milliseconds, 1)
                      << " ms per frame at " << width << " x " << height << ", Retina\n";
        }
    }

    return 0;
}
}

/** Runs every test, or only the named one: MixVisualizerTests "Loudness"
    To draw the editor instead: MixVisualizerTests --screenshot file.png [width height] [listening]
      [visualizer] [style Bars] [Sunset] [level] [customize]
    To measure CPU use instead: MixVisualizerTests --benchmark
*/
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const juce::StringArray arguments (argv + 1, argc - 1);

    if (arguments[0] == "--benchmark")
        return runBenchmark();

    if (arguments[0] == "--screenshot")
        return saveScreenshot (juce::File::getCurrentWorkingDirectory().getChildFile (arguments[1]),
                               arguments.size() > 3 ? arguments[2].getIntValue() : 1040,
                               arguments.size() > 3 ? arguments[3].getIntValue() : 720,
                               arguments);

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
