#include "PluginEditor.h"

namespace
{
constexpr auto audioFiles = "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.caf;*.ogg";
}

MixVisualizerEditor::LevelControl::LevelControl (MixVisualizerEditor& editor, const char* id, const juce::String& name,
                                            const juce::String& unit, const juce::String& help)
    : label ({}, name),
      attachment (editor.mixProcessor.parameters, id, slider)
{
    label.setColour (juce::Label::textColourId, theme::dimText);
    label.setJustificationType (juce::Justification::centredRight);
    label.setFont (theme::font (13.0f));
    editor.addAndMakeVisible (label);

    slider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 90, 26);
    slider.setTextValueSuffix (" " + unit);
    slider.setColour (juce::Slider::backgroundColourId, theme::panel);
    slider.setColour (juce::Slider::trackColourId, theme::track);
    slider.setColour (juce::Slider::textBoxTextColourId, theme::text);
    slider.setColour (juce::Slider::textBoxOutlineColourId, theme::track);
    slider.setTooltip (help);
    slider.setTitle (name);
    editor.addAndMakeVisible (slider);
}

MixVisualizerEditor::MixVisualizerEditor (MixVisualizerProcessor& processorToEdit)
    : AudioProcessorEditor (processorToEdit),
      mixProcessor (processorToEdit),
      target (*this, MixVisualizerProcessor::loudnessTargetId, "Target", "LUFS", "The integrated loudness you are aiming for"),
      limit (*this, MixVisualizerProcessor::peakLimitId, "Peak limit", "dBTP", "Warn when the true peak goes above this level"),
      visualizer (processorToEdit)
{
    for (auto* button : { &mixButton, &referenceButton, &loadButton, &resetButton, &visualizerButton, &customiseButton })
    {
        button->setColour (juce::TextButton::buttonColourId, theme::panel);
        button->setColour (juce::TextButton::textColourOffId, theme::text);
        button->setColour (juce::TextButton::textColourOnId, theme::background);
        addAndMakeVisible (button);
    }

    mixButton.setColour (juce::TextButton::buttonOnColourId, theme::mix);
    mixButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    mixButton.setTooltip ("Hear your mix");
    mixButton.onClick = [this] { mixProcessor.setListeningToReference (false); refresh(); };

    referenceButton.setColour (juce::TextButton::buttonOnColourId, theme::reference);
    referenceButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    referenceButton.setTooltip ("Hear the reference at the same loudness as your mix");
    referenceButton.onClick = [this] { mixProcessor.setListeningToReference (true); refresh(); };

    loadButton.onClick = [this] { chooseReference(); };

    resetButton.setTooltip ("Clear all readings and start measuring again");
    resetButton.onClick = [this]
    {
        mixProcessor.requestReset();
        displayedPeak = MeterReadings::silence;
        framesUntilCoach = 0;
        refresh();
    };

    for (auto* view : std::initializer_list<juce::Component*> { &levels, &spectrum, &stereo, &timeline, &coachView })
        addAndMakeVisible (view);

    addChildComponent (visualizer);
    addChildComponent (visualControls);
    customiseButton.toFront (false); // it sits on the graph

    visualizerButton.setColour (juce::TextButton::buttonOnColourId, theme::mix);
    visualizerButton.setTooltip ("Switch between the big frequency graph and the full meters");
    visualizerButton.onClick = [this] { auto s = visuals; s.open = ! s.open; changeVisuals (s); };
    customiseButton.setColour (juce::TextButton::buttonOnColourId, theme::mix);
    customiseButton.setTooltip ("Change the style, colors and lines of the graph");
    customiseButton.onClick = [this] { auto s = visuals; s.customising = ! s.customising; changeVisuals (s); };
    visualControls.onChange = [this] (const VisualSettings& changed) { changeVisuals (changed); };
    showVisuals (mixProcessor.getVisualSettings());

    setResizable (true, true);
    setResizeLimits (980, 660, 2560, 1600);
    setSize (1040, 720);
    refresh();
    startTimerHz (framesPerSecond);
}

MixVisualizerEditor::~MixVisualizerEditor()
{
    // Without the window there would be no sign that the reference is playing.
    mixProcessor.setListeningToReference (false);
}

float MixVisualizerEditor::getParameter (const char* id) const
{
    return mixProcessor.parameters.getRawParameterValue (id)->load();
}

void MixVisualizerEditor::changeVisuals (const VisualSettings& settings)
{
    mixProcessor.setVisualSettings (settings);
    showVisuals (settings);
}

void MixVisualizerEditor::showVisuals (const VisualSettings& settings)
{
    visuals = settings;
    visualizer.setSettings (settings);
    visualControls.setSettings (settings);
    visualizerButton.setToggleState (settings.open, juce::dontSendNotification);
    customiseButton.setToggleState (settings.customising, juce::dontSendNotification);

    for (auto* panel : std::initializer_list<Panel*> { &levels, &spectrum, &stereo, &timeline, &coachView })
        panel->setCompact (settings.open);

    visualizer.setVisible (settings.open);
    customiseButton.setVisible (settings.open);
    visualControls.setVisible (settings.open && settings.customising);
    resized();
}

void MixVisualizerEditor::refresh()
{
    // The host may have loaded a preset or used undo.
    if (const auto settings = mixProcessor.getVisualSettings(); settings != visuals)
        showVisuals (settings);

    auto readings = mixProcessor.getReadings();
    const auto reference = mixProcessor.getReference();

    // Some hosts stop calling plug-ins when playback stops. Clear the live
    // values then, but keep the totals so they can still be read.
    const auto blockCount = mixProcessor.getBlockCount();
    framesWithoutAudio = blockCount == lastBlockCount ? framesWithoutAudio + 1 : 0;
    lastBlockCount = blockCount;

    if (framesWithoutAudio > framesPerSecond / 2)
    {
        readings.momentary = readings.shortTerm = readings.correlation = readings.width = MeterReadings::silence;
        readings.spectrum.fill (0);
    }

    // Jump up to new peaks at once, then fall at 20 dB per second.
    displayedPeak = juce::jmax (mixProcessor.takeRecentTruePeak(), displayedPeak - 20.0f / framesPerSecond);

    if (displayedPeak < -60.0f)
        displayedPeak = MeterReadings::silence;

    const auto isReady = reference.status == MixVisualizerProcessor::ReferenceStatus::ready;
    const auto isListening = isReady && mixProcessor.isListeningToReference();
    mixButton.setToggleState (! isListening, juce::dontSendNotification);
    referenceButton.setToggleState (isListening, juce::dontSendNotification);
    referenceButton.setEnabled (isReady);

    if (std::exchange (showingBanner, isListening) != isListening)
    {
        resized();
        repaint();
    }

    levels.update (readings, displayedPeak, getParameter (MixVisualizerProcessor::peakLimitId));
    spectrum.update (readings, reference);
    stereo.update (readings);

    if (--framesUntilCoach <= 0)
    {
        framesUntilCoach = framesPerSecond;
        updateCoach (readings, reference);
    }
}

void MixVisualizerEditor::updateCoach (const MeterReadings& readings, const MixVisualizerProcessor::ReferenceInfo& reference)
{
    mixdsp::CoachInput input;
    input.mix = readings.getProfile();
    input.reference = reference.track != nullptr ? &reference.track->profile : nullptr;
    input.timeline = mixProcessor.getTimeline();
    input.peakLimit = static_cast<double> (getParameter (MixVisualizerProcessor::peakLimitId));
    input.loudnessTarget = static_cast<double> (getParameter (MixVisualizerProcessor::loudnessTargetId));

    coachView.update (coach.evaluate (input), readings.measuredSeconds, reference.track != nullptr);
    timeline.update (std::move (input.timeline), getParameter (MixVisualizerProcessor::peakLimitId));
}

void MixVisualizerEditor::chooseReference()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a reference song",
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory), audioFiles);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& finished)
    {
        if (finished.getResult() != juce::File())
            mixProcessor.setReferenceFile (finished.getResult());
    });
}

bool MixVisualizerEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    const juce::WildcardFileFilter filter (audioFiles, {}, {});
    return files.size() == 1 && filter.isFileSuitable (juce::File (files[0]));
}

void MixVisualizerEditor::filesDropped (const juce::StringArray& files, int, int)
{
    mixProcessor.setReferenceFile (juce::File (files[0]));
}

void MixVisualizerEditor::resized()
{
    constexpr int gap = 12;
    auto area = getLocalBounds().reduced (16);

    auto header = area.removeFromTop (28);
    header.removeFromLeft (152);
    mixButton.setBounds (header.removeFromLeft (58));
    referenceButton.setBounds (header.removeFromLeft (88));
    header.removeFromLeft (gap);
    loadButton.setBounds (header.removeFromLeft (126));
    header.removeFromLeft (gap);
    visualizerButton.setBounds (header.removeFromLeft (88));
    resetButton.setBounds (header.removeFromRight (60));
    header.removeFromRight (gap);
    limit.slider.setBounds (header.removeFromRight (92));
    limit.label.setBounds (header.removeFromRight (74));
    target.slider.setBounds (header.removeFromRight (96));
    target.label.setBounds (header.removeFromRight (56));

    area.removeFromTop (showingBanner ? 36 : gap);

    if (visuals.open)
        layOutVisualizer (area);
    else
        layOutMeters (area);
}

void MixVisualizerEditor::layOutVisualizer (juce::Rectangle<int> area)
{
    constexpr int gap = 8;
    auto strip = area.removeFromRight (juce::jlimit (250, 330, area.getWidth() * 22 / 100));
    area.removeFromRight (gap);

    // The meters need a certain height. Extra height goes mostly to the coach.
    const auto spare = juce::jmax (0, strip.getHeight() - 570);
    levels.setBounds (strip.removeFromTop (172));
    strip.removeFromTop (gap);
    spectrum.setBounds (strip.removeFromTop (82 + spare / 5));
    strip.removeFromTop (gap);
    stereo.setBounds (strip.removeFromTop (62));
    strip.removeFromTop (gap);
    timeline.setBounds (strip.removeFromTop (78 + spare / 8));
    strip.removeFromTop (gap);
    coachView.setBounds (strip);

    if (visuals.customising)
    {
        visualControls.setBounds (area.removeFromBottom (VisualControls::height));
        area.removeFromBottom (gap);
    }

    visualizer.setBounds (area);
    customiseButton.setBounds (area.getRight() - 98, area.getY() + 9, 88, 26);
}

void MixVisualizerEditor::layOutMeters (juce::Rectangle<int> area)
{
    constexpr int gap = 12;
    coachView.setBounds (area.removeFromBottom (juce::jmax (166, area.getHeight() * 26 / 100)));
    area.removeFromBottom (gap);
    timeline.setBounds (area.removeFromBottom (juce::jmax (116, area.getHeight() * 28 / 100)));
    area.removeFromBottom (gap);

    levels.setBounds (area.removeFromLeft (juce::jlimit (210, 300, area.getWidth() * 23 / 100)));
    area.removeFromLeft (gap);
    stereo.setBounds (area.removeFromRight (juce::jlimit (170, 240, area.getWidth() * 22 / 100)));
    area.removeFromRight (gap);
    spectrum.setBounds (area);
}

void MixVisualizerEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    auto area = getLocalBounds().reduced (16);

    g.setColour (theme::text);
    g.setFont (theme::font (20.0f, true));
    g.drawText ("Mix Visualizer", area.removeFromTop (28), juce::Justification::centredLeft);

    if (showingBanner)
    {
        const auto banner = area.removeFromTop (30).withTrimmedTop (6);
        g.setColour (theme::reference);
        g.fillRoundedRectangle (banner.toFloat(), 4.0f);
        g.setColour (theme::background);
        g.setFont (theme::font (13.0f, true));
        g.drawText ("You are hearing the reference, not your mix. The meters still show your mix.", banner, juce::Justification::centred);
    }
}
