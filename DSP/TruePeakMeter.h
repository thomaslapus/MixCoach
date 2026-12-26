#pragma once

#include <array>
#include <vector>

namespace mixcoach
{
/** Finds peaks between samples by oversampling, following ITU-R BS.1770 Annex 2.

    Only prepare() allocates, so process() and reset() are safe on the audio thread.
*/
class TruePeakMeter
{
public:
    static constexpr int maxChannels = 2;

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;

    /** Returns the highest peak found in this block, as linear gain. */
    float process (const float* const* channels, int numSamples) noexcept;

    /** The highest peak since the last reset, as linear gain. */
    float getMaximum() const noexcept   { return maximum; }

private:
    static constexpr int tapsPerPhase = 32;

    // Each sample is written twice so the newest samples are always contiguous.
    using History = std::array<float, tapsPerPhase * 2>;

    int channelsInUse = 0;
    int phases = 8;
    int writePosition = 0;
    std::vector<float> coefficients;
    std::array<History, maxChannels> histories {};
    float maximum = 0;
};
}
