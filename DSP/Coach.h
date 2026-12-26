#pragma once

#include "SpectrumMeter.h"
#include "Timeline.h"

#include <set>
#include <string>
#include <vector>

namespace mixcoach
{
/** Everything the coach needs to know about a finished piece of audio. */
struct MixProfile
{
    double integrated = TimelineCell::none;
    double range = TimelineCell::none;
    double truePeak = TimelineCell::none;
    double measuredSeconds = 0;
    SpectrumMeter::Bands bands {};
};

struct CoachInput
{
    MixProfile mix;
    const MixProfile* reference = nullptr;
    std::vector<TimelineCell> timeline;
    double peakLimit = -1.0;
    double loudnessTarget = -14.0;
};

struct Advice
{
    std::string id, title, detail;
    double severity = 0;
};

/** Level of each band compared with the reference once both are equally loud, in dB. */
std::array<float, SpectrumMeter::numBands> compareTone (const MixProfile& mix, const MixProfile& reference);

/** Turns measurements into plain advice, worst problem first.

    Every rule has a threshold. Once a rule has fired it stays until the problem is
    clearly gone, so advice does not flicker while a value hovers near the edge.
    Runs on the message thread.
*/
class Coach
{
public:
    static constexpr double minimumSeconds = 10.0;
    static constexpr int minimumProblemSeconds = 3;

    std::vector<Advice> evaluate (const CoachInput&);

private:
    /** Remembers which rules are active and relaxes their thresholds slightly. */
    bool passes (const std::string& id, double value, double threshold, double release);

    std::set<std::string> active, stillActive;
};
}
