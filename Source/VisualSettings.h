#pragma once

#include <juce_graphics/juce_graphics.h>

#include <array>
#include <vector>

/** How the visualizer looks. Saved with the Logic project. */
struct VisualSettings
{
    enum class Style { curve, bars, blocks, dots, mirror, ridges };
    enum class ColourMode { frequency, level };

    /** Low, middle, high and background. */
    using Colours = std::array<juce::Colour, 4>;

    struct Palette
    {
        juce::String name;
        Colours colours;
    };

    static const juce::StringArray& getStyleNames();
    static const std::vector<Palette>& getPalettes();

    bool open = false;          // showing the visualizer instead of the normal window
    bool customising = false;   // showing the controls under it
    Style style = Style::curve;
    ColourMode colourMode = ColourMode::frequency;
    Colours colours = getPalettes().front().colours;
    float line = 2.5f;          // 1 to 10
    float fill = 0.3f;          // the rest are 0 to 1, apart from lift and tilt
    float glow = 0.4f;
    float motion = 0.5f;        // 0 follows the sound at once, 1 is slow and smooth
    float detail = 0.6f;
    float lift = 14.0f;         // dB added to the whole graph, 0 to 36
    float tilt = 4.5f;          // dB per octave, 0 to 6
    bool peaks = true;
    bool grid = true;

    JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal") // an exact comparison is what we want
    bool operator== (const VisualSettings&) const = default;
    JUCE_END_IGNORE_WARNINGS_GCC_LIKE

    std::unique_ptr<juce::XmlElement> createXml() const;

    /** Missing or damaged values become the defaults. */
    static VisualSettings fromXml (const juce::XmlElement*);

    static constexpr auto xmlTag = "Visualizer";
};
