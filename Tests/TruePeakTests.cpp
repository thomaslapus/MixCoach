#include <TruePeakMeter.h>
#include <juce_core/juce_core.h>

#include <cmath>
#include <numbers>
#include <vector>

/** Case numbers refer to EBU Tech 3341, table 1, which allows +0.2 to -0.4 dB. */
class TruePeakTests final : public juce::UnitTest
{
public:
    TruePeakTests() : UnitTest ("True peak") {}

    void runTest() override
    {
        for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            beginTest ("Cases 15 to 19 at " + juce::String (rate) + " Hz");
            check (rate, 1.0 / 4, 0.0, 0.5, -6.0);
            check (rate, 1.0 / 4, 45.0, 0.5, -6.0);
            check (rate, 1.0 / 6, 60.0, 0.5, -6.0);
            check (rate, 1.0 / 8, 67.5, 0.5, -6.0);
            check (rate, 1.0 / 4, 45.0, 1.41, 3.0);

            beginTest ("Audible range, any phase, at " + juce::String (rate) + " Hz");
            for (const auto frequency : { 20.0, 997.0, 5000.0, 10000.0, 15000.0, 18000.0, 20000.0 })
                for (int phase = 0; phase < 180; phase += 15)
                    check (rate, frequency / rate, phase, 1.0, 0.0);
        }

        beginTest ("Either channel can set the peak, and reset clears it");
        mixcoach::TruePeakMeter meter;
        meter.prepare (48000.0, 2);
        const std::vector<float> quiet (4800, 0.0f);
        const auto loud = sine (1.0 / 48, 0.0, 0.5);
        const float* rightOnly[] { quiet.data(), loud.data() };
        meter.process (rightOnly, 4800);
        expectWithinAbsoluteError (meter.getMaximum(), 0.5f, 0.01f);
        meter.reset();
        expectEquals (meter.getMaximum(), 0.0f);
    }

private:
    /** Fades in and out, as the EBU files do, so that a sudden start does not add a real peak of its own. */
    static std::vector<float> sine (double cyclesPerSample, double phaseDegrees, double gain)
    {
        std::vector<float> samples (4800);

        for (std::size_t i = 0; i < samples.size(); ++i)
        {
            const auto edge = static_cast<double> (std::min (i, samples.size() - 1 - i));
            const auto fade = std::min (1.0, edge / 480.0);
            const auto angle = 2.0 * std::numbers::pi * cyclesPerSample * static_cast<double> (i)
                             + phaseDegrees * std::numbers::pi / 180.0;
            samples[i] = static_cast<float> (gain * fade * std::sin (angle));
        }

        return samples;
    }

    void check (double rate, double cyclesPerSample, double phase, double gain, double expected)
    {
        mixcoach::TruePeakMeter meter;
        meter.prepare (rate, 2);

        // Low frequencies need a longer steady section to reach a full peak.
        auto samples = sine (cyclesPerSample, phase, gain);
        if (cyclesPerSample < 0.001)
        {
            samples.resize (static_cast<std::size_t> (rate / 5));
            for (std::size_t i = 0; i < samples.size(); ++i)
                samples[i] = static_cast<float> (
                    gain * std::min (1.0, static_cast<double> (i) / (rate / 20))
                    * std::sin (2.0 * std::numbers::pi * cyclesPerSample * static_cast<double> (i)));
        }

        const float* channels[] { samples.data(), samples.data() };
        meter.process (channels, static_cast<int> (samples.size()));
        const auto actual = 20.0 * std::log10 (static_cast<double> (meter.getMaximum()));

        expect (actual <= expected + 0.2 && actual >= expected - 0.4,
                juce::String (cyclesPerSample * rate) + " Hz, phase " + juce::String (phase)
                    + ": read " + juce::String (actual, 3) + ", expected " + juce::String (expected, 1));
    }
};

static TruePeakTests truePeakTests;
