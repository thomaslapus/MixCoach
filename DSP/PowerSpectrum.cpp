#include "PowerSpectrum.h"

#include <cmath>
#include <numbers>

namespace mixdsp
{
namespace
{
std::size_t at (int index) noexcept   { return static_cast<std::size_t> (index); }
}

void PowerSpectrum::prepare (int newSize)
{
    size = newSize;
    windowSum = windowPower = 0;

    for (auto* buffer : { &window, &real, &imaginary })
        buffer->assign (at (size), 0.0f);

    cosines.resize (at (size / 2));
    sines.resize (at (size / 2));
    reversed.assign (at (size), 0);

    for (int i = 0; i < size; ++i)
    {
        const auto value = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / size);
        window[at (i)] = static_cast<float> (value);
        windowSum += value;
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
}

float PowerSpectrum::getPower (int bin) const noexcept
{
    const auto a = at (bin), b = at (size - bin);
    return 0.5f * (real[a] * real[a] + imaginary[a] * imaginary[a]
                   + real[b] * real[b] + imaginary[b] * imaginary[b]);
}

void PowerSpectrum::transform (const float* left, const float* right, int oldest) noexcept
{
    // One complex transform measures both channels: left goes in as the real
    // part and right as the imaginary part.
    for (int i = 0; i < size; ++i)
    {
        const auto source = at ((oldest + i) % size);
        const auto target = at (reversed[at (i)]);
        real[target] = left[source] * window[at (i)];
        imaginary[target] = right[source] * window[at (i)];
    }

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
