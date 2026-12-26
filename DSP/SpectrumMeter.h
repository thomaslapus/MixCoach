#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace mixcoach
{
/** Measures level in third-octave bands from 20 Hz to 20 kHz.

    Levels are powers in which a full-scale sine is 1.0, averaged over the channels.
    Only prepare() allocates, so process() and reset() are safe on the audio thread.
*/
class SpectrumMeter
{
public:
    static constexpr int numBands = 31;
    using Bands = std::array<float, numBands>;

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void process (const float* const* channels, int numSamples) noexcept;

    /** The latest frame on its own. */
    const Bands& getFrame() const noexcept          { return frame; }

    /** Goes up by one with every frame, so callers can tell when there is a new one. */
    std::uint32_t getFrameCount() const noexcept    { return frameCount; }

    /** The average of every frame since the last reset, leaving out silence. */
    const Bands& getAverage() const noexcept        { return average; }

    static double centreFrequency (int band) noexcept;

private:
    struct BandBins
    {
        int first = 0, last = 0;
        float firstWeight = 0, lastWeight = 0;
    };

    void analyse() noexcept;
    void transform() noexcept;

    int channelsInUse = 0;
    int size = 8192;
    int writePosition = 0;
    int samplesUntilFrame = 0;
    float scale = 0;

    std::vector<float> left, right, window, real, imaginary, cosines, sines;
    std::vector<int> reversed;
    std::array<BandBins, numBands> bandBins {};
    std::array<double, numBands> totals {};
    std::uint64_t framesAveraged = 0;
    std::uint32_t frameCount = 0;
    Bands frame {}, average {};
};
}
