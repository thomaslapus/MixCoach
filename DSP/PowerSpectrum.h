#pragma once

#include <vector>

namespace mixdsp
{
/** A windowed Fourier transform that measures the power of two channels at once.
    Only prepare() allocates.
*/
class PowerSpectrum
{
public:
    /** Longer transforms at higher rates keep the same resolution in the bass. */
    static int sizeFor (double sampleRate) noexcept
    {
        return sampleRate < 80000.0 ? 8192 : sampleRate < 160000.0 ? 16384 : 32768;
    }

    /** The size must be a power of two. */
    void prepare (int newSize);
    int getSize() const noexcept                { return size; }

    /** Transforms getSize() samples from each circular buffer, starting with the one at oldest. */
    void transform (const float* left, const float* right, int oldest = 0) noexcept;

    /** The power of both channels added together, before any scaling. */
    float getPower (int bin) const noexcept;

    double getWindowSum() const noexcept        { return windowSum; }
    double getWindowPower() const noexcept      { return windowPower; }

private:
    int size = 0;
    double windowSum = 0, windowPower = 0;
    std::vector<float> window, real, imaginary, cosines, sines;
    std::vector<int> reversed;
};
}
