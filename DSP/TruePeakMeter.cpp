#include "TruePeakMeter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mixcoach
{
namespace
{
double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;

    for (int k = 1; k < 40; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }

    return sum;
}

double windowedSinc (double t, double halfWidth)
{
    constexpr double beta = 5.5;
    const auto ratio = t / halfWidth;

    if (std::abs (ratio) > 1.0)
        return 0.0;

    const auto window = besselI0 (beta * std::sqrt (1.0 - ratio * ratio)) / besselI0 (beta);
    const auto x = std::numbers::pi * t;
    return window * (std::abs (t) < 1.0e-9 ? 1.0 : std::sin (x) / x);
}
}

void TruePeakMeter::prepare (double sampleRate, int numChannels)
{
    channelsInUse = std::clamp (numChannels, 0, maxChannels);

    // BS.1770 asks for at least 192 kHz. Doubling that keeps the worst-case
    // under-reading near the top of the audible range well inside tolerance.
    phases = sampleRate < 80000.0 ? 8 : sampleRate < 160000.0 ? 4 : 2;

    coefficients.assign (static_cast<std::size_t> (phases * tapsPerPhase), 0.0f);
    constexpr int centre = tapsPerPhase / 2;

    for (int phase = 0; phase < phases; ++phase)
    {
        std::array<double, tapsPerPhase> taps {};
        double sum = 0;

        // Stored oldest sample first, to match the history buffer.
        for (int i = 0; i < tapsPerPhase; ++i)
        {
            const auto delay = tapsPerPhase - 1 - i;
            const auto t = delay - centre + static_cast<double> (phase) / phases;
            sum += taps[static_cast<std::size_t> (i)] = windowedSinc (t, centre);
        }

        for (int i = 0; i < tapsPerPhase; ++i)
            coefficients[static_cast<std::size_t> (phase * tapsPerPhase + i)]
                = static_cast<float> (taps[static_cast<std::size_t> (i)] / sum);
    }

    reset();
}

void TruePeakMeter::reset() noexcept
{
    for (auto& history : histories)
        history.fill (0);

    writePosition = 0;
    maximum = 0;
}

float TruePeakMeter::process (const float* const* channels, int numSamples) noexcept
{
    float blockPeak = 0;

    for (int i = 0; i < numSamples; ++i)
    {
        for (int c = 0; c < channelsInUse; ++c)
        {
            auto* history = histories[static_cast<std::size_t> (c)].data();
            const auto input = channels[c][i];
            history[writePosition] = history[writePosition + tapsPerPhase] = std::isfinite (input) ? input : 0.0f;

            const auto* oldest = history + writePosition + 1;
            const auto* taps = coefficients.data();

            for (int phase = 0; phase < phases; ++phase, taps += tapsPerPhase)
            {
                float value = 0;

                for (int tap = 0; tap < tapsPerPhase; ++tap)
                    value += oldest[tap] * taps[tap];

                blockPeak = std::max (blockPeak, std::abs (value));
            }
        }

        writePosition = (writePosition + 1) % tapsPerPhase;
    }

    maximum = std::max (maximum, blockPeak);
    return blockPeak;
}
}
