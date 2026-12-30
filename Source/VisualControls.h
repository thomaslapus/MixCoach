#pragma once

#include "VisualSettings.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** The panel for changing how the visualizer looks. */
class VisualControls final : public juce::Component
{
public:
    VisualControls();
    ~VisualControls() override;

    void setSettings (const VisualSettings&);

    /** Called after the user changes something. */
    std::function<void (const VisualSettings&)> onChange;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int height = 124;

private:
    struct Dial
    {
        explicit Dial (float VisualSettings::* setting) : value (setting) {}

        float VisualSettings::* value;
        juce::Label label;
        juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    };

    struct Swatch final : juce::Button
    {
        Swatch() : Button ({}) {}
        void paintButton (juce::Graphics&, bool, bool) override;
        juce::Colour colour;
        juce::Label label;
    };

    void addDial (float VisualSettings::* value, const juce::String& name, float low, float high, const juce::String& help);
    void change (const std::function<void (VisualSettings&)>&);
    void showPicker (std::size_t index);
    void prepareLabel (juce::Label&, const juce::String& text);
    void updateControls();

    VisualSettings settings;
    juce::ComboBox style, palette, colourMode;
    juce::Label styleLabel, paletteLabel, colourModeLabel;
    std::array<Swatch, 4> swatches;
    juce::OwnedArray<Dial> dials;
    juce::ToggleButton peaks { "Peaks" }, grid { "Grid" };
    juce::Component::SafePointer<juce::Component> picker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisualControls)
};
