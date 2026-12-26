#include "SpectrumMeter.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace mixcoach
{
namespace
{
std::size_t at (int index) noexcept   { return static_cast<std::size_t> (index); }
}

double SpectrumMeter::centreFrequency (int band) noexcept
{
    return 1000.0 * std::pow (10.0, (band - 17) / 10.0);
}

void SpectrumMeter::prepare (double sampleRate, int numChannels)
{
    channelsInUse = std::clamp (numChannels, 0, 2);

    // Longer frames at higher rates keep the same resolution in the bass.
    size = sampleRate < 80000.0 ? 8192 : sampleRate < 160000.0 ? 16384 : 32768;

    for (auto* buffer : { &left, &right, &window, &real, &imaginary })
        buffer->assign (at (size), 0.0f);

    cosines.resize (at (size / 2));
    sines.resize (at (size / 2));
    reversed.assign (at (size), 0);

    double windowPower = 0;

    for (int i = 0; i < size; ++i)
    {
        const auto value = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / size);
        window[at (i)] = static_cast<float> (value);
        windowPower += value * value;

        if (i > 0)
            reversed[at (i)] = (reversed[at (i / 2)] / 2) + ((i % 2) * size / 2);
    }

    for (int i = 0; i < size / 2; ++i)
    {
        const auto angle = -2.0 * std::numbers::pi * i / size;
        cosines[at (i)] = static_cast<float> (std::cos (angle));
        sines[at (i)] = static_cast<float> (std::sin (angle));
    }

    scale = static_cast<float> (4.0 / (size * windowPower * std::max (1, channelsInUse)));

    // Bins on a band edge are shared between the two bands in proportion.
    for (int band = 0; band < numBands; ++band)
    {
        const auto edge = std::pow (10.0, 0.05);
        const auto limit = size / 2 - 1.0;
        const auto low = std::min (limit, centreFrequency (band) / edge * size / sampleRate + 0.5);
        const auto high = std::min (limit, centreFrequency (band) * edge * size / sampleRate + 0.5);

        auto& bins = bandBins[at (band)];
        bins.first = static_cast<int> (low);
        bins.last = static_cast<int> (high);
        bins.firstWeight = static_cast<float> (bins.first == bins.last ? high - low : 1.0 - (low - bins.first));
        bins.lastWeight = static_cast<float> (bins.first == bins.last ? 0.0 : high - bins.last);
    }

    reset();
}

void SpectrumMeter::reset() noexcept
{
    std::fill (left.begin(), left.end(), 0.0f);
    std::fill (right.begin(), right.end(), 0.0f);
    writePosition = 0;
    samplesUntilFrame = size;
    totals.fill (0);
    framesAveraged = 0;
    frame.fill (0);
    average.fill (0);
}

void SpectrumMeter::process (const float* const* channels, int numSamples) noexcept
{
    if (channelsInUse == 0)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto l = channels[0][i];
        const auto r = channelsInUse > 1 ? channels[1][i] : 0.0f;
        left[at (writePosition)] = std::isfinite (l) ? l : 0.0f;
        right[at (writePosition)] = std::isfinite (r) ? r : 0.0f;
        writePosition = (writePosition + 1) % size;

        if (--samplesUntilFrame == 0)
        {
            analyse();
            samplesUntilFrame = size / 2;
        }
    }
}

void SpectrumMeter::analyse() noexcept
{
    // One complex transform measures both channels: left goes in as the real
    // part and right as the imaginary part.
    for (int i = 0; i < size; ++i)
    {
        const auto source = at ((writePosition + i) % size);
        const auto target = at (reversed[at (i)]);
        real[target] = left[source] * window[at (i)];
        imaginary[target] = right[source] * window[at (i)];
    }

    transform();

    const auto power = [this] (int bin)
    {
        const auto a = at (bin), b = at (size - bin);
        return 0.5f * (real[a] * real[a] + imaginary[a] * imaginary[a]
                       + real[b] * real[b] + imaginary[b] * imaginary[b]);
    };

    float total = 0;

    for (int band = 0; band < numBands; ++band)
    {
        const auto& bins = bandBins[at (band)];
        auto sum = bins.firstWeight * power (std::max (1, bins.first));

        for (int bin = bins.first + 1; bin < bins.last; ++bin)
            sum += power (bin);

        if (bins.last > bins.first)
            sum += bins.lastWeight * power (bins.last);

        total += frame[at (band)] = sum * scale;
    }

    ++frameCount;

    if (total < 1.0e-7f) // -70 dB
        return;

    ++framesAveraged;

    for (int band = 0; band < numBands; ++band)
    {
        totals[at (band)] += static_cast<double> (frame[at (band)]);
        average[at (band)] = static_cast<float> (totals[at (band)] / static_cast<double> (framesAveraged));
    }
}

void SpectrumMeter::transform() noexcept
{
    for (int half = 1; half < size; half *= 2)
    {
        const auto stride = size / (half * 2);

        for (int start = 0; start < size; start += half * 2)
        {
            for (int i = 0; i < half; ++i)
            {
                const auto a = at (start + i), b = at (start + i + half);
                const auto c = cosines[at (i * stride)], s = sines[at (i * stride)];
                const auto re = real[b] * c - imaginary[b] * s;
                const auto im = real[b] * s + imaginary[b] * c;
                real[b] = real[a] - re;
                imaginary[b] = imaginary[a] - im;
                real[a] += re;
                imaginary[a] += im;
            }
        }
    }
}
}
