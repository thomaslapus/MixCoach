#include "Coach.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mixcoach
{
namespace
{
struct Region
{
    const char* id;
    const char* name;
    bool plural;
    double low, high;
};

constexpr Region regions[] {
    { "sub", "Sub bass", false, 18, 56 },
    { "bass", "Bass", false, 56, 180 },
    { "lowmid", "Low mids", true, 180, 450 },
    { "mid", "Mids", true, 450, 1800 },
    { "presence", "Upper mids", true, 1800, 5600 },
    { "high", "Highs", true, 5600, 11200 },
    { "air", "Air", false, 11200, 22400 },
};

std::string number (double value, int decimals = 1)
{
    char text[32];
    std::snprintf (text, sizeof (text), "%.*f", decimals, value);
    return text;
}

std::string frequencyName (double hertz)
{
    // Third-octave centres are usually quoted as these rounded values.
    constexpr double nominal[] { 20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800,
                                 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
    auto best = nominal[0];

    for (const auto candidate : nominal)
        if (std::abs (std::log (candidate / hertz)) < std::abs (std::log (best / hertz)))
            best = candidate;

    return best < 1000 ? number (best, 0) + " Hz" : number (best / 1000.0, best == 1250 || best == 3150 ? 2 : 1) + " kHz";
}

double toDecibels (double power)
{
    return 10.0 * std::log10 (std::max (power, 1.0e-12));
}

/** "bar 12", or the song time when the host gives no bars. */
std::string placeName (const std::vector<TimelineCell>& timeline, int second)
{
    if (const auto bar = timeline[static_cast<std::size_t> (second)].bar; bar > 0)
        return "bar " + std::to_string (bar);

    char text[16];
    std::snprintf (text, sizeof (text), "%d:%02d", second / 60, second % 60);
    return text;
}

struct Run
{
    int start = 0, length = 0;
};

template <typename Test>
Run longestRun (const std::vector<TimelineCell>& timeline, Test&& test)
{
    Run best, current;

    for (int i = 0; i < static_cast<int> (timeline.size()); ++i)
    {
        const auto& cell = timeline[static_cast<std::size_t> (i)];

        if (cell.isEmpty() || ! test (cell))
        {
            current = {};
            continue;
        }

        if (current.length++ == 0)
            current.start = i;

        if (current.length > best.length)
            best = current;
    }

    return best;
}
}

std::array<float, SpectrumMeter::numBands> compareTone (const MixProfile& mix, const MixProfile& reference)
{
    std::array<float, SpectrumMeter::numBands> difference {};
    const auto offset = mix.integrated - reference.integrated;

    if (! std::isfinite (offset))
        return difference;

    for (std::size_t i = 0; i < difference.size(); ++i)
        difference[i] = static_cast<float> (toDecibels (mix.bands[i]) - toDecibels (reference.bands[i]) - offset);

    return difference;
}

bool Coach::passes (const std::string& id, double value, double threshold, double release)
{
    const auto passed = value >= (active.count (id) > 0 ? threshold - release : threshold);

    if (passed)
        stillActive.insert (id);

    return passed;
}

std::vector<Advice> Coach::evaluate (const CoachInput& input)
{
    const auto& mix = input.mix;
    const auto& timeline = input.timeline;
    std::vector<Advice> advice;
    stillActive.clear();

    // Peaks are facts, so they do not need a minimum amount of audio.
    if (const auto excess = mix.truePeak - input.peakLimit; passes ("peak", excess, 0.05, 0.0))
    {
        auto place = std::string();
        const auto loudest = std::max_element (timeline.begin(), timeline.end(),
                                               [] (const auto& a, const auto& b) { return a.truePeak < b.truePeak; });

        if (loudest != timeline.end() && ! loudest->isEmpty())
            place = ", highest near " + placeName (timeline, static_cast<int> (loudest - timeline.begin()));

        advice.push_back ({ "peak",
                            "True peak is " + number (excess) + " dB over your limit",
                            "It reaches " + number (mix.truePeak) + " dBTP" + place
                                + ". Lower the output or limiter ceiling by at least " + number (excess) + " dB.",
                            6.0 + excess });
    }

    if (mix.measuredSeconds >= minimumSeconds)
    {
        const auto mono = longestRun (timeline, [] (const auto& cell) { return cell.correlation < -0.1f; });

        if (passes ("mono", mono.length, minimumProblemSeconds, 1))
            advice.push_back ({ "mono",
                                "Parts of the mix may disappear in mono",
                                "The channels cancel for " + std::to_string (mono.length) + " s from "
                                    + placeName (timeline, mono.start)
                                    + ". Check stereo wideners and polarity there.",
                                5.0 });

        // Harshness is judged against the rest of the same song, not a fixed ideal.
        std::vector<float> presence;
        for (const auto& cell : timeline)
            if (! cell.isEmpty() && std::isfinite (cell.presence))
                presence.push_back (cell.presence);

        if (! presence.empty())
        {
            const auto middle = presence.begin() + static_cast<std::ptrdiff_t> (presence.size() / 2);
            std::nth_element (presence.begin(), middle, presence.end());
            const auto usual = *middle;
            const auto harsh = longestRun (timeline, [usual] (const auto& cell)
            {
                return cell.presence > usual + 6.0f && cell.presence > -12.0f && cell.loudness > -40.0f;
            });

            if (passes ("harsh", harsh.length, minimumProblemSeconds, 1))
                advice.push_back ({ "harsh",
                                    "The mix gets harsher from " + placeName (timeline, harsh.start),
                                    "2 to 5 kHz jumps more than 6 dB above its usual balance for "
                                        + std::to_string (harsh.length)
                                        + " s. Look for a vocal, cymbal or guitar that needs taming.",
                                    3.5 });
        }

        if (input.reference != nullptr && std::isfinite (input.reference->integrated))
        {
            const auto& reference = *input.reference;
            const auto difference = compareTone (mix, reference);
            const auto offset = mix.integrated - reference.integrated;
            double mixTotal = 0;

            for (const auto band : mix.bands)
                mixTotal += band;

            for (const auto& region : regions)
            {
                double mixPower = 0, referencePower = 0;
                int worst = -1;
                float worstDifference = 0;

                for (std::size_t i = 0; i < difference.size(); ++i)
                {
                    const auto centre = SpectrumMeter::centreFrequency (static_cast<int> (i));

                    if (centre < region.low || centre >= region.high)
                        continue;

                    mixPower += mix.bands[i];
                    referencePower += reference.bands[i];
                }

                const auto change = toDecibels (mixPower) - toDecibels (referencePower) - offset;

                // Point at the band that is furthest out in the same direction.
                for (std::size_t i = 0; i < difference.size(); ++i)
                {
                    const auto centre = SpectrumMeter::centreFrequency (static_cast<int> (i));

                    if (centre >= region.low && centre < region.high
                        && (worst < 0 || (change > 0 ? difference[i] > worstDifference : difference[i] < worstDifference)))
                    {
                        worst = static_cast<int> (i);
                        worstDifference = difference[i];
                    }
                }

                // Ignore regions that are practically empty in both songs.
                const auto strongest = std::max (toDecibels (mixPower), toDecibels (referencePower) + offset);
                if (strongest < toDecibels (mixTotal) - 60.0)
                    continue;

                if (passes (region.id, std::abs (change), 2.5, 0.5))
                    advice.push_back ({ region.id,
                                        std::string (region.name) + (region.plural ? " are " : " is ")
                                            + number (std::abs (change)) + " dB "
                                            + (change > 0 ? "louder" : "quieter") + " than your reference",
                                        std::string (change > 0 ? "Try a gentle cut around " : "Try a gentle boost around ")
                                            + frequencyName (SpectrumMeter::centreFrequency (worst))
                                            + ", or adjust the instruments that live there.",
                                        std::min (std::abs (change), 5.5) });
            }

            // Loudness range needs a good stretch of the song to mean anything.
            const auto rangeChange = reference.range - mix.range;
            if (mix.measuredSeconds >= 60.0 && std::isfinite (rangeChange) && passes ("range", rangeChange, 4.0, 0.5))
                advice.push_back ({ "range",
                                    "Dynamics are flatter than your reference",
                                    "The loudness range is " + number (mix.range) + " LU, compared with "
                                        + number (reference.range) + " LU. Try less compression, or bigger level changes between sections.",
                                    2.0 });
        }

        const auto loudnessChange = mix.integrated - input.loudnessTarget;
        if (passes ("loudness", std::abs (loudnessChange), 1.0, 0.3))
            advice.push_back ({ "loudness",
                                number (std::abs (loudnessChange)) + " LU " + (loudnessChange > 0 ? "above" : "below")
                                    + " your loudness target",
                                "Integrated loudness is " + number (mix.integrated) + " LUFS and your target is "
                                    + number (input.loudnessTarget) + ". Set the final level last, after fixing the balance.",
                                1.0 });
    }

    active = stillActive;
    std::stable_sort (advice.begin(), advice.end(), [] (const auto& a, const auto& b) { return a.severity > b.severity; });
    return advice;
}
}
