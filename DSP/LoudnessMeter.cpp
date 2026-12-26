#include "LoudnessMeter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mixcoach
{
void LoudnessMeter::prepare (double sampleRate, int numChannels)
{
    channelsInUse = std::clamp (numChannels, 0, maxChannels);
    stepLength = std::max (1, static_cast<int> (std::lround (sampleRate / stepsPerSecond)));
    histogram.resize (numBins);

    // BS.1770 only lists K-weighting coefficients for 48 kHz. These are the
    // analogue parameters behind them, which give the same curve at any rate.
    Biquad shelfDesign, highPassDesign;
    {
        const double q = 0.7071752369554196;
        const double k = std::tan (std::numbers::pi * 1681.974450955533 / sampleRate);
        const double vh = std::pow (10.0, 3.999843853973347 / 20.0);
        const double vb = std::pow (vh, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;

        shelfDesign.b0 = (vh + vb * k / q + k * k) / a0;
        shelfDesign.b1 = 2.0 * (k * k - vh) / a0;
        shelfDesign.b2 = (vh - vb * k / q + k * k) / a0;
        shelfDesign.a1 = 2.0 * (k * k - 1.0) / a0;
        shelfDesign.a2 = (1.0 - k / q + k * k) / a0;
    }
    {
        const double q = 0.5003270373238773;
        const double k = std::tan (std::numbers::pi * 38.13547087602444 / sampleRate);
        const double a0 = 1.0 + k / q + k * k;

        highPassDesign.b0 = 1.0;
        highPassDesign.b1 = -2.0;
        highPassDesign.b2 = 1.0;
        highPassDesign.a1 = 2.0 * (k * k - 1.0) / a0;
        highPassDesign.a2 = (1.0 - k / q + k * k) / a0;
    }

    shelf.fill (shelfDesign);
    highPass.fill (highPassDesign);
    reset();
}

void LoudnessMeter::reset() noexcept
{
    for (auto* filters : { &shelf, &highPass })
        for (auto& filter : *filters)
            filter.z1 = filter.z2 = 0;

    std::fill (histogram.begin(), histogram.end(), Bin {});
    steps.fill (0);
    nextStep = samplesInStep = 0;
    stepsSinceReset = 0;
    stepEnergy = 0;
    momentary = shortTerm = integrated = silence;
}

void LoudnessMeter::process (const float* const* channels, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        for (int c = 0; c < channelsInUse; ++c)
        {
            const auto channel = static_cast<std::size_t> (c);
            const auto input = channels[c][i];

            // One NaN from a faulty plug-in upstream would otherwise stay in
            // the filters and blank the meter until the next reset.
            const auto safe = std::isfinite (input) ? static_cast<double> (input) : 0.0;
            const auto weighted = highPass[channel].process (shelf[channel].process (safe));
            stepEnergy += weighted * weighted;
        }

        if (++samplesInStep == stepLength)
            finishStep();
    }
}

void LoudnessMeter::finishStep() noexcept
{
    steps[static_cast<std::size_t> (nextStep)] = stepEnergy / stepLength;
    nextStep = (nextStep + 1) % shortTermSteps;
    samplesInStep = 0;
    stepEnergy = 0;
    ++stepsSinceReset;

    const auto momentaryEnergy = meanOfLastSteps (momentarySteps);
    momentary = toLoudness (momentaryEnergy);
    shortTerm = toLoudness (meanOfLastSteps (shortTermSteps));

    if (stepsSinceReset >= momentarySteps && stepsSinceReset % stepsPerGatingBlock == 0)
        addGatingBlock (momentaryEnergy);
}

void LoudnessMeter::addGatingBlock (double energy) noexcept
{
    const auto loudness = toLoudness (energy);

    if (! (loudness > absoluteGate))
        return;

    auto& bin = histogram[static_cast<std::size_t> (binFor (loudness))];
    ++bin.count;
    bin.energy += energy;

    const auto meanFrom = [this] (int firstBin)
    {
        std::uint64_t count = 0;
        double sum = 0;

        for (auto i = static_cast<std::size_t> (firstBin); i < histogram.size(); ++i)
        {
            count += histogram[i].count;
            sum += histogram[i].energy;
        }

        return count > 0 ? sum / static_cast<double> (count) : 0.0;
    };

    const auto gate = std::max (absoluteGate, toLoudness (meanFrom (0)) + relativeGate);
    integrated = toLoudness (meanFrom (binFor (gate)));
}

double LoudnessMeter::meanOfLastSteps (int count) const noexcept
{
    double sum = 0;

    for (int i = 1; i <= count; ++i)
        sum += steps[static_cast<std::size_t> ((nextStep - i + shortTermSteps) % shortTermSteps)];

    return sum / count;
}

double LoudnessMeter::toLoudness (double energy) noexcept
{
    return energy > 0 ? -0.691 + 10.0 * std::log10 (energy) : silence;
}

int LoudnessMeter::binFor (double loudness) noexcept
{
    const auto position = std::clamp ((loudness - absoluteGate) * binsPerLU, 0.0, numBins - 1.0);
    return static_cast<int> (position);
}
}
