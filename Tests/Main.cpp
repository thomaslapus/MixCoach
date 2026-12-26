#include "PluginEditor.h"
#include "TestSignals.h"

namespace
{
/** Draws the editor with a test tone playing, so the display can be checked without a host. */
int saveScreenshot (const juce::File& file, double level)
{
    MixCoachProcessor processor;
    processor.setRateAndBufferSizeDetails (48000.0, 512);
    processor.prepareToPlay (48000.0, 512);

    auto samples = ToneBuilder (48000.0).tone (level - 6.0, 3).tone (level, 1).samples;
    float* channels[] { samples.data(), samples.data() };
    juce::AudioBuffer<float> audio (channels, 2, static_cast<int> (samples.size()));
    juce::MidiBuffer midi;
    processor.processBlock (audio, midi);

    MixCoachEditor editor (processor);
    const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    return stream.openedOk() && juce::PNGImageFormat().writeImageToStream (image, stream) ? 0 : 1;
}
}

/** Runs every test, or only the named one: MixCoachTests "Loudness"
    To draw the editor instead: MixCoachTests --screenshot file.png -14
*/
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const juce::StringArray arguments (argv + 1, argc - 1);

    if (arguments[0] == "--screenshot")
        return saveScreenshot (juce::File::getCurrentWorkingDirectory().getChildFile (arguments[1]),
                               arguments[2].getDoubleValue());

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
