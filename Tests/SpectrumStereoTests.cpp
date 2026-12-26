#include "TestSignals.h"

#include <SpectrumMeter.h>
#include <StereoMeter.h>
#include <juce_core/juce_core.h>

using mixcoach::SpectrumMeter;
using mixcoach::StereoMeter;

class SpectrumStereoTests final : public juce::UnitTest
{
public:
    SpectrumStereoTests() : UnitTest ("Spectrum and stereo") {}

    void runTest() override
    {
        for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            beginTest ("Tones land in the right band at the right level at " + juce::String (rate) + " Hz");

            for (int band = 5; band < SpectrumMeter::numBands - 1; ++band)
            {
                SpectrumMeter meter;
                meter.prepare (rate, 2);
                feed (meter, ToneBuilder (rate, SpectrumMeter::centreFrequency (band)).tone (-20, 1).samples);
                const auto& levels = meter.getAverage();
                const auto loudest = std::max_element (levels.begin(), levels.end()) - levels.begin();
                expectEquals (static_cast<int> (loudest), band);
                expectWithinAbsoluteError (10.0 * std::log10 (levels[static_cast<std::size_t> (band)]), -20.0, 0.5);
            }
        }

        beginTest ("White noise rises 3 dB per octave in third-octave bands");
        {
            SpectrumMeter meter;
            meter.prepare (48000.0, 2);
            feed (meter, noise (1, 10.0));
            const auto& levels = meter.getAverage();
            const auto rise = 10.0 * std::log10 (levels[27] / levels[17]);
            expectWithinAbsoluteError (rise, 10.0, 0.5); // 1 kHz to 10 kHz
        }

        beginTest ("Silence is left out of the average, and reset clears it");
        {
            SpectrumMeter meter;
            meter.prepare (48000.0, 2);
            feed (meter, ToneBuilder (48000.0).tone (-20, 4).silence (20).samples);
            expectWithinAbsoluteError (10.0 * std::log10 (meter.getAverage()[17]), -20.0, 0.5);
            meter.reset();
            expectEquals (meter.getAverage()[17], 0.0f);
        }

        const auto a = noise (1, 3.0), b = noise (2, 3.0);
        auto inverted = a;
        for (auto& sample : inverted)
            sample = -sample;

        beginTest ("Correlation and width");
        checkStereo (a, a, 1.0f, 0.0f);
        checkStereo (a, inverted, -1.0f, 1.0f);
        checkStereo (a, b, 0.0f, 0.5f);
        checkStereo (a, std::vector<float> (a.size()), 0.0f, 0.5f);

        beginTest ("Mono input is fully correlated, and silence has no reading");
        StereoMeter meter;
        meter.prepare (48000.0, 1);
        expect (! meter.hasSignal());
        const float* mono[] { a.data() };
        meter.process (mono, static_cast<int> (a.size()));
        expect (meter.hasSignal());
        expectWithinAbsoluteError (meter.getCorrelation(), 1.0f, 0.001f);
        expectWithinAbsoluteError (meter.getWidth(), 0.0f, 0.001f);
    }

private:
    static std::vector<float> noise (int seed, double seconds)
    {
        juce::Random random (seed);
        std::vector<float> samples (static_cast<std::size_t> (seconds * 48000.0));
        for (auto& sample : samples)
            sample = random.nextFloat() * 0.5f - 0.25f;
        return samples;
    }

    void checkStereo (const std::vector<float>& left, const std::vector<float>& right, float correlation, float width)
    {
        StereoMeter meter;
        meter.prepare (48000.0, 2);
        const float* channels[] { left.data(), right.data() };
        meter.process (channels, static_cast<int> (left.size()));
        expectWithinAbsoluteError (meter.getCorrelation(), correlation, 0.05f);
        expectWithinAbsoluteError (meter.getWidth(), width, 0.05f);
    }
};

static SpectrumStereoTests spectrumStereoTests;
