#pragma once

#include "Coach.h"
#include "LoudnessMeter.h"
#include "SpectrumMeter.h"
#include "TruePeakMeter.h"

#include <cmath>

namespace mixcoach
{
/** The meters whose results describe a whole song. The mix and the reference both go
    through this same code, so comparing a song with itself shows no difference.
*/
struct Analyser
{
    LoudnessMeter loudness;
    TruePeakMeter truePeak;
    SpectrumMeter spectrum;

    void prepare (double sampleRate, int numChannels)
    {
        loudness.prepare (sampleRate, numChannels);
        truePeak.prepare (sampleRate, numChannels);
        spectrum.prepare (sampleRate, numChannels);
    }

    void reset() noexcept
    {
        loudness.reset();
        truePeak.reset();
        spectrum.reset();
    }

    /** Returns the highest true peak in this block, as linear gain. */
    float process (const float* const* channels, int numSamples) noexcept
    {
        loudness.process (channels, numSamples);
        spectrum.process (channels, numSamples);
        return truePeak.process (channels, numSamples);
    }

    static float toDecibels (float gain) noexcept
    {
        return gain > 0.0f ? 20.0f * std::log10 (gain) : TimelineCell::none;
    }

    MixProfile getProfile() const noexcept
    {
        return { loudness.getIntegrated(), loudness.getRange(), toDecibels (truePeak.getMaximum()),
                 loudness.getMeasuredSeconds(), spectrum.getAverage() };
    }
};
}
