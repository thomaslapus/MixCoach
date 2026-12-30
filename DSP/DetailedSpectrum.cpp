#include "DetailedSpectrum.h"

#include <algorithm>
#include <cmath>

namespace mixdsp
{
double DetailedSpectrum::frequencyAt (double position) noexcept
{
    return 20.0 * std::pow (1000.0, position);
}

void DetailedSpectrum::prepare (double sampleRate)
{
    rate = sampleRate;
    const auto size = PowerSpectrum::sizeFor (sampleRate);
    static_assert (32768 <= SampleFeed::capacity / 2);
    spectrum.prepare (size);
    left.assign (static_cast<std::size_t> (size), 0.0f);
    right.assign (static_cast<std::size_t> (size), 0.0f);

    // Average the two channels, and make the peak of a full-scale sine 1.0.
    scale = static_cast<float> (2.0 / (spectrum.getWindowSum() * spectrum.getWindowSum()));
    points.fill (silence);
}

float DetailedSpectrum::levelOf (int bin) const noexcept
{
    const auto last = spectrum.getSize() / 2 - 1;
    return bin > last ? silence
                      : 10.0f * std::log10 (std::max (1.0e-14f, spectrum.getPower (std::max (1, bin)) * scale));
}

const DetailedSpectrum::Points& DetailedSpectrum::measure (const SampleFeed& feed) noexcept
{
    if (rate <= 0)
        return points;

    feed.read (left.data(), right.data(), spectrum.getSize());
    spectrum.transform (left.data(), right.data());

    const auto binsPerHertz = spectrum.getSize() / rate;

    for (int i = 0; i < numPoints; ++i)
    {
        const auto binAt = [&] (double offset) { return frequencyAt ((i + offset) / (numPoints - 1.0)) * binsPerHertz; };
        const auto low = static_cast<int> (std::ceil (binAt (-0.5)));
        const auto high = static_cast<int> (std::floor (binAt (0.5)));
        auto& level = points[static_cast<std::size_t> (i)];

        if (high > low)
        {
            level = silence;
            for (int bin = low; bin <= high; ++bin)
                level = std::max (level, levelOf (bin));
            continue;
        }

        // In the bass there are more points than bins, so draw a smooth curve through the bins.
        const auto position = binAt (0.0);
        const auto bin = static_cast<int> (position);
        const auto t = static_cast<float> (position - bin);
        const auto a = levelOf (bin - 1), b = levelOf (bin), c = levelOf (bin + 1), d = levelOf (bin + 2);
        const auto curve = b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
        level = std::clamp (curve, silence, std::max (b, c) + 1.0f);
    }

    return points;
}
}
