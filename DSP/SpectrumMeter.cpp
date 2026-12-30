#include "SpectrumMeter.h"

#include <algorithm>
#include <cmath>

namespace mixdsp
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

    size = PowerSpectrum::sizeFor (sampleRate);
    spectrum.prepare (size);
    left.assign (at (size), 0.0f);
    right.assign (at (size), 0.0f);

    scale = static_cast<float> (4.0 / (size * spectrum.getWindowPower() * std::max (1, channelsInUse)));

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
    spectrum.transform (left.data(), right.data(), writePosition);
    const auto power = [this] (int bin) { return spectrum.getPower (bin); };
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
}
