#include "MusicSignal.h"
#include "PluginEditor.h"
#include "ProcessorHelpers.h"
#include "TestSignals.h"

using mixdsp::DetailedSpectrum;
using mixdsp::SampleFeed;

class VisualizerTests final : public juce::UnitTest
{
public:
    VisualizerTests() : UnitTest ("Visualizer") {}

    void runTest() override
    {
        beginTest ("The feed returns the latest samples in order, also after wrapping");
        {
            const auto feed = std::make_unique<SampleFeed>();
            std::vector<float> left (1000), right (1000), l (32768), r (32768);
            int next = 0;
            for (int block = 0; block < 150; ++block)
            {
                for (std::size_t i = 0; i < left.size(); ++i)
                {
                    left[i] = static_cast<float> (next++);
                    right[i] = -left[i];
                }
                feed->write (left.data(), right.data(), 1000);
            }
            feed->read (l.data(), r.data(), 32768);
            auto correct = true;
            for (int i = 0; i < 32768; ++i)
                correct = correct && juce::exactlyEqual (l[static_cast<std::size_t> (i)], static_cast<float> (next - 32768 + i))
                                  && juce::exactlyEqual (r[static_cast<std::size_t> (i)], -l[static_cast<std::size_t> (i)]);
            expect (correct);
        }

        for (const auto rate : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            beginTest ("Tones appear at the right place and level at " + juce::String (rate) + " Hz");

            for (const auto frequency : { 40.0, 100.0, 440.0, 1000.0, 5000.0, 9000.0, 15000.0 })
            {
                if (frequency > rate * 0.45)
                    continue;

                const auto feed = std::make_unique<SampleFeed>();
                const auto samples = ToneBuilder (rate, frequency).tone (-20, 1).samples;
                feed->write (samples.data(), samples.data(), static_cast<int> (samples.size()));
                DetailedSpectrum spectrum;
                spectrum.prepare (rate);
                const auto& points = spectrum.measure (*feed);
                const auto loudest = std::max_element (points.begin(), points.end());
                const auto found = DetailedSpectrum::frequencyAt (static_cast<int> (loudest - points.begin()) / (DetailedSpectrum::numPoints - 1.0));
                expectWithinAbsoluteError (std::log2 (found / frequency), 0.0, 0.12, juce::String (frequency));
                expectWithinAbsoluteError (*loudest, -20.0f, 1.6f, juce::String (frequency)); // a tone between two bins reads up to 1.4 dB low
            }
        }

        beginTest ("The look is saved with the project, and damaged or missing values are safe");
        VisualSettings changed;
        changed.open = changed.customising = true;
        changed.style = VisualSettings::Style::ridges;
        changed.colourMode = VisualSettings::ColourMode::level;
        changed.colours = { juce::Colours::red, juce::Colours::green, juce::Colours::blue, juce::Colours::white };
        changed.line = 7.5f;
        changed.fill = 0.25f;
        changed.glow = 0.75f;
        changed.motion = 0.125f;
        changed.detail = 1.0f;
        changed.lift = 20.5f;
        changed.tilt = 3.0f;
        changed.peaks = changed.grid = false;
        {
            MixVisualizerProcessor processor, restored;
            processor.setVisualSettings (changed);
            juce::MemoryBlock state;
            processor.getStateInformation (state);
            restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
            expect (restored.getVisualSettings() == changed);

            // Saving again must not pile up copies.
            juce::MemoryBlock again;
            restored.getStateInformation (again);
            expect (again == state);

            juce::XmlElement old ("MixCoachState"); // as saved by version 1.0
            old.setAttribute ("version", 3);
            juce::AudioProcessor::copyXmlToBinary (old, state);
            restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
            expect (restored.getVisualSettings() == VisualSettings());

            juce::XmlElement damaged (VisualSettings::xmlTag);
            damaged.setAttribute ("style", 99);
            damaged.setAttribute ("colourMode", -4);
            damaged.setAttribute ("line", "nan");
            damaged.setAttribute ("fill", 1.0e9);
            damaged.setAttribute ("low", "zzz");
            const auto safe = VisualSettings::fromXml (&damaged);
            expect (safe.style == VisualSettings::Style::ridges && safe.colourMode == VisualSettings::ColourMode::frequency);
            expectEquals (safe.line, VisualSettings().line);
            expectEquals (safe.fill, 1.0f);
            expect (safe.colours[0].isOpaque());
        }

        MixVisualizerProcessor processor;
        prepare (processor);
        const auto samples = ToneBuilder (48000.0, 1000.0).tone (-20, 1).samples;
        juce::AudioBuffer<float> tone (2, static_cast<int> (samples.size()));
        for (int channel = 0; channel < 2; ++channel)
            tone.copyFrom (channel, 0, samples.data(), tone.getNumSamples());

        beginTest ("The graph rises to the sound and falls when the host stops");
        {
            VisualizerView view (processor);
            const auto highest = [&view] { return *std::max_element (view.getLevels().begin(), view.getLevels().end()); };
            play (processor, tone);
            for (int i = 0; i < 14; ++i)
                view.advance (1.0 / 60.0);
            expectWithinAbsoluteError (highest(), -20.0f, 3.0f);
            for (int i = 0; i < 180; ++i)
                view.advance (1.0 / 60.0);
            expect (highest() < -100.0f);
        }

        MixVisualizerEditor editor (processor);

        beginTest ("The buttons switch between the two layouts");
        expect (! find<VisualizerView> (editor)->isVisible());
        click (editor, "Visualizer");
        expect (find<VisualizerView> (editor)->isVisible() && processor.getVisualSettings().open);
        expect (! find<VisualControls> (editor)->isVisible());
        click (editor, "Customize");
        expect (find<VisualControls> (editor)->isVisible());

        beginTest ("Everything fits without overlapping, and the graph is the biggest part");
        for (const auto open : { false, true })
        {
            auto settings = processor.getVisualSettings();
            settings.open = open;
            processor.setVisualSettings (settings);
            editor.refresh();
            checkLayout (editor, 980, 660);
            checkLayout (editor, 1040, 720);
            checkLayout (editor, 2560, 1600);
        }

        beginTest ("Every style draws something different");
        juce::Array<juce::Image> images;
        editor.setSize (1040, 720);
        for (int style = 0; style < VisualSettings::getStyleNames().size(); ++style)
        {
            auto settings = processor.getVisualSettings();
            settings.style = static_cast<VisualSettings::Style> (style);
            processor.setVisualSettings (settings);
            editor.refresh();
            play (processor, tone);
            for (int i = 0; i < 12; ++i)
                editor.advance (1.0 / 60.0);
            auto* view = find<VisualizerView> (editor);
            images.add (view->createComponentSnapshot (view->getLocalBounds()));
            for (int other = 0; other < style; ++other)
                expect (isDifferent (images[style], images[other]), VisualSettings::getStyleNames()[style]);
        }

        beginTest ("The colors chosen are the colors drawn, with and without the grid");
        for (const auto grid : { false, true })
        {
            VisualSettings settings;
            settings.colours = { juce::Colours::red, juce::Colours::red, juce::Colours::red, juce::Colours::blue };
            settings.style = VisualSettings::Style::bars;
            settings.fill = 1.0f;
            settings.glow = 0.0f;
            settings.line = 10.0f;
            settings.grid = grid;
            VisualizerView view (processor);
            view.setSettings (settings);
            view.setSize (800, 500);
            for (int i = 0; i < 12; ++i)
            {
                play (processor, tone);
                view.advance (1.0 / 60.0);
            }
            const auto image = view.createComponentSnapshot (view.getLocalBounds());
            int red = 0, blue = 0;
            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                {
                    const auto colour = image.getPixelAt (x, y);
                    red += colour.getRed() > 240 && colour.getBlue() < 15 ? 1 : 0;
                    blue += colour.getBlue() > 240 && colour.getRed() < 15 ? 1 : 0;
                }
            expect (red > 1000, "Only " + juce::String (red) + " pixels have the graph color");
            expect (blue > 100000, "Only " + juce::String (blue) + " pixels have the background color");
        }

        beginTest ("Picking a color changes the graph, and closing the window with the picker open is safe");
        {
            auto second = std::make_unique<MixVisualizerEditor> (processor);
            for (auto* child : find<VisualControls> (*second)->getChildren())
                if (child->getTitle() == "Middle color")
                    dynamic_cast<juce::Button*> (child)->onClick();

            auto* box = find<juce::CallOutBox> (*second);
            expect (box != nullptr);
            if (box != nullptr)
            {
                expect (second->getLocalBounds().contains (box->getBounds()), "The picker should stay inside the window");
                // As after a click: the picker settles on the color first, then tells its listener.
                auto* selector = find<juce::ColourSelector> (*box);
                selector->setCurrentColour (juce::Colours::hotpink, juce::dontSendNotification);
                selector->sendSynchronousChangeMessage();
                expectEquals (processor.getVisualSettings().colours[1].toString(), juce::Colour (juce::Colours::hotpink).toString());
            }
            second = nullptr;
            juce::ModalComponentManager::getInstance()->cancelAllModalComponents();
        }
    }

private:
    template <typename Type>
    static Type* find (juce::Component& parent)
    {
        for (auto* child : parent.getChildren())
            if (auto* match = dynamic_cast<Type*> (child))
                return match;
        return nullptr;
    }

    void click (juce::Component& parent, const juce::String& text)
    {
        for (auto* child : parent.getChildren())
            if (auto* button = dynamic_cast<juce::TextButton*> (child); button != nullptr && button->getButtonText() == text)
                return button->onClick();
        expect (false, "No button called " + text);
    }

    static bool isDifferent (const juce::Image& a, const juce::Image& b)
    {
        for (int y = 0; y < a.getHeight(); y += 3)
            for (int x = 0; x < a.getWidth(); x += 3)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                    return true;
        return false;
    }

    void checkLayout (MixVisualizerEditor& editor, int width, int height)
    {
        editor.setSize (width, height);
        juce::Array<juce::Component*> visible;
        for (auto* child : editor.getChildren())
        {
            const auto isOverlay = dynamic_cast<juce::ResizableCornerComponent*> (child) != nullptr
                                || (dynamic_cast<juce::TextButton*> (child) != nullptr
                                    && static_cast<juce::TextButton*> (child)->getButtonText() == "Customize");
            if (child->isVisible() && ! isOverlay)
                visible.add (child);
        }

        for (auto* child : visible)
        {
            const auto name = child->getTitle() + child->getName() + " at " + juce::String (width);
            expect (child->getWidth() >= 40 && child->getHeight() >= 20, name + " is too small");
            expect (editor.getLocalBounds().contains (child->getBounds()), name + " is outside the window");
            for (auto* other : visible)
                expect (other == child || ! child->getBounds().intersects (other->getBounds()), name + " overlaps " + other->getTitle());
        }

        if (auto* graph = find<VisualizerView> (editor); graph->isVisible())
            for (auto* other : visible)
                expect (other == graph || other->getWidth() * other->getHeight() * 2 < graph->getWidth() * graph->getHeight());
    }
};

static VisualizerTests visualizerTests;
