#pragma once

#include "PowerSpectrum.h"
#include "SampleFeed.h"

#include <array>

namespace mixdsp
{
/** A fine spectrum for drawing, with points spaced evenly by pitch from 20 Hz to 20 kHz.

    Unlike SpectrumMeter, which adds up the power in each band, this shows the level
    of the strongest tone near each point, so a full-scale sine reads 0 dB.
    Not for the audio thread.
*/
class DetailedSpectrum
{
public:
    static constexpr int numPoints = 256;
    static constexpr float silence = -140.0f;
    using Points = std::array<float, numPoints>;

    void prepare (double sampleRate);

    /** Measures the latest audio, in decibels. */
    const Points& measure (const SampleFeed&) noexcept;

    /** Position runs from 0 at 20 Hz to 1 at 20 kHz. */
    static double frequencyAt (double position) noexcept;

private:
    float levelOf (int bin) const noexcept;

    double rate = 0;
    float scale = 0;
    PowerSpectrum spectrum;
    std::vector<float> left, right;
    Points points {};
};
}
