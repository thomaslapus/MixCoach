#include "VisualSettings.h"

#include <cmath>

namespace
{
constexpr std::array<const char*, 4> colourNames { "low", "middle", "high", "background" };

VisualSettings::Colours coloursFrom (juce::uint32 low, juce::uint32 middle, juce::uint32 high, juce::uint32 background)
{
    return { juce::Colour (low), juce::Colour (middle), juce::Colour (high), juce::Colour (background) };
}
}

const juce::StringArray& VisualSettings::getStyleNames()
{
    static const juce::StringArray names { "Curve", "Bars", "Blocks", "Dots", "Mirror", "Ridges" };
    return names;
}

const std::vector<VisualSettings::Palette>& VisualSettings::getPalettes()
{
    static const std::vector<Palette> palettes {
        { "Aurora", coloursFrom (0xff2ee6c5, 0xff4f8dff, 0xffc15cff, 0xff0c1016) },
        { "Sunset", coloursFrom (0xffffb547, 0xffff5e62, 0xff9a5cf5, 0xff150d1a) },
        { "Fire",   coloursFrom (0xffc21807, 0xffff6a00, 0xffffe45c, 0xff100806) },
        { "Ice",    coloursFrom (0xff2f7fd1, 0xff5cd6ff, 0xfff2fbff, 0xff071019) },
        { "Neon",   coloursFrom (0xff00ff9d, 0xff00d4ff, 0xffff2bd6, 0xff08060f) },
        { "Studio", coloursFrom (0xff8fa0b0, 0xffc8d2da, 0xffffffff, 0xff14181d) },
        { "Paper",  coloursFrom (0xff1d3557, 0xff3f7fa6, 0xffd62839, 0xfff4f1ea) }
    };
    return palettes;
}

std::unique_ptr<juce::XmlElement> VisualSettings::createXml() const
{
    auto xml = std::make_unique<juce::XmlElement> (xmlTag);
    xml->setAttribute ("open", open);
    xml->setAttribute ("customising", customising);
    xml->setAttribute ("style", static_cast<int> (style));
    xml->setAttribute ("colourMode", static_cast<int> (colourMode));

    for (std::size_t i = 0; i < colours.size(); ++i)
        xml->setAttribute (colourNames[i], colours[i].toString());

    xml->setAttribute ("line", line);
    xml->setAttribute ("fill", fill);
    xml->setAttribute ("glow", glow);
    xml->setAttribute ("motion", motion);
    xml->setAttribute ("detail", detail);
    xml->setAttribute ("lift", lift);
    xml->setAttribute ("tilt", tilt);
    xml->setAttribute ("peaks", peaks);
    xml->setAttribute ("grid", grid);
    return xml;
}

VisualSettings VisualSettings::fromXml (const juce::XmlElement* xml)
{
    VisualSettings settings;

    if (xml == nullptr)
        return settings;

    const auto number = [xml] (const char* name, float fallback, float low, float high)
    {
        const auto value = static_cast<float> (xml->getDoubleAttribute (name, fallback));
        return std::isfinite (value) ? juce::jlimit (low, high, value) : fallback;
    };

    settings.open = xml->getBoolAttribute ("open", settings.open);
    settings.customising = xml->getBoolAttribute ("customising", settings.customising);
    settings.style = static_cast<Style> (juce::jlimit (0, getStyleNames().size() - 1, xml->getIntAttribute ("style")));
    settings.colourMode = static_cast<ColourMode> (juce::jlimit (0, 1, xml->getIntAttribute ("colourMode")));

    for (std::size_t i = 0; i < settings.colours.size(); ++i)
        if (xml->hasAttribute (colourNames[i]))
            settings.colours[i] = juce::Colour::fromString (xml->getStringAttribute (colourNames[i])).withAlpha (1.0f);

    settings.line = number ("line", settings.line, 1.0f, 10.0f);
    settings.fill = number ("fill", settings.fill, 0.0f, 1.0f);
    settings.glow = number ("glow", settings.glow, 0.0f, 1.0f);
    settings.motion = number ("motion", settings.motion, 0.0f, 1.0f);
    settings.detail = number ("detail", settings.detail, 0.0f, 1.0f);
    settings.lift = number ("lift", settings.lift, 0.0f, 36.0f);
    settings.tilt = number ("tilt", settings.tilt, 0.0f, 6.0f);
    settings.peaks = xml->getBoolAttribute ("peaks", settings.peaks);
    settings.grid = xml->getBoolAttribute ("grid", settings.grid);
    return settings;
}
