#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

/** Builds the sine-based signals that EBU Tech 3341 describes. */
struct ToneBuilder
{
    explicit ToneBuilder (double rate, double hz = 1000.0) : sampleRate (rate), frequency (hz) {}

    ToneBuilder& tone (double levelDecibels, double seconds)
    {
        return add (std::pow (10.0, levelDecibels / 20.0), seconds);
    }

    ToneBuilder& silence (double seconds)   { return add (0.0, seconds); }

    ToneBuilder& add (double gain, double seconds)
    {
        const auto count = std::lround (seconds * sampleRate);

        for (long i = 0; i < count; ++i)
        {
            const auto angle = 2.0 * std::numbers::pi * frequency * static_cast<double> (samples.size()) / sampleRate;
            samples.push_back (static_cast<float> (gain * std::sin (angle)));
        }

        return *this;
    }

    double sampleRate, frequency;
    std::vector<float> samples;
};

/** Sends the same signal to every channel in blocks, calling afterBlock with the samples sent so far. */
template <typename Meter, typename Callback>
void feed (Meter& meter, const std::vector<float>& samples, int blockSize, Callback&& afterBlock)
{
    const auto total = static_cast<int> (samples.size());

    for (int start = 0; start < total; start += blockSize)
    {
        const auto count = std::min (blockSize, total - start);
        const float* channels[] { samples.data() + start, samples.data() + start };
        meter.process (channels, count);
        afterBlock (start + count);
    }
}

template <typename Meter>
void feed (Meter& meter, const std::vector<float>& samples, int blockSize = 512)
{
    feed (meter, samples, blockSize, [] (int) {});
}
