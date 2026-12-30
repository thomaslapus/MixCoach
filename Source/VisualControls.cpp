#include "VisualControls.h"
#include "Views.h"

#include <juce_gui_extra/juce_gui_extra.h>

namespace
{
struct ColourPicker final : juce::ColourSelector,
                            private juce::ChangeListener
{
    ColourPicker (juce::Colour initial, std::function<void (juce::Colour)> callback)
        : ColourSelector (showColourAtTop | editableColour | showSliders | showColourspace), onPick (std::move (callback))
    {
        setCurrentColour (initial, juce::dontSendNotification);
        setColour (backgroundColourId, theme::panel);
        setColour (labelTextColourId, theme::text);
        setSize (260, 300);
        addChangeListener (this);
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override   { onPick (getCurrentColour()); }

    std::function<void (juce::Colour)> onPick;
};
}

void VisualControls::Swatch::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (colour);
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (highlighted || hasKeyboardFocus (false) ? theme::text : theme::dimText.withAlpha (0.6f));
    g.drawRoundedRectangle (area, 4.0f, 1.0f);
}

VisualControls::VisualControls()
{
    const auto prepareBox = [this] (juce::ComboBox& box, juce::Label& label, const juce::String& name)
    {
        prepareLabel (label, name);
        box.setTitle (name);
        box.setColour (juce::ComboBox::backgroundColourId, theme::track);
        box.setColour (juce::ComboBox::textColourId, theme::text);
        box.setColour (juce::ComboBox::outlineColourId, theme::track);
        addAndMakeVisible (box);
    };

    prepareBox (style, styleLabel, "Style");
    style.addItemList (VisualSettings::getStyleNames(), 1);
    style.onChange = [this] { change ([this] (auto& s) { s.style = static_cast<VisualSettings::Style> (style.getSelectedItemIndex()); }); };

    prepareBox (palette, paletteLabel, "Colors");
    palette.setTextWhenNothingSelected ("Custom");
    for (const auto& item : VisualSettings::getPalettes())
        palette.addItem (item.name, palette.getNumItems() + 1);
    palette.onChange = [this]
    {
        if (const auto index = palette.getSelectedItemIndex(); index >= 0)
            change ([index] (auto& s) { s.colours = VisualSettings::getPalettes()[static_cast<std::size_t> (index)].colours; });
    };

    prepareBox (colourMode, colourModeLabel, "Color by");
    colourMode.addItemList ({ "Frequency", "Level" }, 1);
    colourMode.onChange = [this] { change ([this] (auto& s) { s.colourMode = static_cast<VisualSettings::ColourMode> (colourMode.getSelectedItemIndex()); }); };

    const juce::StringArray names { "Low", "Middle", "High", "Background" };
    for (std::size_t i = 0; i < swatches.size(); ++i)
    {
        const auto name = names[static_cast<int> (i)];
        prepareLabel (swatches[i].label, name);
        swatches[i].setTitle (name + " color");
        swatches[i].setTooltip ("Choose the " + name.toLowerCase() + " color");
        swatches[i].onClick = [this, i] { showPicker (i); };
        addAndMakeVisible (swatches[i]);
    }

    addDial (&VisualSettings::line, "Line", 1, 10, "Thickness of the lines, bars, blocks or dots");
    addDial (&VisualSettings::fill, "Fill", 0, 1, "How solid the area under the line is");
    addDial (&VisualSettings::glow, "Glow", 0, 1, "Light around the lines or bars");
    addDial (&VisualSettings::motion, "Motion", 0, 1, "Left follows the sound quickly, right is slow and smooth");
    addDial (&VisualSettings::detail, "Detail", 0, 1, "Smoothness of the curve, or the number of bars");
    addDial (&VisualSettings::lift, "Height", 0, 36, "Raises or lowers the whole graph");
    addDial (&VisualSettings::tilt, "Tilt", 0, 6, "Raises the treble, in dB per octave. At 4.5 most finished songs look fairly level");

    for (auto* toggle : { &peaks, &grid })
    {
        toggle->setColour (juce::ToggleButton::textColourId, theme::text);
        toggle->setColour (juce::ToggleButton::tickColourId, theme::mix);
        toggle->setColour (juce::ToggleButton::tickDisabledColourId, theme::dimText);
        addAndMakeVisible (toggle);
    }

    peaks.setTooltip ("Hold the highest recent level (Curve, Bars, Blocks and Dots)");
    peaks.onClick = [this] { change ([this] (auto& s) { s.peaks = peaks.getToggleState(); }); };
    grid.onClick = [this] { change ([this] (auto& s) { s.grid = grid.getToggleState(); }); };
    updateControls();
}

VisualControls::~VisualControls()
{
    if (auto* box = dynamic_cast<juce::CallOutBox*> (picker.getComponent()))
        box->dismiss();
}

void VisualControls::prepareLabel (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (theme::font (12.0f));
    label.setColour (juce::Label::textColourId, theme::dimText);
    label.setBorderSize ({});
    addAndMakeVisible (label);
}

void VisualControls::addDial (float VisualSettings::* value, const juce::String& name, float low, float high, const juce::String& help)
{
    auto* dial = dials.add (new Dial (value));
    prepareLabel (dial->label, name);
    dial->slider.setRange (static_cast<double> (low), static_cast<double> (high));
    dial->slider.setDoubleClickReturnValue (true, static_cast<double> (VisualSettings().*value));
    dial->slider.setTitle (name);
    dial->slider.setTooltip (help);
    dial->slider.setColour (juce::Slider::trackColourId, theme::mix);
    dial->slider.setColour (juce::Slider::thumbColourId, theme::text);
    dial->slider.setColour (juce::Slider::backgroundColourId, theme::track);
    dial->slider.onValueChange = [this, dial]
    {
        change ([dial] (auto& s) { s.*(dial->value) = static_cast<float> (dial->slider.getValue()); });
    };
    addAndMakeVisible (dial->slider);
}

void VisualControls::change (const std::function<void (VisualSettings&)>& edit)
{
    edit (settings);
    updateControls();

    if (onChange != nullptr)
        onChange (settings);
}

void VisualControls::setSettings (const VisualSettings& newSettings)
{
    if (settings == newSettings)
        return;

    settings = newSettings;
    updateControls();
}

void VisualControls::updateControls()
{
    constexpr auto quietly = juce::dontSendNotification;
    style.setSelectedItemIndex (static_cast<int> (settings.style), quietly);
    colourMode.setSelectedItemIndex (static_cast<int> (settings.colourMode), quietly);

    int selected = -1;
    for (int i = 0; i < palette.getNumItems(); ++i)
        if (VisualSettings::getPalettes()[static_cast<std::size_t> (i)].colours == settings.colours)
            selected = i;
    palette.setSelectedItemIndex (selected, quietly);

    for (std::size_t i = 0; i < swatches.size(); ++i)
        if (std::exchange (swatches[i].colour, settings.colours[i]) != settings.colours[i])
            swatches[i].repaint();

    for (auto* dial : dials)
        dial->slider.setValue (static_cast<double> (settings.*(dial->value)), quietly);

    peaks.setToggleState (settings.peaks, quietly);
    grid.setToggleState (settings.grid, quietly);
}

void VisualControls::showPicker (std::size_t index)
{
    const juce::Component::SafePointer<VisualControls> self (this);
    auto content = std::make_unique<ColourPicker> (settings.colours[index], [self, index] (juce::Colour colour)
    {
        if (self != nullptr)
            self->change ([=] (auto& s) { s.colours[index] = colour.withAlpha (1.0f); });
    });

    // Keep it inside the plug-in window, as hosts do not always handle extra windows well.
    auto* parent = getTopLevelComponent();
    picker = &juce::CallOutBox::launchAsynchronously (std::move (content), parent->getLocalArea (&swatches[index], swatches[index].getLocalBounds()), parent);
}

void VisualControls::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
}

void VisualControls::resized()
{
    constexpr int gap = 10;
    auto area = getLocalBounds().reduced (12, 10);
    auto top = area.removeFromTop (area.getHeight() / 2);
    const auto widthFor = [&area] (int columns) { return (area.getWidth() - gap * (columns - 1)) / columns; };
    const auto width = widthFor (7), dialWidth = widthFor (dials.size() + 1);

    const auto place = [] (juce::Rectangle<int>& row, int cellWidth, juce::Component& label, juce::Component& control)
    {
        auto cell = row.removeFromLeft (cellWidth);
        row.removeFromLeft (gap);
        label.setBounds (cell.removeFromTop (17));
        control.setBounds (cell.removeFromTop (26));
    };

    place (top, width, styleLabel, style);
    place (top, width, paletteLabel, palette);
    place (top, width, colourModeLabel, colourMode);
    for (auto& swatch : swatches)
        place (top, width, swatch.label, swatch);

    for (auto* dial : dials)
        place (area, dialWidth, dial->label, dial->slider);

    peaks.setBounds (area.removeFromTop (22));
    grid.setBounds (area.removeFromTop (22));
}
