#include "Views.h"

#include <cmath>

using juce::Justification;
using mixdsp::SpectrumMeter;

namespace
{
float toDecibels (float power)
{
    return 10.0f * std::log10 (juce::jmax (power, 1.0e-12f));
}

juce::String timeName (int seconds)
{
    return juce::String (seconds / 60) + ":" + juce::String (seconds % 60).paddedLeft ('0', 2);
}

void drawBar (juce::Graphics& g, juce::Rectangle<int> row, const juce::String& name, const juce::String& unit,
              float value, float low, float high, bool warn, bool compact)
{
    auto labels = row.removeFromTop (compact ? 17 : 20);
    g.setFont (theme::font (13.0f));
    g.setColour (theme::dimText);
    g.drawText (name, labels, Justification::centredLeft);
    g.drawText (unit, labels.removeFromRight (36), Justification::centredRight);
    g.setColour (warn ? theme::warning : theme::text);
    g.setFont (theme::font (15.0f, true));
    g.drawText (theme::format (value), labels, Justification::centredRight);

    const auto bar = row.removeFromTop (compact ? 5 : 8).toFloat();
    g.setColour (theme::track);
    g.fillRoundedRectangle (bar, compact ? 2.0f : 3.0f);

    if (value > low)
    {
        g.setColour (warn ? theme::warning : theme::mix);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jmin (1.0f, (value - low) / (high - low))), 3.0f);
    }
}
}

juce::String theme::format (float value)
{
    return std::isfinite (value) ? juce::String (value, 1) : juce::String ("--");
}

void Panel::setCompact (bool shouldBeCompact)
{
    compact = shouldBeCompact;
    repaint();
}

void Panel::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);

    auto area = compact ? getLocalBounds().reduced (10, 6) : getLocalBounds().reduced (14, 10);
    auto header = area.removeFromTop (compact ? 16 : 20);
    g.setColour (theme::text);
    g.setFont (theme::font (compact ? 12.5f : 14.0f, true));
    g.drawText (title, header.removeFromLeft (compact ? 58 : 80), Justification::centredLeft);
    g.setColour (theme::dimText);
    g.setFont (theme::font (compact ? 11.5f : 13.0f));
    g.drawText (getNote(), header, Justification::centredRight);
    area.removeFromTop (compact ? 3 : 6);
    paintContent (g, area);
}

//==============================================================================
void LevelView::update (const MeterReadings& newReadings, float recentPeak, float peakLimit)
{
    readings = newReadings;
    peak = recentPeak;
    limit = peakLimit;
    repaint();
}

void LevelView::paintContent (juce::Graphics& g, juce::Rectangle<int> area)
{
    const auto over = readings.maximumTruePeak > limit;

    const auto drawNumber = [&g] (juce::Rectangle<int> row, const juce::String& name, const juce::String& unit,
                                  float value, const juce::String& note, bool warn)
    {
        g.setFont (theme::font (13.0f));
        g.setColour (theme::dimText);
        g.drawText (name, row.removeFromTop (16), Justification::centredLeft);
        auto notes = row.removeFromBottom (16);
        g.drawText (unit, notes, Justification::centredRight);
        g.setColour (warn ? theme::warning : theme::dimText);
        g.drawText (note, notes, Justification::centredLeft);
        g.setColour (warn ? theme::warning : theme::text);
        g.setFont (theme::font (juce::jlimit (18.0f, 44.0f, static_cast<float> (row.getHeight())), true));
        g.drawText (theme::format (value), row, Justification::centredLeft);
    };

    const auto drawBars = [&]
    {
        const auto rowHeight = area.getHeight() / 3;
        drawBar (g, area.removeFromTop (rowHeight), "Momentary", "LUFS", readings.momentary, -60, 3, false, compact);
        drawBar (g, area.removeFromTop (rowHeight), "Short-term", "LUFS", readings.shortTerm, -60, 3, false, compact);
        drawBar (g, area.removeFromTop (rowHeight), "True peak", "dBTP", peak, -60, 3, peak > limit, compact);
    };

    if (compact)
    {
        auto numbers = area.removeFromTop (60);
        drawNumber (numbers.removeFromLeft (numbers.getWidth() / 2 - 4), "Integrated", "LUFS", readings.integrated, {}, false);
        drawNumber (numbers.withTrimmedLeft (8), "Highest peak", "dBTP", readings.maximumTruePeak, over ? "Over" : "", over);
        area.removeFromTop (4);
        drawBars();
        return;
    }

    const auto unitHeight = static_cast<float> (area.getHeight()) / 100.0f;
    const auto numberHeight = juce::roundToInt (unitHeight * 27.0f);

    drawNumber (area.removeFromTop (numberHeight), "Integrated loudness", "LUFS", readings.integrated,
                "Range " + theme::format (readings.range) + " LU", false);
    area.removeFromTop (juce::roundToInt (unitHeight * 3.0f));
    drawNumber (area.removeFromTop (numberHeight), "Highest true peak", "dBTP", readings.maximumTruePeak,
                over ? "Over by " + juce::String (readings.maximumTruePeak - limit, 1) + " dB"
                     : std::isfinite (readings.maximumTruePeak) ? juce::String ("Within limit") : juce::String(),
                over);
    area.removeFromTop (juce::roundToInt (unitHeight * 4.0f));

    drawBars();
}

//==============================================================================
void SpectrumView::update (const MeterReadings& newReadings, const MixVisualizerProcessor::ReferenceInfo& newReference)
{
    readings = newReadings;
    reference = newReference;

    for (std::size_t i = 0; i < live.size(); ++i)
        live[i] = juce::jmax (readings.spectrum[i], live[i] * 0.85f);

    repaint();
}

juce::String SpectrumView::getNote() const
{
    using Status = MixVisualizerProcessor::ReferenceStatus;

    switch (reference.status)
    {
        case Status::loading:   return "Loading " + reference.name + "...";
        case Status::failed:    return reference.error;
        case Status::ready:     return "Reference: " + reference.name;
        case Status::none:      break;
    }

    return compact ? "No reference loaded" : "Drop a song here to compare it with your mix";
}

void SpectrumView::paintContent (juce::Graphics& g, juce::Rectangle<int> area)
{
    constexpr float low = -75.0f, high = -5.0f, differenceRange = 12.0f;
    const auto hasReference = reference.track != nullptr;
    const auto hasMix = std::isfinite (readings.integrated);

    auto legend = area.removeFromTop (compact ? 0 : 18);
    const auto drawKey = [&] (const juce::String& name, juce::Colour colour, bool dashed)
    {
        auto line = legend.removeFromLeft (22).toFloat().withSizeKeepingCentre (18.0f, 2.0f);
        g.setColour (colour);
        if (dashed)
        {
            g.fillRect (line.removeFromLeft (7.0f));
            g.fillRect (line.removeFromRight (7.0f));
        }
        else
        {
            g.fillRect (line);
        }
        g.setColour (theme::dimText);
        g.setFont (theme::font (12.0f));
        g.drawText (name, legend.removeFromLeft (dashed ? 160 : 92), Justification::centredLeft);
    };

    if (! compact)
        drawKey ("Mix average", theme::mix, false);
    if (hasReference && ! compact)
        drawKey ("Reference, loudness matched", theme::reference, true);

    auto axis = area.removeFromBottom (compact ? 0 : 16);
    auto differenceArea = hasReference && ! compact ? area.removeFromBottom (area.getHeight() / 3) : juce::Rectangle<int>();
    const auto plot = area.reduced (0, 4).toFloat();

    const auto bandWidth = plot.getWidth() / static_cast<float> (SpectrumMeter::numBands);
    const auto xFor = [&] (std::size_t band) { return plot.getX() + (static_cast<float> (band) + 0.5f) * bandWidth; };
    const auto yFor = [&] (float decibels) { return juce::jmap (juce::jlimit (low, high, decibels), low, high, plot.getBottom(), plot.getY()); };

    g.setFont (theme::font (12.0f));
    for (const auto& [band, name] : { std::pair<std::size_t, const char*> { 4, "50" }, { 7, "100" }, { 10, "200" }, { 14, "500" },
                                      { 17, "1k" }, { 20, "2k" }, { 24, "5k" }, { 27, "10k" }, { 30, "20k" } })
    {
        g.setColour (theme::track);
        g.drawVerticalLine (juce::roundToInt (xFor (band)), plot.getY(), static_cast<float> (axis.getY()));
        if (compact)
            continue;
        g.setColour (theme::dimText);
        g.drawText (name, juce::Rectangle<float> (xFor (band) - 20.0f, static_cast<float> (axis.getY()), 40.0f, 16.0f), Justification::centred);
    }

    g.setColour (theme::mix.withAlpha (0.22f));
    for (std::size_t i = 0; i < live.size(); ++i)
        if (const auto top = yFor (toDecibels (live[i])); top < plot.getBottom())
            g.fillRect (juce::Rectangle<float> (xFor (i) - bandWidth * 0.4f, top, bandWidth * 0.8f, plot.getBottom() - top));

    const auto pathFor = [&] (const SpectrumMeter::Bands& bands, float offset)
    {
        juce::Path path;
        for (std::size_t i = 0; i < bands.size(); ++i)
        {
            const juce::Point<float> point (xFor (i), yFor (toDecibels (bands[i]) + offset));
            i == 0 ? path.startNewSubPath (point) : path.lineTo (point);
        }
        return path;
    };

    const juce::PathStrokeType stroke (2.0f, juce::PathStrokeType::curved);

    if (hasReference)
    {
        const auto offset = hasMix ? readings.integrated - static_cast<float> (reference.track->profile.integrated) : 0.0f;
        juce::Path dashed;
        const float dashes[] { 6.0f, 4.0f };
        stroke.createDashedStroke (dashed, pathFor (reference.track->profile.bands, offset), dashes, 2);
        g.setColour (theme::reference);
        g.fillPath (dashed);
    }

    if (hasMix)
    {
        g.setColour (theme::mix);
        g.strokePath (pathFor (readings.averageSpectrum, 0.0f), stroke);
    }

    if (! hasReference || compact)
        return;

    g.setColour (theme::dimText);
    g.setFont (theme::font (12.0f));
    g.drawText ("Difference (dB)", differenceArea.removeFromTop (16), Justification::centredLeft);
    const auto strip = differenceArea.reduced (0, 2).toFloat();
    const auto zero = strip.getCentreY();
    g.setColour (theme::track);
    g.fillRect (strip.withY (zero).withHeight (1.0f));

    if (! hasMix)
        return;

    const auto difference = mixdsp::compareTone (readings.getProfile(), reference.track->profile);

    for (std::size_t i = 0; i < difference.size(); ++i)
    {
        // Nothing useful can be said about bands that are silent in both songs.
        if (toDecibels (readings.averageSpectrum[i]) < low && toDecibels (reference.track->profile.bands[i]) < low)
            continue;

        const auto height = juce::jlimit (-1.0f, 1.0f, difference[i] / differenceRange) * strip.getHeight() * 0.5f;
        g.setColour (std::abs (difference[i]) >= 2.5f ? theme::warning : theme::dimText.withAlpha (0.6f));
        g.fillRect (juce::Rectangle<float> (xFor (i) - bandWidth * 0.35f, juce::jmin (zero, zero - height),
                                            bandWidth * 0.7f, juce::jmax (1.0f, std::abs (height))));
    }
}

//==============================================================================
void StereoView::update (const MeterReadings& readings)
{
    correlation = readings.correlation;
    width = readings.width;
    repaint();
}

void StereoView::paintContent (juce::Graphics& g, juce::Rectangle<int> area)
{
    const auto draw = [&g, this] (juce::Rectangle<int> row, const juce::String& name, const juce::String& value,
                            float position, const juce::StringArray& labels, bool warn, bool fromCentre)
    {
        g.setFont (theme::font (13.0f));
        g.setColour (theme::dimText);
        auto line = row.removeFromTop (18);
        g.drawText (name, line, Justification::centredLeft);
        g.setColour (warn ? theme::warning : theme::text);
        g.setFont (theme::font (compact ? 15.0f : 28.0f, true));
        g.drawText (value, compact ? line : row.removeFromTop (34), compact ? Justification::centredRight : Justification::centredLeft);
        row.removeFromTop (6);

        const auto bar = row.removeFromTop (compact ? 5 : 8).toFloat();
        g.setColour (theme::track);
        g.fillRoundedRectangle (bar, 3.0f);

        if (position >= 0)
        {
            const auto x = bar.getX() + bar.getWidth() * position;
            const auto origin = fromCentre ? bar.getCentreX() : bar.getX();
            g.setColour (warn ? theme::warning : theme::mix);
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (x, origin), bar.getY(), juce::jmax (x, origin), bar.getBottom()));
            g.fillRect (juce::Rectangle<float> (x - 1.5f, bar.getY() - 3.0f, 3.0f, bar.getHeight() + 6.0f));
        }

        if (compact)
            return;

        row.removeFromTop (5);
        const auto scale = row.removeFromTop (16);
        g.setColour (theme::dimText);
        g.setFont (theme::font (12.0f));
        g.drawText (labels[0], scale, Justification::centredLeft);
        g.drawText (labels[1], scale, Justification::centred);
        g.drawText (labels[2], scale, Justification::centredRight);
    };

    const auto active = std::isfinite (correlation);
    const auto first = compact ? area.removeFromLeft (area.getWidth() / 2 - 8) : area.removeFromTop (area.getHeight() / 2);
    if (compact)
        area.removeFromLeft (16);

    draw (first, "Correlation", active ? juce::String (correlation, 2) : juce::String ("--"),
          active ? (correlation + 1.0f) * 0.5f : -1.0f, { "-1", "0", "+1" }, active && correlation < -0.1f, true);
    draw (area, "Width", active ? juce::String (juce::roundToInt (width * 100.0f)) + "%" : juce::String ("--"),
          active ? width : -1.0f, { "Mono", "", "Out of phase" }, false, false);
}

//==============================================================================
void TimelineView::update (std::vector<mixdsp::TimelineCell> newCells, float peakLimit)
{
    cells = std::move (newCells);
    limit = peakLimit;
    repaint();
}

int TimelineView::getVisibleSeconds() const
{
    return juce::jmax (30, static_cast<int> (cells.size()));
}

void TimelineView::mouseMove (const juce::MouseEvent& event)
{
    hovered = graph.contains (event.getPosition())
                ? (event.x - graph.getX()) * getVisibleSeconds() / juce::jmax (1, graph.getWidth())
                : -1;
    repaint();
}

void TimelineView::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

juce::String TimelineView::getNote() const
{
    if (hovered < 0 || hovered >= static_cast<int> (cells.size()) || cells[static_cast<std::size_t> (hovered)].isEmpty())
        return cells.empty() ? compact ? "Play to fill this in" : "Play your song to fill this in" : compact ? "Loudness" : "Short-term loudness. Point at it for details";

    const auto& cell = cells[static_cast<std::size_t> (hovered)];
    if (compact)
        return (cell.bar > 0 ? "Bar " + juce::String (cell.bar) : timeName (hovered))
             + ": " + theme::format (cell.loudness) + " LUFS, " + theme::format (cell.truePeak) + " dBTP";

    return (cell.bar > 0 ? "Bar " + juce::String (cell.bar) + ", " : juce::String()) + timeName (hovered)
         + ":  " + theme::format (cell.loudness) + " LUFS,  " + theme::format (cell.truePeak)
         + " dBTP,  correlation " + juce::String (cell.correlation, 2);
}

void TimelineView::paintContent (juce::Graphics& g, juce::Rectangle<int> area)
{
    constexpr float low = -40.0f, high = 0.0f;
    auto key = area.removeFromRight (compact ? 0 : 92);
    auto axis = area.removeFromBottom (compact ? 0 : 16);
    auto monoRow = area.removeFromBottom (8);
    auto peakRow = area.removeFromTop (8);
    graph = area;

    g.setFont (theme::font (12.0f));
    if (! compact)
    {
        g.setColour (theme::warning);
        g.drawText ("Peak over limit", key.withHeight (14).translated (0, -3), Justification::centredRight);
        g.setColour (theme::reference);
        g.drawText ("Mono problem", key.withTop (monoRow.getY() - 3).withHeight (14), Justification::centredRight);
    }

    g.setColour (theme::track);
    g.fillRect (graph.withHeight (1));
    g.fillRect (graph.withTop (graph.getBottom() - 1));

    const auto step = static_cast<float> (graph.getWidth()) / static_cast<float> (getVisibleSeconds());
    auto nextLabel = graph.getX();

    for (int i = 0; i < static_cast<int> (cells.size()); ++i)
    {
        const auto& cell = cells[static_cast<std::size_t> (i)];
        const auto x = static_cast<float> (graph.getX()) + static_cast<float> (i) * step;

        if (! compact && juce::roundToInt (x) >= nextLabel && ! cell.isEmpty() && x + 50.0f < static_cast<float> (graph.getRight()))
        {
            g.setColour (theme::dimText);
            g.drawText (cell.bar > 0 ? "Bar " + juce::String (cell.bar) : timeName (i),
                        juce::roundToInt (x), axis.getY(), 60, 16, Justification::centredLeft);
            nextLabel = juce::roundToInt (x) + 90;
        }

        if (cell.isEmpty())
            continue;

        const auto barWidth = juce::jmax (1.0f, step - (step > 3.0f ? 1.0f : 0.0f));
        const auto height = juce::jlimit (0.0f, 1.0f, (cell.loudness - low) / (high - low)) * static_cast<float> (graph.getHeight());
        g.setColour (i == hovered ? theme::text : theme::mix.withAlpha (0.75f));
        g.fillRect (juce::Rectangle<float> (x, static_cast<float> (graph.getBottom()) - height, barWidth, height));

        const auto mark = [&] (juce::Rectangle<int> row, juce::Colour colour)
        {
            g.setColour (colour);
            g.fillRect (juce::Rectangle<float> (x, static_cast<float> (row.getY() + 1), juce::jmax (2.0f, barWidth), 5.0f));
        };

        if (cell.truePeak > limit)
            mark (peakRow, theme::warning);

        if (cell.correlation < -0.1f)
            mark (monoRow, theme::reference);
    }
}

//==============================================================================
void CoachView::update (std::vector<mixdsp::Advice> newAdvice, float measuredSeconds, bool hasReference)
{
    advice = std::move (newAdvice);
    seconds = measuredSeconds;
    comparing = hasReference;
    repaint();
}

juce::String CoachView::getNote() const
{
    const auto hidden = static_cast<int> (advice.size()) - 3;
    return hidden > 0 ? "Top 3 of " + juce::String (advice.size()) : juce::String();
}

juce::String CoachView::getTooltip()
{
    const auto position = getMouseXYRelative();

    if (! compact || ! rows.contains (position))
        return {};

    const auto index = static_cast<std::size_t> ((position.y - rows.getY()) * 3 / rows.getHeight());
    return index < advice.size() ? juce::String (advice[index].title + ". " + advice[index].detail) : juce::String();
}

void CoachView::paintContent (juce::Graphics& g, juce::Rectangle<int> area)
{
    rows = area;

    if (advice.empty())
    {
        const auto listening = seconds < static_cast<float> (mixdsp::Coach::minimumSeconds);
        g.setColour (listening ? theme::dimText : theme::text);
        g.setFont (theme::font (compact ? 13.0f : 15.0f));
        g.drawFittedText (listening ? juce::String ("Play at least 10 seconds of your mix to get advice. The whole song is best.")
                                    : comparing ? juce::String ("Nothing stands out. Levels, mono and tone are all within range.")
                                                : juce::String ("Nothing stands out so far. Load a reference song to check the tone as well."),
                          area, Justification::centredLeft, compact ? 5 : 2);
        return;
    }

    const auto rowHeight = area.getHeight() / 3;

    for (std::size_t i = 0; i < juce::jmin<std::size_t> (3, advice.size()); ++i)
    {
        auto row = area.removeFromTop (rowHeight);
        const auto badge = compact ? row.removeFromLeft (25).withSizeKeepingCentre (18, 18).translated (-3, 0)
                                   : row.removeFromLeft (32).withSizeKeepingCentre (22, 22).translated (-5, 0);
        g.setColour (theme::track);
        g.fillEllipse (badge.toFloat());
        g.setColour (theme::text);
        g.setFont (theme::font (13.0f, true));
        g.drawText (juce::String (i + 1), badge, Justification::centred);

        if (compact)
        {
            const auto hasRoom = rowHeight >= 52;
            auto title = hasRoom ? row.removeFromTop (juce::jmax (18, rowHeight * 3 / 10)) : row;
            g.setFont (theme::font (13.0f, true));
            g.drawFittedText (advice[i].title, title, hasRoom ? Justification::bottomLeft : Justification::centredLeft, hasRoom && rowHeight < 110 ? 1 : 2, 0.8f);

            if (hasRoom)
            {
                g.setColour (theme::dimText);
                g.setFont (theme::font (11.5f));
                g.drawFittedText (advice[i].detail, row, Justification::topLeft, juce::jmax (2, row.getHeight() / 13), 0.85f);
            }
            continue;
        }

        auto lines = row.withSizeKeepingCentre (row.getWidth(), 38);
        g.setFont (theme::font (15.0f, true));
        g.drawText (advice[i].title, lines.removeFromTop (20), Justification::centredLeft);
        g.setColour (theme::dimText);
        g.setFont (theme::font (13.0f));
        g.drawFittedText (advice[i].detail, lines, Justification::centredLeft, 1, 0.8f);
    }
}
