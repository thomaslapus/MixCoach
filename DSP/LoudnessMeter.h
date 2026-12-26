#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <vector>

namespace mixcoach
{
/** Loudness of a mono or stereo signal, as defined by ITU-R BS.1770 and EBU Tech 3341.

    Only prepare() allocates, so process() and reset() are safe on the audio thread.
    Values are in LUFS; silence, or nothing measured yet, is negative infinity.
*/
class LoudnessMeter
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double silence = -std::numeric_limits<double>::infinity();

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void process (const float* const* channels, int numSamples) noexcept;

    double getMomentary() const noexcept   { return momentary; }   // last 400 ms
    double getShortTerm() const noexcept   { return shortTerm; }   // last 3 s
    double getIntegrated() const noexcept  { return integrated; }  // gated, since reset

    /** Loudness range in LU (EBU Tech 3342), or negative infinity before 3 s of audio. */
    double getRange() const noexcept       { return range; }

    /** Seconds of audio counted towards the integrated loudness. */
    double getMeasuredSeconds() const noexcept   { return static_cast<double> (measuredBlocks) / 10.0; }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;

        double process (double x) noexcept
        {
            const auto y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    struct Bin
    {
        std::uint64_t count = 0;
        double energy = 0;
    };

    // Windows advance in 10 ms steps so that short events are not missed
    // between updates. Integrated loudness adds a 400 ms block every 100 ms.
    static constexpr int stepsPerSecond = 100;
    static constexpr int momentarySteps = 40;
    static constexpr int shortTermSteps = 300;
    static constexpr int stepsPerGatingBlock = 10;

    // Integrated loudness needs every block since reset. A fixed histogram keeps
    // memory constant however long the session is. Each bin stores its exact
    // energy, so only the gate position is rounded, by at most 0.01 LU.
    static constexpr double absoluteGate = -70.0;
    static constexpr double relativeGate = -10.0;
    static constexpr double rangeGate = -20.0;
    static constexpr double binsPerLU = 100.0;
    static constexpr int numBins = 12000;

    void finishStep() noexcept;
    using Histogram = std::vector<Bin>;

    static bool add (Histogram&, double energy) noexcept;
    static Bin totalFrom (const Histogram&, int firstBin) noexcept;
    static int gateBin (const Histogram&, double relativeLevel) noexcept;
    void updateIntegrated() noexcept;
    void updateRange() noexcept;
    double meanOfLastSteps (int count) const noexcept;
    static double toLoudness (double energy) noexcept;
    static int binFor (double loudness) noexcept;

    int channelsInUse = 0;
    int stepLength = 480;
    int samplesInStep = 0;
    double stepEnergy = 0;

    std::array<Biquad, maxChannels> shelf, highPass;
    std::array<double, shortTermSteps> steps {};
    int nextStep = 0;
    std::uint64_t stepsSinceReset = 0;
    Histogram gatingBlocks, shortTermBlocks;
    std::uint64_t measuredBlocks = 0;

    double momentary = silence, shortTerm = silence, integrated = silence, range = silence;
};
}
