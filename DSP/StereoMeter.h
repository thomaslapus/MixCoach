#pragma once

#include <cmath>

namespace mixcoach
{
/** Tracks how alike the two channels are over roughly the last 300 ms. Never allocates. */
class StereoMeter
{
public:
    void prepare (double sampleRate, int numChannels) noexcept
    {
        isStereo = numChannels > 1;
        smoothing = 1.0 - std::exp (-1.0 / (0.3 * sampleRate));
        reset();
    }

    void reset() noexcept   { ll = rr = lr = 0; }

    void process (const float* const* channels, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto l = finite (channels[0][i]);
            const auto r = isStereo ? finite (channels[1][i]) : l;
            ll += smoothing * (l * l - ll);
            rr += smoothing * (r * r - rr);
            lr += smoothing * (l * r - lr);
        }
    }

    bool hasSignal() const noexcept   { return ll + rr > 1.0e-7; }

    /** 1 is mono, 0 is unrelated, and below 0 the channels cancel each other in mono. */
    float getCorrelation() const noexcept
    {
        const auto product = ll * rr;
        return product > 1.0e-16 ? static_cast<float> (lr / std::sqrt (product)) : 0.0f;
    }

    /** 0 is mono, 0.5 is unrelated channels and 1 is fully out of phase. */
    float getWidth() const noexcept
    {
        const auto mid = std::sqrt (std::fmax (0.0, ll + rr + 2.0 * lr));
        const auto side = std::sqrt (std::fmax (0.0, ll + rr - 2.0 * lr));
        return mid + side > 0 ? static_cast<float> (side / (mid + side)) : 0.0f;
    }

private:
    static double finite (float x) noexcept   { return std::isfinite (x) ? static_cast<double> (x) : 0.0; }

    bool isStereo = true;
    double smoothing = 0, ll = 0, rr = 0, lr = 0;
};
}
