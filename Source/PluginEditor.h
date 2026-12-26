#pragma once

#include "PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

class MixCoachEditor final : public juce::AudioProcessorEditor,
                             private juce::Timer
{
public:
    explicit MixCoachEditor (MixCoachProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Reads the latest values. Runs on a timer; tests can call it directly. */
    void refresh();

private:
    static constexpr int framesPerSecond = 30;

    void timerCallback() override   { refresh(); }

    float getPeakLimit() const;
    void drawTile (juce::Graphics&, juce::Rectangle<int>, const juce::String& title,
                   float value, const juce::String& unit, const juce::String& note, bool warn) const;
    void drawBar (juce::Graphics&, juce::Rectangle<int>, const juce::String& title,
                  float value, const juce::String& unit, bool warn) const;

    MixCoachProcessor& mixCoach;

    juce::TextButton resetButton { "Reset" };
    juce::Label limitLabel { {}, "Peak limit" };
    juce::Slider limitSlider { juce::Slider::LinearBar, juce::Slider::NoTextBox };
    juce::AudioProcessorValueTreeState::SliderAttachment limitAttachment;

    MeterReadings readings;
    float displayedPeak = MeterReadings::silence;
    juce::uint32 lastBlockCount = 0;
    int framesWithoutAudio = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixCoachEditor)
};
