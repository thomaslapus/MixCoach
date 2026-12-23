#include "PluginEditor.h"

MixCoachEditor::MixCoachEditor (MixCoachProcessor& processorToEdit)
    : AudioProcessorEditor (processorToEdit)
{
    setSize (480, 240);
}

void MixCoachEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff14181d));

    auto area = getLocalBounds().reduced (24);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (28.0f));
    g.drawText ("MixCoach", area.removeFromTop (area.getHeight() / 2), juce::Justification::centredBottom);

    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.setFont (juce::FontOptions (14.0f));
    g.drawText ("Passing audio through unchanged. Meters coming next.", area, juce::Justification::centredTop);
}
