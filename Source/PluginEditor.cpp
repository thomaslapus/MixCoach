#include "PluginEditor.h"

namespace
{
constexpr auto audioFiles = "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.caf;*.ogg";
}

MixCoachEditor::LevelControl::LevelControl (MixCoachEditor& editor, const char* id, const juce::String& name,
                                            const juce::String& unit, const juce::String& help)
    : label ({}, name),
      attachment (editor.mixCoach.parameters, id, slider)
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

MixCoachEditor::MixCoachEditor (MixCoachProcessor& processorToEdit)
    : AudioProcessorEditor (processorToEdit),
      mixCoach (processorToEdit),
      target (*this, MixCoachProcessor::loudnessTargetId, "Target", "LUFS", "The integrated loudness you are aiming for"),
      limit (*this, MixCoachProcessor::peakLimitId, "Peak limit", "dBTP", "Warn when the true peak goes above this level")
{
    for (auto* button : { &mixButton, &referenceButton, &loadButton, &resetButton })
    {
        button->setColour (juce::TextButton::buttonColourId, theme::panel);
        button->setColour (juce::TextButton::textColourOffId, theme::text);
        button->setColour (juce::TextButton::textColourOnId, theme::background);
        addAndMakeVisible (button);
    }

    mixButton.setColour (juce::TextButton::buttonOnColourId, theme::mix);
    mixButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    mixButton.setTooltip ("Hear your mix");
    mixButton.onClick = [this] { mixCoach.setListeningToReference (false); refresh(); };

    referenceButton.setColour (juce::TextButton::buttonOnColourId, theme::reference);
    referenceButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    referenceButton.setTooltip ("Hear the reference at the same loudness as your mix");
    referenceButton.onClick = [this] { mixCoach.setListeningToReference (true); refresh(); };

    loadButton.onClick = [this] { chooseReference(); };

    resetButton.setTooltip ("Clear all readings and start measuring again");
    resetButton.onClick = [this]
    {
        mixCoach.requestReset();
        displayedPeak = MeterReadings::silence;
        framesUntilCoach = 0;
        refresh();
    };

    for (auto* view : std::initializer_list<juce::Component*> { &levels, &spectrum, &stereo, &timeline, &coachView })
        addAndMakeVisible (view);

    setResizable (true, true);
    setResizeLimits (900, 660, 1800, 1320);
    setSize (980, 700);
    refresh();
    startTimerHz (framesPerSecond);
}

MixCoachEditor::~MixCoachEditor()
{
    // Without the window there would be no sign that the reference is playing.
    mixCoach.setListeningToReference (false);
}

float MixCoachEditor::getParameter (const char* id) const
{
    return mixCoach.parameters.getRawParameterValue (id)->load();
}

void MixCoachEditor::refresh()
{
    auto readings = mixCoach.getReadings();
    const auto reference = mixCoach.getReference();

    // Some hosts stop calling plug-ins when playback stops. Clear the live
    // values then, but keep the totals so they can still be read.
    const auto blockCount = mixCoach.getBlockCount();
    framesWithoutAudio = blockCount == lastBlockCount ? framesWithoutAudio + 1 : 0;
    lastBlockCount = blockCount;

    if (framesWithoutAudio > framesPerSecond / 2)
    {
        readings.momentary = readings.shortTerm = readings.correlation = readings.width = MeterReadings::silence;
        readings.spectrum.fill (0);
    }

    // Jump up to new peaks at once, then fall at 20 dB per second.
    displayedPeak = juce::jmax (mixCoach.takeRecentTruePeak(), displayedPeak - 20.0f / framesPerSecond);

    if (displayedPeak < -60.0f)
        displayedPeak = MeterReadings::silence;

    const auto isReady = reference.status == MixCoachProcessor::ReferenceStatus::ready;
    const auto isListening = isReady && mixCoach.isListeningToReference();
    mixButton.setToggleState (! isListening, juce::dontSendNotification);
    referenceButton.setToggleState (isListening, juce::dontSendNotification);
    referenceButton.setEnabled (isReady);

    if (std::exchange (showingBanner, isListening) != isListening)
    {
        resized();
        repaint();
    }

    levels.update (readings, displayedPeak, getParameter (MixCoachProcessor::peakLimitId));
    spectrum.update (readings, reference);
    stereo.update (readings);

    if (--framesUntilCoach <= 0)
    {
        framesUntilCoach = framesPerSecond;
        updateCoach (readings, reference);
    }
}

void MixCoachEditor::updateCoach (const MeterReadings& readings, const MixCoachProcessor::ReferenceInfo& reference)
{
    mixcoach::CoachInput input;
    input.mix = readings.getProfile();
    input.reference = reference.track != nullptr ? &reference.track->profile : nullptr;
    input.timeline = mixCoach.getTimeline();
    input.peakLimit = static_cast<double> (getParameter (MixCoachProcessor::peakLimitId));
    input.loudnessTarget = static_cast<double> (getParameter (MixCoachProcessor::loudnessTargetId));

    coachView.update (coach.evaluate (input), readings.measuredSeconds, reference.track != nullptr);
    timeline.update (std::move (input.timeline), getParameter (MixCoachProcessor::peakLimitId));
}

void MixCoachEditor::chooseReference()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a reference song",
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory), audioFiles);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& finished)
    {
        if (finished.getResult() != juce::File())
            mixCoach.setReferenceFile (finished.getResult());
    });
}

bool MixCoachEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    const juce::WildcardFileFilter filter (audioFiles, {}, {});
    return files.size() == 1 && filter.isFileSuitable (juce::File (files[0]));
}

void MixCoachEditor::filesDropped (const juce::StringArray& files, int, int)
{
    mixCoach.setReferenceFile (juce::File (files[0]));
}

void MixCoachEditor::resized()
{
    constexpr int gap = 12;
    auto area = getLocalBounds().reduced (16);

    auto header = area.removeFromTop (28);
    header.removeFromLeft (116);
    mixButton.setBounds (header.removeFromLeft (58));
    referenceButton.setBounds (header.removeFromLeft (88));
    header.removeFromLeft (gap);
    loadButton.setBounds (header.removeFromLeft (126));
    resetButton.setBounds (header.removeFromRight (60));
    header.removeFromRight (gap);
    limit.slider.setBounds (header.removeFromRight (92));
    limit.label.setBounds (header.removeFromRight (74));
    target.slider.setBounds (header.removeFromRight (96));
    target.label.setBounds (header.removeFromRight (56));

    area.removeFromTop (showingBanner ? 36 : gap);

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

void MixCoachEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    auto area = getLocalBounds().reduced (16);

    g.setColour (theme::text);
    g.setFont (theme::font (20.0f, true));
    g.drawText ("MixCoach", area.removeFromTop (28), juce::Justification::centredLeft);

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
