#include "TestSignals.h"

#include <LoudnessMeter.h>
#include <juce_core/juce_core.h>

#include <complex>
#include <limits>

using mixcoach::LoudnessMeter;

/** Case numbers refer to EBU Tech 3341, table 1. All loudness tolerances there are +/-0.1 LU. */
class LoudnessTests final : public juce::UnitTest
{
public:
    LoudnessTests() : UnitTest ("Loudness") {}

    void runTest() override
    {
        for (const auto rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        {
            const auto at = " at " + juce::String (rate) + " Hz";

            beginTest ("Cases 1 and 2: steady tones" + at);
            for (const auto target : { -23.0, -33.0 })
            {
                const auto meter = measure (ToneBuilder (rate).tone (target, 20));
                near (meter.getMomentary(), target);
                near (meter.getShortTerm(), target);
                near (meter.getIntegrated(), target);
            }

            beginTest ("Case 3: relative gate" + at);
            near (measure (ToneBuilder (rate).tone (-36, 10).tone (-23, 60).tone (-36, 10)).getIntegrated(), -23);

            beginTest ("Case 4: absolute and relative gates" + at);
            near (measure (ToneBuilder (rate).tone (-72, 10).tone (-36, 10).tone (-23, 60)
                               .tone (-36, 10).tone (-72, 10)).getIntegrated(), -23);

            beginTest ("Case 5: levels inside the gate" + at);
            near (measure (ToneBuilder (rate).tone (-26, 20).tone (-20, 20.1).tone (-26, 20)).getIntegrated(), -23);
        }

        constexpr double rate = 48000.0;

        beginTest ("Case 9: short-term stays constant");
        {
            ToneBuilder signal (rate);
            for (int i = 0; i < 5; ++i)
                signal.tone (-20, 1.34).tone (-30, 1.66);
            expectConstant (signal, 3.0, &LoudnessMeter::getShortTerm);
        }

        beginTest ("Case 10: short-term maximum, any alignment");
        for (int i = 0; i < 20; ++i)
            near (maximum (ToneBuilder (rate).silence (i * 0.15).tone (-23, 3).silence (1),
                           &LoudnessMeter::getShortTerm), -23);

        beginTest ("Case 12: momentary stays constant");
        {
            ToneBuilder signal (rate);
            for (int i = 0; i < 25; ++i)
                signal.tone (-20, 0.18).tone (-30, 0.22);
            expectConstant (signal, 1.0, &LoudnessMeter::getMomentary);
        }

        beginTest ("Case 13: momentary maximum, any alignment");
        for (int i = 0; i < 20; ++i)
            near (maximum (ToneBuilder (rate).silence (i * 0.02).tone (-23, 0.4).silence (1),
                           &LoudnessMeter::getMomentary), -23);

        beginTest ("Loudness range: EBU Tech 3342 cases 1 to 4");
        {
            const auto rangeOf = [] (ToneBuilder signal) { return measure (signal).getRange(); };
            expectWithinAbsoluteError (rangeOf (ToneBuilder (rate).tone (-20, 20).tone (-30, 20)), 10.0, 1.0);
            expectWithinAbsoluteError (rangeOf (ToneBuilder (rate).tone (-20, 20).tone (-15, 20)), 5.0, 1.0);
            expectWithinAbsoluteError (rangeOf (ToneBuilder (rate).tone (-40, 20).tone (-20, 20)), 20.0, 1.0);
            expectWithinAbsoluteError (rangeOf (ToneBuilder (rate).tone (-50, 20).tone (-35, 20).tone (-20, 20)
                                                    .tone (-35, 20).tone (-50, 20)), 15.0, 1.0);
        }

        beginTest ("K-weighting matches the 48 kHz filter printed in BS.1770");
        for (const auto rateToCheck : { 44100.0, 48000.0, 96000.0 })
            for (const auto frequency : { 40.0, 100.0, 500.0, 2000.0, 5000.0, 10000.0 })
                expectWithinAbsoluteError (
                    measure (ToneBuilder (rateToCheck, frequency).tone (-20, 5)).getIntegrated(),
                    -20.0 - 0.691 + referenceWeighting (frequency), 0.15,
                    juce::String (frequency) + " Hz at " + juce::String (rateToCheck));

        beginTest ("Mono reads 3 LU below the same signal in stereo");
        {
            LoudnessMeter mono;
            mono.prepare (rate, 1);
            feed (mono, ToneBuilder (rate).tone (-23, 5).samples);
            near (mono.getIntegrated(), -26.01);
        }

        beginTest ("Block size does not change the result");
        {
            const auto signal = ToneBuilder (rate).tone (-30, 2).tone (-18, 3).samples;
            LoudnessMeter small, large;
            small.prepare (rate, 2);
            large.prepare (rate, 2);
            feed (small, signal, 1);
            feed (large, signal, 4096);
            expectEquals (small.getIntegrated(), large.getIntegrated());
            expectEquals (small.getShortTerm(), large.getShortTerm());
        }

        beginTest ("Silence, reset and invalid samples");
        {
            LoudnessMeter meter;
            meter.prepare (rate, 2);
            feed (meter, ToneBuilder (rate).silence (5).samples);
            expectEquals (meter.getIntegrated(), LoudnessMeter::silence);

            auto broken = ToneBuilder (rate).tone (-23, 20).samples;
            broken[1000] = std::numeric_limits<float>::quiet_NaN();
            broken[2000] = std::numeric_limits<float>::infinity();
            feed (meter, broken);
            near (meter.getIntegrated(), -23);

            meter.reset();
            expectEquals (meter.getIntegrated(), LoudnessMeter::silence);
            expectEquals (meter.getMomentary(), LoudnessMeter::silence);
        }
    }

private:
    using Reading = double (LoudnessMeter::*)() const noexcept;

    void near (double actual, double expected)   { expectWithinAbsoluteError (actual, expected, 0.1); }

    static LoudnessMeter measure (const ToneBuilder& signal)
    {
        LoudnessMeter meter;
        meter.prepare (signal.sampleRate, 2);
        feed (meter, signal.samples);
        return meter;
    }

    static double maximum (const ToneBuilder& signal, Reading reading)
    {
        LoudnessMeter meter;
        meter.prepare (signal.sampleRate, 2);
        auto highest = LoudnessMeter::silence;
        feed (meter, signal.samples, 64, [&] (int) { highest = std::max (highest, (meter.*reading)()); });
        return highest;
    }

    void expectConstant (const ToneBuilder& signal, double afterSeconds, Reading reading)
    {
        LoudnessMeter meter;
        meter.prepare (signal.sampleRate, 2);
        double lowest = 0, highest = LoudnessMeter::silence;

        feed (meter, signal.samples, 64, [&] (int samplesSent)
        {
            if (samplesSent >= afterSeconds * signal.sampleRate)
            {
                lowest = std::min (lowest, (meter.*reading)());
                highest = std::max (highest, (meter.*reading)());
            }
        });

        near (lowest, -23);
        near (highest, -23);
    }

    /** Gain in dB of the two filters, using the coefficients printed in BS.1770 for 48 kHz. */
    static double referenceWeighting (double frequency)
    {
        const auto z = std::polar (1.0, -2.0 * std::numbers::pi * frequency / 48000.0);
        const auto shelf = (1.53512485958697 - 2.69169618940638 * z + 1.19839281085285 * z * z)
                         / (1.0 - 1.69065929318241 * z + 0.73248077421585 * z * z);
        const auto highPass = (1.0 - 2.0 * z + z * z)
                            / (1.0 - 1.99004745483398 * z + 0.99007225036621 * z * z);
        return 20.0 * std::log10 (std::abs (shelf * highPass));
    }
};

static LoudnessTests loudnessTests;
