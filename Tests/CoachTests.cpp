#include <Coach.h>
#include <juce_core/juce_core.h>

using namespace mixcoach;

class CoachTests final : public juce::UnitTest
{
public:
    CoachTests() : UnitTest ("Coach") {}

    void runTest() override
    {
        beginTest ("A healthy mix gets no advice, with or without a reference");
        auto input = healthy();
        expect (ids (input).isEmpty());
        const auto reference = input.mix;
        input.reference = &reference;
        expect (ids (input).isEmpty());

        beginTest ("Stays quiet until enough audio is measured, except about peaks");
        input = healthy();
        input.mix.measuredSeconds = 5;
        input.mix.integrated = -30;
        expect (ids (input).isEmpty());
        input.mix.truePeak = 0.5;
        expect (ids (input) == juce::StringArray { "peak" });

        beginTest ("Peak advice names the amount and the bar");
        input = healthy();
        input.mix.truePeak = 0.5;
        input.timeline[20].truePeak = 0.5f;
        const auto peak = Coach().evaluate (input).front();
        expect (contains (peak.title, "1.5 dB"), peak.title);
        expect (contains (peak.detail, "bar 11"), peak.detail);

        beginTest ("Mono problems must last three seconds");
        input = healthy();
        input.timeline[8].correlation = input.timeline[9].correlation = -0.5f;
        expect (ids (input).isEmpty());
        input.timeline[10].correlation = -0.5f;
        expect (ids (input) == juce::StringArray { "mono" });
        expect (contains (Coach().evaluate (input).front().detail, "bar 5"));

        beginTest ("Harsh sections are found against the rest of the song");
        input = healthy();
        for (std::size_t i = 30; i < 35; ++i)
            input.timeline[i].presence = -8.0f;
        expect (ids (input) == juce::StringArray { "harsh" });

        beginTest ("Each tonal region is recognised in both directions");
        for (const auto& [band, id] : { std::pair<std::size_t, const char*> { 2, "sub" }, { 7, "bass" }, { 11, "lowmid" },
                                        { 16, "mid" }, { 22, "presence" }, { 26, "high" }, { 29, "air" } })
        {
            for (const auto gain : { 10.0f, 0.02f })
            {
                input = healthy();
                input.reference = &reference;
                for (std::size_t i = band > 0 ? band - 1 : 0; i <= band + 1; ++i)
                    input.mix.bands[i] *= gain;
                const auto advice = Coach().evaluate (input);
                const auto match = std::find_if (advice.begin(), advice.end(), [wanted = id] (const auto& a) { return a.id == wanted; });
                expect (match != advice.end(), juce::String ("Missed ") + id);
                if (match != advice.end())
                    expect (contains (match->title, gain > 1 ? "louder" : "quieter"), match->title);
            }
        }

        beginTest ("Being quieter overall is not mistaken for a tonal difference");
        input = healthy();
        input.reference = &reference;
        input.mix.integrated -= 8;
        for (auto& band : input.mix.bands)
            band *= std::pow (10.0f, -0.8f);
        expect (ids (input) == juce::StringArray { "loudness" });

        beginTest ("Flat dynamics compared with the reference");
        input = healthy();
        input.reference = &reference;
        input.mix.range = 2;
        expect (ids (input) == juce::StringArray { "range" });

        beginTest ("The worst problem comes first");
        input = healthy();
        input.mix.integrated = -20;
        input.mix.truePeak = 1.0;
        expect (ids (input) == juce::StringArray { "peak", "loudness" });

        beginTest ("Advice does not flicker around a threshold");
        Coach coach;
        input = healthy();
        input.mix.integrated = -14.9;
        expect (coach.evaluate (input).empty());
        input.mix.integrated = -15.1;
        expectEquals (static_cast<int> (coach.evaluate (input).size()), 1);
        input.mix.integrated = -14.9;
        expectEquals (static_cast<int> (coach.evaluate (input).size()), 1);
        input.mix.integrated = -14.6;
        expect (coach.evaluate (input).empty());
    }

private:
    static bool contains (const std::string& text, const char* part)   { return text.find (part) != std::string::npos; }

    static CoachInput healthy()
    {
        CoachInput input;
        input.mix = { -14.0, 7.0, -1.5, 90.0, {} };

        for (std::size_t i = 0; i < input.mix.bands.size(); ++i)
            input.mix.bands[i] = std::pow (10.0f, -2.5f - 0.05f * static_cast<float> (i));

        for (int i = 0; i < 90; ++i)
            input.timeline.push_back ({ -14.0f, -2.0f, 0.7f, -16.0f, 1 + i / 2 });

        return input;
    }

    static juce::StringArray ids (const CoachInput& input)
    {
        juce::StringArray result;
        for (const auto& advice : Coach().evaluate (input))
            result.add (advice.id);
        return result;
    }
};

static CoachTests coachTests;
