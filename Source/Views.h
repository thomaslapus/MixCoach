#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace theme
{
const juce::Colour background { 0xff14181d };
const juce::Colour panel      { 0xff1f262e };
const juce::Colour track      { 0xff2d3742 };
const juce::Colour text       { 0xfff2f5f7 };
const juce::Colour dimText    { 0xffa3b0bc };
const juce::Colour mix        { 0xff3fc1b0 };
const juce::Colour reference  { 0xffe9b44c };
const juce::Colour warning    { 0xffff6b5e };

inline juce::Font font (float size, bool bold = false)
{
    return juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain);
}

/** One decimal place, or dashes when nothing has been measured. */
juce::String format (float value);
}

/** A titled, rounded panel. */
class Panel : public juce::Component
{
public:
    explicit Panel (juce::String panelTitle) : title (std::move (panelTitle)) { setTitle (title); }

    void paint (juce::Graphics&) final;

protected:
    virtual void paintContent (juce::Graphics&, juce::Rectangle<int>) = 0;

    /** Extra text at the right of the title row. */
    virtual juce::String getNote() const   { return {}; }

private:
    juce::String title;
};

class LevelView final : public Panel
{
public:
    LevelView() : Panel ("Levels") {}
    void update (const MeterReadings&, float recentPeak, float peakLimit);

private:
    void paintContent (juce::Graphics&, juce::Rectangle<int>) override;

    MeterReadings readings;
    float peak = MeterReadings::silence, limit = 0;
};

class SpectrumView final : public Panel
{
public:
    SpectrumView() : Panel ("Tone") {}
    void update (const MeterReadings&, const MixCoachProcessor::ReferenceInfo&);

private:
    void paintContent (juce::Graphics&, juce::Rectangle<int>) override;
    juce::String getNote() const override;

    MeterReadings readings;
    MixCoachProcessor::ReferenceInfo reference;
    mixcoach::SpectrumMeter::Bands live {};
};

class StereoView final : public Panel
{
public:
    StereoView() : Panel ("Stereo") {}
    void update (const MeterReadings&);

private:
    void paintContent (juce::Graphics&, juce::Rectangle<int>) override;

    float correlation = MeterReadings::silence, width = MeterReadings::silence;
};

class TimelineView final : public Panel
{
public:
    TimelineView() : Panel ("Timeline") {}
    void update (std::vector<mixcoach::TimelineCell>, float peakLimit);

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    void paintContent (juce::Graphics&, juce::Rectangle<int>) override;
    juce::String getNote() const override;
    int getVisibleSeconds() const;

    std::vector<mixcoach::TimelineCell> cells;
    juce::Rectangle<int> graph;
    float limit = 0;
    int hovered = -1;
};

class CoachView final : public Panel
{
public:
    CoachView() : Panel ("Coach") {}
    void update (std::vector<mixcoach::Advice>, float measuredSeconds, bool hasReference);

private:
    void paintContent (juce::Graphics&, juce::Rectangle<int>) override;
    juce::String getNote() const override;

    std::vector<mixcoach::Advice> advice;
    float seconds = 0;
    bool comparing = false;
};
