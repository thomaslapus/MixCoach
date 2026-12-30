#include "VisualizerView.h"
#include "Views.h"

#include <cmath>

using mixdsp::DetailedSpectrum;
using juce::Justification;

namespace
{
constexpr float lowest = -84.0f, highest = 0.0f;
constexpr int numPoints = DetailedSpectrum::numPoints;
constexpr std::size_t numRidges = 28;

std::size_t at (int index) noexcept   { return static_cast<std::size_t> (index); }

double octavesFrom1k (int point)
{
    return std::log2 (DetailedSpectrum::frequencyAt (point / (numPoints - 1.0)) / 1000.0);
}

juce::String noteName (double frequency)
{
    // Logic calls middle C C3.
    const auto note = juce::roundToInt (69.0 + 12.0 * std::log2 (frequency / 440.0));
    return juce::MidiMessage::getMidiNoteName (note, true, true, 3);
}

/** Shapes are drawn into a mask, where white is solid and black is clear. */
juce::Colour opacity (float amount)   { return juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, amount)); }

/** A smooth line through the points, which are heights from 0 to 1. */
juce::Path createCurve (const std::vector<float>& heights, juce::Rectangle<float> area)
{
    juce::Path path;
    const auto step = area.getWidth() / static_cast<float> (heights.size() - 1);
    const auto pointAt = [&] (std::size_t i)
    {
        return juce::Point<float> (area.getX() + static_cast<float> (i) * step, area.getBottom() - heights[i] * area.getHeight());
    };

    path.startNewSubPath (pointAt (0));

    for (std::size_t i = 1; i + 1 < heights.size(); ++i)
        path.quadraticTo (pointAt (i), (pointAt (i) + pointAt (i + 1)) * 0.5f);

    path.lineTo (pointAt (heights.size() - 1));
    return path;
}

juce::Path closeAlong (juce::Path path, juce::Rectangle<float> area, float y)
{
    path.lineTo (area.getRight(), y);
    path.lineTo (area.getX(), y);
    path.closeSubPath();
    return path;
}
}

VisualizerView::VisualizerView (MixVisualizerProcessor& processorToShow) : mixProcessor (processorToShow)
{
    setTitle ("Frequency graph");
    setOpaque (true);
    shown.fill (DetailedSpectrum::silence);
    peaks.fill (DetailedSpectrum::silence);
}

void VisualizerView::setSettings (const VisualSettings& newSettings)
{
    if (settings == newSettings)
        return;

    if (settings.style != newSettings.style)
        history.clear();

    settings = newSettings;
    repaint();
}

void VisualizerView::visibilityChanged()
{
    lastTime = juce::Time::getMillisecondCounterHiRes();

    if (isVisible())
        startTimerHz (60);
    else
        stopTimer();
}

void VisualizerView::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();

    // The host's own window shares this thread, so rest for at least as long as drawing takes.
    if (now - lastPaintEnd < paintDuration)
        return;

    advance (juce::jmin (0.1, (now - std::exchange (lastTime, now)) / 1000.0));
}

void VisualizerView::advance (double seconds)
{
    if (const auto rate = mixProcessor.getSampleRate(); rate > 0 && ! juce::approximatelyEqual (rate, preparedRate))
    {
        preparedRate = rate;
        spectrum.prepare (rate);
    }

    const auto blockCount = mixProcessor.getBlockCount();
    secondsWithoutAudio = blockCount == lastBlockCount ? secondsWithoutAudio + seconds : 0;
    lastBlockCount = blockCount;

    // Some hosts stop sending audio when playback stops. Let the graph fall then.
    Points silent;
    silent.fill (DetailedSpectrum::silence);
    const auto& latest = secondsWithoutAudio > 0.25 || preparedRate <= 0 ? silent : spectrum.measure (mixProcessor.getFeed());

    const auto moveBy = [seconds] (double time) { return static_cast<float> (1.0 - std::exp (-seconds / time)); };
    const auto smooth = static_cast<double> (settings.motion);
    const auto rise = moveBy (0.004 + 0.12 * smooth * smooth);
    const auto fall = moveBy (0.03 + 0.7 * smooth * smooth);
    const auto elapsed = static_cast<float> (seconds);

    for (std::size_t i = 0; i < shown.size(); ++i)
    {
        shown[i] += (latest[i] - shown[i]) * (latest[i] > shown[i] ? rise : fall);

        if (shown[i] >= peaks[i])
        {
            peaks[i] = shown[i];
            peakAges[i] = 0;
        }
        else if ((peakAges[i] += elapsed) > 1.0f)
        {
            peaks[i] = juce::jmax (shown[i], peaks[i] - 18.0f * elapsed);
        }
    }

    if (settings.style == VisualSettings::Style::ridges && (secondsUntilRidge -= seconds) <= 0)
    {
        secondsUntilRidge = 0.07;
        history.push_front (withTiltAndDetail (shown));

        if (history.size() > numRidges)
            history.pop_back();
    }

    repaint();
}

VisualizerView::Points VisualizerView::withTiltAndDetail (const Points& levels) const
{
    auto result = levels;

    for (int i = 0; i < numPoints; ++i)
        result[at (i)] += settings.lift + settings.tilt * static_cast<float> (octavesFrom1k (i));

    // Two running averages in a row give a soft, natural-looking blur.
    const auto radius = juce::roundToInt ((1.0f - settings.detail) * 10.0f);

    for (int pass = 0; pass < 2 && radius > 0; ++pass)
    {
        const auto source = result;

        for (int i = 0; i < numPoints; ++i)
        {
            float sum = 0;
            for (int j = i - radius; j <= i + radius; ++j)
                sum += juce::jmax (lowest - 10.0f, source[at (juce::jlimit (0, numPoints - 1, j))]);
            result[at (i)] = sum / static_cast<float> (2 * radius + 1);
        }
    }

    return result;
}

std::vector<float> VisualizerView::groupIntoBars (const Points& levels) const
{
    // Detail sets the number of bars, so leave the levels sharp.
    const auto numBars = 16 + juce::roundToInt (settings.detail * 80.0f);
    std::vector<float> heights (at (numBars));

    for (int bar = 0; bar < numBars; ++bar)
    {
        auto level = DetailedSpectrum::silence;
        for (int i = bar * numPoints / numBars; i < (bar + 1) * numPoints / numBars; ++i)
            level = juce::jmax (level, levels[at (i)] + settings.lift + settings.tilt * static_cast<float> (octavesFrom1k (i)));
        heights[at (bar)] = heightOf (level);
    }

    return heights;
}

float VisualizerView::heightOf (float decibels) const noexcept
{
    return juce::jlimit (0.0f, 1.0f, (decibels - lowest) / (highest - lowest));
}

juce::ColourGradient VisualizerView::createGradient() const
{
    const auto byLevel = settings.colourMode == VisualSettings::ColourMode::level;
    const auto mirrored = settings.style == VisualSettings::Style::mirror;
    const auto low = settings.colours[0], middle = settings.colours[1], high = settings.colours[2];

    juce::ColourGradient gradient;

    if (byLevel && mirrored)
    {
        gradient = juce::ColourGradient::vertical (high, graph.getY(), high, graph.getBottom());
        gradient.addColour (0.25, middle);
        gradient.addColour (0.5, low);
        gradient.addColour (0.75, middle);
    }
    else
    {
        // Music rarely reaches the very top, so put the high colour a little below it.
        gradient = byLevel ? juce::ColourGradient::vertical (low, graph.getBottom(), high, graph.getY() + graph.getHeight() * 0.15f)
                           : juce::ColourGradient::horizontal (low, graph.getX(), high, graph.getRight());
        gradient.addColour (0.5, middle);
    }

    return gradient;
}

void VisualizerView::strokeWithGlow (juce::Graphics& g, const juce::Path& line) const
{
    if (settings.glow > 0)
    {
        g.setColour (opacity (settings.glow * 0.16f));
        for (const auto extra : { 5.0f, 12.0f, 24.0f })
            g.strokePath (line, juce::PathStrokeType (settings.line + extra, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour (opacity (1.0f));
    g.strokePath (line, juce::PathStrokeType (settings.line, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void VisualizerView::paint (juce::Graphics& g)
{
    using Style = VisualSettings::Style;

    const auto start = juce::Time::getMillisecondCounterHiRes();
    const juce::ScopeGuard measureTime { [this, start]
    {
        lastPaintEnd = juce::Time::getMillisecondCounterHiRes();
        paintDuration = lastPaintEnd - start;
    } };

    g.fillAll (settings.colours[3]);
    graph = getLocalBounds().toFloat().withTrimmedTop (44).withTrimmedBottom (settings.grid ? 26.0f : 8.0f).reduced (10, 0);

    if (graph.getWidth() < 10 || graph.getHeight() < 10)
        return;

    if (settings.grid)
        paintGrid (g);

    // Drawing big gradients takes far too long for an animation, and the glow alone would
    // need several. So draw every shape into a mask, then color it here, pixel by pixel.
    const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto area = getLocalBounds().withBottom (juce::roundToInt (graph.getBottom()) + 1);
    const auto width = juce::roundToInt (static_cast<float> (area.getWidth()) * scale);
    const auto height = juce::roundToInt (static_cast<float> (area.getHeight()) * scale);

    if (mask.getWidth() != width || mask.getHeight() != height)
    {
        mask = juce::Image (juce::Image::SingleChannel, width, height, true, juce::SoftwareImageType());
        colored = juce::Image (juce::Image::ARGB, width, height, false, juce::SoftwareImageType());
    }
    else
        mask.clear (mask.getBounds());

    {
        juce::Graphics shapes (mask);
        shapes.addTransform (juce::AffineTransform::scale (scale));

        switch (settings.style)
        {
            case Style::curve:    paintCurve (shapes); break;
            case Style::mirror:   paintMirror (shapes); break;
            case Style::ridges:   paintRidges (shapes); break;
            case Style::bars:
            case Style::blocks:
            case Style::dots:     paintBars (shapes); break;
        }
    }

    colorMask (scale);
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality); // it is already the right size
    g.setOpacity (1.0f); // the grid leaves a faint color behind, which would fade the image
    g.drawImage (colored, area.toFloat());

    paintReadout (g);
}

void VisualizerView::colorMask (float scale)
{
    const auto byLevel = settings.colourMode == VisualSettings::ColourMode::level;
    const auto gradient = createGradient();
    const auto start = byLevel ? gradient.point1.y : gradient.point1.x;
    const auto length = (byLevel ? gradient.point2.y : gradient.point2.x) - start;
    std::vector<juce::PixelARGB> table (at (byLevel ? mask.getHeight() : mask.getWidth()));

    for (std::size_t i = 0; i < table.size(); ++i)
    {
        const auto position = ((static_cast<float> (i) + 0.5f) / scale - start) / length;
        table[i] = gradient.getColourAtPosition (static_cast<double> (juce::jlimit (0.0f, 1.0f, position))).getPixelARGB();
    }

    const juce::Image::BitmapData source (mask, juce::Image::BitmapData::readOnly);
    const juce::Image::BitmapData target (colored, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < source.height; ++y)
    {
        const auto* amounts = source.getLinePointer (y);
        auto* pixels = reinterpret_cast<juce::uint32*> (target.getLinePointer (y));

        for (int x = 0; x < source.width; ++x)
        {
            // Scale two color channels at a time.
            const auto colour = table[at (byLevel ? y : x)].getNativeARGB();
            const auto amount = static_cast<juce::uint32> (amounts[x]) + (amounts[x] >> 7);
            pixels[x] = (((colour & 0x00ff00ff) * amount >> 8) & 0x00ff00ff)
                      | (((colour >> 8) & 0x00ff00ff) * amount & 0xff00ff00);
        }
    }
}

void VisualizerView::paintGrid (juce::Graphics& g) const
{
    const auto ink = settings.colours[3].contrasting (1.0f);
    g.setFont (theme::font (12.0f));

    for (const auto& [frequency, name] : { std::pair<double, const char*> { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" },
                                           { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" } })
    {
        const auto x = graph.getX() + graph.getWidth() * static_cast<float> (std::log10 (frequency / 20.0) / 3.0);
        g.setColour (ink.withAlpha (0.1f));
        g.fillRect (juce::Rectangle<float> (x, graph.getY(), 1.0f, graph.getHeight()));
        g.setColour (ink.withAlpha (0.6f));
        g.drawText (name, juce::Rectangle<float> (x - 24.0f, graph.getBottom() + 5.0f, 48.0f, 16.0f), Justification::centred);
    }

    g.setColour (ink.withAlpha (0.07f));
    const auto lines = settings.style == VisualSettings::Style::ridges ? 0 : 7;
    for (int i = 1; i < lines; ++i)
        g.fillRect (graph.withY (graph.getY() + graph.getHeight() * static_cast<float> (i) / 7.0f).withHeight (1.0f));
}

void VisualizerView::paintCurve (juce::Graphics& g) const
{
    const auto heightsFor = [this] (const Points& levels)
    {
        std::vector<float> heights;
        for (const auto level : withTiltAndDetail (levels))
            heights.push_back (heightOf (level));
        return heights;
    };

    const auto line = createCurve (heightsFor (shown), graph);

    if (settings.fill > 0)
    {
        g.setColour (opacity (settings.fill));
        g.fillPath (closeAlong (line, graph, graph.getBottom()));
    }

    if (settings.peaks)
    {
        g.setColour (opacity (0.5f));
        g.strokePath (createCurve (heightsFor (peaks), graph), juce::PathStrokeType (1.0f));
    }

    strokeWithGlow (g, line);
}

void VisualizerView::paintMirror (juce::Graphics& g) const
{
    std::vector<float> heights;
    for (const auto level : withTiltAndDetail (shown))
        heights.push_back (heightOf (level));

    const auto half = graph.withHeight (graph.getHeight() * 0.5f);
    const auto upper = createCurve (heights, half);
    auto lower = upper;
    lower.applyTransform (juce::AffineTransform::verticalFlip (half.getBottom() * 2.0f));

    if (settings.fill > 0)
    {
        g.setColour (opacity (settings.fill));
        g.fillPath (closeAlong (upper, half, half.getBottom()));
        g.fillPath (closeAlong (lower, half, half.getBottom()));
    }

    strokeWithGlow (g, upper);
    strokeWithGlow (g, lower);
}

void VisualizerView::paintRidges (juce::Graphics& g) const
{
    // Work from the front to the back, keeping track of the highest line so far. Only
    // what rises above it can be seen, so nothing has to be drawn and then covered up.
    const auto spacing = graph.getHeight() * 0.55f / static_cast<float> (numRidges);
    const auto numColumns = juce::jmax (2, juce::roundToInt (graph.getWidth() / 3.0f));
    std::vector<float> skyline (at (numColumns), graph.getBottom());

    for (std::size_t i = 0; i < history.size(); ++i)
    {
        const auto depth = static_cast<float> (i) / static_cast<float> (numRidges);
        const auto area = graph.withHeight (graph.getHeight() * 0.45f)
                               .withBottomY (graph.getBottom() - static_cast<float> (i) * spacing)
                               .reduced (graph.getWidth() * 0.12f * depth, 0);
        juce::Path line;
        std::vector<juce::Point<float>> top, bottom;
        auto drawing = false;

        for (int column = 0; column < numColumns; ++column)
        {
            const auto x = graph.getX() + graph.getWidth() * static_cast<float> (column) / static_cast<float> (numColumns - 1);
            const auto position = (x - area.getX()) / area.getWidth() * static_cast<float> (numPoints - 1);

            if (position < 0 || position > static_cast<float> (numPoints - 1))
            {
                drawing = false;
                continue;
            }

            const auto point = juce::jmin (static_cast<int> (position), numPoints - 2);
            const auto level = juce::jmap (position - static_cast<float> (point), history[i][at (point)], history[i][at (point + 1)]);
            const auto y = area.getBottom() - heightOf (level) * area.getHeight();
            auto& highestSoFar = skyline[at (column)];
            const auto visible = y < highestSoFar;

            if (visible && drawing)
                line.lineTo (x, y);
            else if (visible)
                line.startNewSubPath (x, y);

            drawing = visible;
            top.push_back ({ x, juce::jmin (y, highestSoFar) });
            bottom.push_back ({ x, highestSoFar });
            highestSoFar = juce::jmin (y, highestSoFar);
        }

        if (settings.fill > 0 && top.size() > 1)
        {
            juce::Path shape;
            shape.startNewSubPath (top.front());
            for (const auto& corner : top)
                shape.lineTo (corner);
            for (auto corner = bottom.rbegin(); corner != bottom.rend(); ++corner)
                shape.lineTo (*corner);
            shape.closeSubPath();
            g.setColour (opacity (settings.fill * (1.0f - depth) * 0.6f));
            g.fillPath (shape);
        }

        if (i == 0)
        {
            strokeWithGlow (g, line);
        }
        else
        {
            g.setColour (opacity (1.0f - 0.85f * depth));
            g.strokePath (line, juce::PathStrokeType (juce::jmax (0.75f, settings.line * 0.6f * (1.0f - 0.5f * depth))));
        }
    }
}

void VisualizerView::paintBars (juce::Graphics& g) const
{
    using Style = VisualSettings::Style;

    const auto heights = groupIntoBars (shown);
    const auto step = graph.getWidth() / static_cast<float> (heights.size());
    const auto width = juce::jmax (1.0f, step * juce::jmap (settings.line, 1.0f, 10.0f, 0.5f, 0.95f)); // line sets how thick the bars are
    const auto xFor = [&] (std::size_t bar) { return graph.getX() + (static_cast<float> (bar) + 0.5f) * step - width * 0.5f; };
    const auto boxFor = [&] (std::size_t bar, float top, float height) { return juce::Rectangle<float> (xFor (bar), top, width, height); };
    const auto topFor = [&] (float height) { return graph.getBottom() - height * graph.getHeight(); };

    juce::RectangleList<float> body, caps, glow;
    juce::Path dots;
    constexpr float blockStep = 9.0f, blockHeight = 6.5f;

    for (std::size_t bar = 0; bar < heights.size(); ++bar)
    {
        const auto top = topFor (heights[bar]);

        if (heights[bar] <= 0)
            continue;

        if (settings.glow > 0)
            glow.addWithoutMerging (boxFor (bar, top, graph.getBottom() - top).expanded (juce::jmax (3.0f, step * 0.5f), 6.0f));

        if (settings.style == Style::bars)
        {
            body.addWithoutMerging (boxFor (bar, top, graph.getBottom() - top));
            caps.addWithoutMerging (boxFor (bar, top, 3.0f));
        }
        else if (settings.style == Style::blocks)
        {
            for (auto y = graph.getBottom() - blockHeight; y + blockHeight > top; y -= blockStep)
                body.addWithoutMerging (boxFor (bar, y, blockHeight));
        }
        else
        {
            const auto size = juce::jmax (2.0f, juce::jmin (step, 16.0f) * juce::jmap (settings.line, 1.0f, 10.0f, 0.3f, 1.0f));
            const auto centre = xFor (bar) + width * 0.5f;
            dots.addEllipse (juce::Rectangle<float> (size, size).withCentre ({ centre, top }));
            body.addWithoutMerging ({ centre - 0.75f, top, 1.5f, graph.getBottom() - top });
        }
    }

    if (! glow.isEmpty())
    {
        g.setColour (opacity (settings.glow * 0.14f));
        g.fillRectList (glow);
    }

    // Blocks and bars need some body to look right, so fill never makes them vanish.
    const auto least = settings.style == Style::blocks ? 0.5f : settings.style == Style::bars ? 0.25f : 0.0f;
    g.setColour (opacity (least + (1.0f - least) * settings.fill));
    g.fillRectList (body);
    g.setColour (opacity (1.0f));
    g.fillRectList (caps);
    g.fillPath (dots);

    if (settings.peaks)
    {
        juce::RectangleList<float> marks;
        const auto held = groupIntoBars (peaks);

        for (std::size_t bar = 0; bar < held.size(); ++bar)
            if (held[bar] > 0)
                marks.addWithoutMerging (boxFor (bar, topFor (held[bar]) - 3.0f, 2.0f));

        g.setColour (opacity (0.8f));
        g.fillRectList (marks);
    }
}

void VisualizerView::mouseMove (const juce::MouseEvent& event)
{
    hovered = event.x;
    repaint();
}

void VisualizerView::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void VisualizerView::paintReadout (juce::Graphics& g) const
{
    const auto x = static_cast<float> (hovered);

    if (hovered < 0 || x < graph.getX() || x > graph.getRight())
        return;

    const auto position = (x - graph.getX()) / graph.getWidth();
    const auto frequency = DetailedSpectrum::frequencyAt (static_cast<double> (position));
    const auto level = shown[at (juce::roundToInt (position * static_cast<float> (numPoints - 1)))];
    const auto ink = settings.colours[3].contrasting (1.0f);

    g.setColour (ink.withAlpha (0.4f));
    g.fillRect (juce::Rectangle<float> (x, graph.getY(), 1.0f, graph.getHeight()));
    g.setColour (ink);
    g.setFont (theme::font (14.0f, true));
    g.drawText ((frequency < 1000 ? juce::String (juce::roundToInt (frequency)) + " Hz" : juce::String (frequency / 1000.0, 2) + " kHz")
                    + "   " + noteName (frequency)
                    + "   " + (level > -100.0f ? juce::String (level, 1) + " dB" : juce::String ("--")),
                juce::Rectangle<float> (graph.getX() + 4.0f, 10.0f, 260.0f, 24.0f), Justification::centredLeft);
}
