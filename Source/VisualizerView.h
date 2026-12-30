#pragma once

#include "PluginProcessor.h"

#include <DetailedSpectrum.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <deque>

/** The big frequency graph. It animates itself while it is visible. */
class VisualizerView final : public juce::Component,
                             private juce::Timer
{
public:
    explicit VisualizerView (MixVisualizerProcessor&);

    void setSettings (const VisualSettings&);

    /** Moves the animation forward. Runs on a timer; tests can call it directly. */
    void advance (double seconds);

    /** What is being drawn now, in decibels before the height and tilt are added. */
    const mixdsp::DetailedSpectrum::Points& getLevels() const noexcept   { return shown; }

    void paint (juce::Graphics&) override;
    void visibilityChanged() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    using Points = mixdsp::DetailedSpectrum::Points;

    void timerCallback() override;
    Points withTiltAndDetail (const Points&) const;
    std::vector<float> groupIntoBars (const Points&) const;
    float heightOf (float decibels) const noexcept;
    juce::ColourGradient createGradient() const;
    void strokeWithGlow (juce::Graphics&, const juce::Path&) const;

    void colorMask (float scale);
    void paintGrid (juce::Graphics&) const;
    void paintCurve (juce::Graphics&) const;
    void paintMirror (juce::Graphics&) const;
    void paintRidges (juce::Graphics&) const;
    void paintBars (juce::Graphics&) const;
    void paintReadout (juce::Graphics&) const;

    MixVisualizerProcessor& mixProcessor;
    VisualSettings settings;
    mixdsp::DetailedSpectrum spectrum;
    double preparedRate = 0, lastTime = 0, lastPaintEnd = 0, paintDuration = 0;
    double secondsWithoutAudio = 0, secondsUntilRidge = 0;
    juce::uint32 lastBlockCount = 0;

    Points shown, peaks;
    std::array<float, mixdsp::DetailedSpectrum::numPoints> peakAges {};
    std::deque<Points> history;
    juce::Rectangle<float> graph;
    juce::Image mask, colored;
    int hovered = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisualizerView)
};
