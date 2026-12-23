#pragma once

#include "PluginProcessor.h"

class MixCoachEditor final : public juce::AudioProcessorEditor
{
public:
    explicit MixCoachEditor (MixCoachProcessor&);

    void paint (juce::Graphics&) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixCoachEditor)
};
