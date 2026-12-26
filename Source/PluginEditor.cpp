#include "PluginEditor.h"

#include <cmath>

namespace
{
const juce::Colour background { 0xff14181d };
const juce::Colour panel      { 0xff1f262e };
const juce::Colour track      { 0xff2d3742 };
const juce::Colour text       { 0xfff2f5f7 };
const juce::Colour dimText    { 0xffa3b0bc };
const juce::Colour level      { 0xff3fc1b0 };
const juce::Colour warning    { 0xffff6b5e };

constexpr float barMinimum = -60.0f;
constexpr float barMaximum = 3.0f;

juce::String format (float value)
{
    return std::isfinite (value) ? juce::String (value, 1) : juce::String ("--");
}
}

MixCoachEditor::MixCoachEditor (MixCoachProcessor& processorToEdit)
    : AudioProcessorEditor (processorToEdit),
      mixCoach (processorToEdit),
      limitAttachment (processorToEdit.parameters, MixCoachProcessor::peakLimitId, limitSlider)
{
    resetButton.setColour (juce::TextButton::buttonColourId, track);
    resetButton.setColour (juce::TextButton::textColourOffId, text);
    resetButton.setTooltip ("Clear all readings and start measuring again");
    resetButton.onClick = [this]
    {
        mixCoach.requestReset();
        displayedPeak = MeterReadings::silence;
        refresh();
    };
    addAndMakeVisible (resetButton);

    limitLabel.setColour (juce::Label::textColourId, dimText);
    limitLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (limitLabel);

    limitSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 90, 26);
    limitSlider.setTextValueSuffix (" dBTP");
    limitSlider.setColour (juce::Slider::backgroundColourId, panel);
    limitSlider.setColour (juce::Slider::trackColourId, track);
    limitSlider.setColour (juce::Slider::textBoxTextColourId, text);
    limitSlider.setColour (juce::Slider::textBoxOutlineColourId, track);
    limitSlider.setTooltip ("Warn when the true peak goes above this level");
    limitSlider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (limitSlider);

    setSize (560, 340);
    refresh();
    startTimerHz (framesPerSecond);
}

float MixCoachEditor::getPeakLimit() const
{
    return mixCoach.parameters.getRawParameterValue (MixCoachProcessor::peakLimitId)->load();
}

void MixCoachEditor::refresh()
{
    readings = mixCoach.getReadings();

    // Some hosts stop calling plug-ins when playback stops. Clear the live
    // values then, but keep the totals so they can still be read.
    const auto blockCount = mixCoach.getBlockCount();
    framesWithoutAudio = blockCount == lastBlockCount ? framesWithoutAudio + 1 : 0;
    lastBlockCount = blockCount;

    if (framesWithoutAudio > framesPerSecond / 2)
        readings.momentary = readings.shortTerm = MeterReadings::silence;

    // Jump up to new peaks at once, then fall at 20 dB per second.
    const auto fallen = displayedPeak - 20.0f / framesPerSecond;
    displayedPeak = juce::jmax (mixCoach.takeRecentTruePeak(), fallen);

    if (displayedPeak < barMinimum)
        displayedPeak = MeterReadings::silence;

    repaint();
}

void MixCoachEditor::resized()
{
    auto header = getLocalBounds().reduced (16).removeFromTop (28);
    resetButton.setBounds (header.removeFromRight (72));
    header.removeFromRight (12);
    limitSlider.setBounds (header.removeFromRight (100));
    limitLabel.setBounds (header.removeFromRight (90));
}

void MixCoachEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
    auto area = getLocalBounds().reduced (16);

    g.setColour (text);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("MixCoach", area.removeFromTop (28), juce::Justification::centredLeft);
    area.removeFromTop (14);

    const auto limit = getPeakLimit();
    const auto overLimit = readings.maximumTruePeak > limit;

    auto tiles = area.removeFromTop (122);
    auto left = tiles.removeFromLeft ((tiles.getWidth() - 12) / 2);
    tiles.removeFromLeft (12);

    drawTile (g, left, "Integrated loudness", readings.integrated, "LUFS", "Since last reset", false);
    drawTile (g, tiles, "Highest true peak", readings.maximumTruePeak, "dBTP",
              ! std::isfinite (readings.maximumTruePeak) ? juce::String ("Since last reset")
                  : overLimit ? "Over limit by " + juce::String (readings.maximumTruePeak - limit, 1) + " dB"
                              : juce::String ("Within limit"),
              overLimit);

    area.removeFromTop (14);
    const auto rowHeight = area.getHeight() / 3;

    drawBar (g, area.removeFromTop (rowHeight), "Momentary", readings.momentary, "LUFS", false);
    drawBar (g, area.removeFromTop (rowHeight), "Short-term", readings.shortTerm, "LUFS", false);
    drawBar (g, area.removeFromTop (rowHeight), "True peak", displayedPeak, "dBTP", displayedPeak > limit);
}

void MixCoachEditor::drawTile (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title,
                               float value, const juce::String& unit, const juce::String& note, bool warn) const
{
    g.setColour (panel);
    g.fillRoundedRectangle (bounds.toFloat(), 8.0f);

    auto area = bounds.reduced (14, 10);
    g.setColour (dimText);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (title, area.removeFromTop (18), juce::Justification::centredLeft);

    auto noteArea = area.removeFromBottom (18);
    g.setColour (warn ? warning : dimText);
    g.drawText (note, noteArea, juce::Justification::centredLeft);

    g.setColour (dimText);
    g.drawText (unit, area.removeFromRight (44).withTrimmedBottom (12), juce::Justification::bottomRight);

    g.setColour (warn ? warning : text);
    g.setFont (juce::FontOptions (46.0f, juce::Font::bold));
    g.drawText (format (value), area, juce::Justification::centredLeft);
}

void MixCoachEditor::drawBar (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title,
                              float value, const juce::String& unit, bool warn) const
{
    g.setFont (juce::FontOptions (14.0f));
    g.setColour (dimText);
    g.drawText (title, bounds.removeFromLeft (84), juce::Justification::centredLeft);
    g.drawText (unit, bounds.removeFromRight (42), juce::Justification::centredRight);

    g.setColour (warn ? warning : text);
    g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    g.drawText (format (value), bounds.removeFromRight (58), juce::Justification::centredRight);

    const auto bar = bounds.withSizeKeepingCentre (bounds.getWidth(), 14).toFloat();
    g.setColour (track);
    g.fillRoundedRectangle (bar, 4.0f);

    if (value > barMinimum)
    {
        const auto proportion = juce::jlimit (0.0f, 1.0f, (value - barMinimum) / (barMaximum - barMinimum));
        g.setColour (warn ? warning : level);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * proportion), 4.0f);
    }
}
