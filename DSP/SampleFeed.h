#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace mixdsp
{
/** Hands the most recent audio to the window without locks.

    One thread writes and any thread reads. A reader copies at most half the
    buffer, so the writer would have to overtake it by a third of a second at
    96 kHz to disturb a copy, and even that would only blemish one drawn frame.
*/
class SampleFeed
{
public:
    static constexpr int capacity = 65536;

    void write (const float* left, const float* right, int numSamples) noexcept
    {
        const auto start = position.load (std::memory_order_relaxed);

        for (int i = 0; i < numSamples; ++i)
        {
            const auto index = static_cast<std::size_t> ((start + static_cast<std::uint32_t> (i)) % capacity);
            samples[0][index].store (std::isfinite (left[i]) ? left[i] : 0.0f, std::memory_order_relaxed);
            samples[1][index].store (std::isfinite (right[i]) ? right[i] : 0.0f, std::memory_order_relaxed);
        }

        position.store (start + static_cast<std::uint32_t> (numSamples), std::memory_order_release);
    }

    /** Copies the latest samples, oldest first. numSamples may be up to half the capacity. */
    void read (float* left, float* right, int numSamples) const noexcept
    {
        const auto start = position.load (std::memory_order_acquire) - static_cast<std::uint32_t> (numSamples);

        for (int i = 0; i < numSamples; ++i)
        {
            const auto index = static_cast<std::size_t> ((start + static_cast<std::uint32_t> (i)) % capacity);
            left[i] = samples[0][index].load (std::memory_order_relaxed);
            right[i] = samples[1][index].load (std::memory_order_relaxed);
        }
    }

private:
    std::array<std::array<std::atomic<float>, capacity>, 2> samples {};
    std::atomic<std::uint32_t> position { 0 }; // wraps safely, as the capacity is a power of two
};
}
