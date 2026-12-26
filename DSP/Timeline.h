#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <limits>

namespace mixcoach
{
/** What happened during one second of the song. */
struct TimelineCell
{
    static constexpr float none = -std::numeric_limits<float>::infinity();

    float loudness = none;      // short-term LUFS
    float truePeak = none;      // dBTP
    float correlation = 1.0f;   // lowest value
    float presence = none;      // 2 to 5 kHz compared with the whole signal, in dB
    int bar = 0;                // 0 when the host does not say

    bool isEmpty() const noexcept   { return ! (loudness > none); }
};

/** One cell per second of song position, so replaying a section replaces its old readings.

    One thread writes and any thread reads, without locks. A reader may briefly see a
    mixture of an old and a new cell, which is harmless for a display.
*/
class Timeline
{
public:
    static constexpr int capacity = 3600;

    void clear() noexcept
    {
        length = 0;

        for (auto& cell : cells)
            cell.loudness = TimelineCell::none;
    }

    void write (int second, const TimelineCell& source) noexcept
    {
        if (second < 0 || second >= capacity)
            return;

        auto& cell = cells[static_cast<std::size_t> (second)];
        cell.truePeak = source.truePeak;
        cell.correlation = source.correlation;
        cell.presence = source.presence;
        cell.bar = source.bar;
        cell.loudness = source.loudness;
        length = std::max (length.load(), second + 1);
    }

    int getLength() const noexcept   { return length; }

    TimelineCell read (int second) const noexcept
    {
        const auto& cell = cells[static_cast<std::size_t> (second)];
        return { cell.loudness, cell.truePeak, cell.correlation, cell.presence, cell.bar };
    }

private:
    struct AtomicCell
    {
        std::atomic<float> loudness { TimelineCell::none }, truePeak { TimelineCell::none };
        std::atomic<float> correlation { 1.0f }, presence { TimelineCell::none };
        std::atomic<int> bar { 0 };
    };

    std::array<AtomicCell, capacity> cells;
    std::atomic<int> length { 0 };
};
}
