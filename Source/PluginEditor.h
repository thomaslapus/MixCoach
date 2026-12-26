#pragma once

#include "PluginProcessor.h"
#include "Views.h"

#include <juce_audio_utils/juce_audio_utils.h>

class MixCoachEditor final : public juce::AudioProcessorEditor,
                             public juce::FileDragAndDropTarget,
                             private juce::Timer
{
public:
    explicit MixCoachEditor (MixCoachProcessor&);
    ~MixCoachEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    /** Reads the latest values. Runs on a timer; tests can call it directly. */
    void refresh();

private:
    static constexpr int framesPerSecond = 30;

    void timerCallback() override   { refresh(); }
    void chooseReference();
    void updateCoach (const MeterReadings&, const MixCoachProcessor::ReferenceInfo&);
    float getParameter (const char* id) const;

    /** A labelled value that can be dragged or typed. */
    struct LevelControl
    {
        LevelControl (MixCoachEditor&, const char* id, const juce::String& name, const juce::String& unit, const juce::String& help);

        juce::Label label;
        juce::Slider slider { juce::Slider::LinearBar, juce::Slider::NoTextBox };
        juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    };

    MixCoachProcessor& mixCoach;
    juce::SharedResourcePointer<juce::TooltipWindow> tooltips;

    juce::TextButton mixButton { "Mix" }, referenceButton { "Reference" };
    juce::TextButton loadButton { "Load reference..." }, resetButton { "Reset" };
    LevelControl target, limit;
    std::unique_ptr<juce::FileChooser> chooser;

    LevelView levels;
    SpectrumView spectrum;
    StereoView stereo;
    TimelineView timeline;
    CoachView coachView;
    mixcoach::Coach coach;

    float displayedPeak = MeterReadings::silence;
    juce::uint32 lastBlockCount = 0;
    int framesWithoutAudio = 0;
    int framesUntilCoach = 0;
    bool showingBanner = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixCoachEditor)
};
