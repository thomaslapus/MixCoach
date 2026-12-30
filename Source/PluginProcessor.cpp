#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

using mixdsp::Analyser;
using mixdsp::SpectrumMeter;

namespace
{
std::unique_ptr<juce::AudioParameterFloat> createLevelParameter (const char* id, const char* name, const char* unit,
                                                                 float low, float high, float initial)
{
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (low, high, 0.1f), initial,
        juce::AudioParameterFloatAttributes().withLabel (unit).withAutomatable (false));
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameters()
{
    return { createLevelParameter (MixVisualizerProcessor::peakLimitId, "True Peak Limit", "dBTP", -6.0f, 0.0f, -1.0f),
             createLevelParameter (MixVisualizerProcessor::loudnessTargetId, "Loudness Target", "LUFS", -30.0f, -5.0f, -14.0f) };
}
}

MixVisualizerProcessor::MixVisualizerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "MixCoachState", createParameters())
{
}

MixVisualizerProcessor::~MixVisualizerProcessor()
{
    ++referenceRequest; // makes a load in progress give up
    loader.removeAllJobs (true, -1);
}

bool MixVisualizerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();

    return output == layouts.getMainInputChannelSet()
        && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
}

void MixVisualizerProcessor::prepareToPlay (double sampleRate, int)
{
    const auto channels = getTotalNumInputChannels();

    // Hosts call this often, for example around a bounce. Keep the
    // measurements unless the audio format really changed.
    if (! juce::approximatelyEqual (sampleRate, currentRate) || channels != currentChannels)
    {
        currentRate = sampleRate;
        currentChannels = channels;
        analyser.prepare (sampleRate, channels);
        stereo.prepare (sampleRate, channels);
        clearMeasurements();
        resetPending = false;
    }

    juce::File fileToReload;
    {
        const juce::ScopedLock lock (referenceLock);
        if (! juce::approximatelyEqual (referenceRate, sampleRate))
            fileToReload = referenceFile;
        referenceRate = sampleRate;
    }

    if (fileToReload != juce::File())
        setReferenceFile (fileToReload);
}

void MixVisualizerProcessor::clearMeasurements() noexcept
{
    analyser.reset();
    stereo.reset();
    timeline.clear();
    cellSecond = -1;
    samplesMeasured = 0;
    recentPeakGain = 0.0f;
    publishReadings();
}

void MixVisualizerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals noDenormals;

    if (buffer.getNumChannels() < currentChannels || currentChannels == 0)
        return;

    if (resetPending.load())
    {
        clearMeasurements();
        resetPending = false;
    }

    // Always measure the mix, even while the reference is playing. Measuring only reads
    // the buffer. JUCE processes in place and our input and output layouts match, so
    // the audio passes through bit for bit unless playReference() replaces it.
    measure (buffer);
    playReference (buffer);
    blockCount.fetch_add (1, std::memory_order_relaxed);
}

void MixVisualizerProcessor::measure (const juce::AudioBuffer<float>& buffer) noexcept
{
    auto isPlaying = true;
    auto hasSongTime = false;
    double songTime = 0;
    int bar = 0;

    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto time = position->getTimeInSeconds())
            {
                hasSongTime = true;
                songTime = *time;
                isPlaying = position->getIsPlaying();
            }

            const auto barStart = position->getPpqPositionOfLastBarStart();
            const auto signature = position->getTimeSignature();

            // Correct while the song keeps one time signature, which is all a host tells us.
            if (barStart.hasValue() && signature.hasValue() && signature->numerator > 0 && signature->denominator > 0)
                bar = 1 + static_cast<int> (std::floor (*barStart * signature->denominator / (4.0 * signature->numerator) + 0.001));
        }
    }

    constexpr int maximumChunk = 1024;
    float highestPeak = 0;

    for (int start = 0; start < buffer.getNumSamples(); start += maximumChunk)
    {
        const auto count = juce::jmin (maximumChunk, buffer.getNumSamples() - start);
        const float* channels[] { buffer.getReadPointer (0, start),
                                  buffer.getReadPointer (juce::jmin (1, currentChannels - 1), start) };

        const auto peak = analyser.process (channels, count);
        stereo.process (channels, count);
        feed.write (channels[0], channels[1], count);
        highestPeak = juce::jmax (highestPeak, peak);

        if (isPlaying)
        {
            const auto time = hasSongTime ? songTime + start / currentRate
                                          : static_cast<double> (samplesMeasured) / currentRate;
            updateTimeline (peak, time < 0 ? -1 : static_cast<int> (juce::jmin (time, 1.0e6)), bar);
        }

        samplesMeasured += count;
    }

    // The editor may swap this back to zero at any moment, so retry until ours lands.
    auto previous = recentPeakGain.load();
    while (highestPeak > previous && ! recentPeakGain.compare_exchange_weak (previous, highestPeak)) {}

    publishReadings();
}

void MixVisualizerProcessor::updateTimeline (float blockPeak, int second, int bar) noexcept
{
    if (second != cellSecond)
    {
        cellSecond = second;
        cell = {};
        cell.bar = bar;
        cellPresence = cellTotal = 0;
    }

    cell.loudness = static_cast<float> (analyser.loudness.getShortTerm());
    cell.truePeak = juce::jmax (cell.truePeak, Analyser::toDecibels (blockPeak));

    if (stereo.hasSignal())
        cell.correlation = juce::jmin (cell.correlation, stereo.getCorrelation());

    if (const auto frame = analyser.spectrum.getFrameCount(); frame != lastFrame)
    {
        lastFrame = frame;
        const auto& bands = analyser.spectrum.getFrame();

        for (int band = 0; band < SpectrumMeter::numBands; ++band)
        {
            const auto power = static_cast<double> (bands[static_cast<std::size_t> (band)]);
            cellTotal += power;

            if (band >= 20 && band <= 24) // 2 to 5 kHz
                cellPresence += power;
        }

        if (cellPresence > 0 && cellTotal > 0)
            cell.presence = static_cast<float> (10.0 * std::log10 (cellPresence / cellTotal));
    }

    if (cell.loudness > -70.0f)
        timeline.write (second, cell);
}

void MixVisualizerProcessor::playReference (juce::AudioBuffer<float>& buffer) noexcept
{
    if (isNonRealtime())
    {
        listening = false;
        referenceBlend = 0.0f;
        return;
    }

    const auto wanted = listening.load();

    if (! wanted && referenceBlend <= 0.0f)
        return;

    const juce::SpinLock::ScopedTryLockType lock (playbackLock);

    if (! lock.isLocked() || playbackTrack == nullptr
        || ! juce::approximatelyEqual (playbackTrack->sampleRate, currentRate))
    {
        referenceBlend = 0.0f;
        return;
    }

    const auto& track = *playbackTrack;

    // Start at the loudest part, which is usually the most useful one to compare.
    if (std::exchange (playbackTrackChanged, false) || referencePosition >= track.audio.getNumSamples())
        referencePosition = track.loudestSample;

    if (referenceBlend <= 0.0f)
    {
        // Match loudness when switching over, but never push the reference into clipping.
        const auto mixLoudness = analyser.loudness.getIntegrated();
        const auto matching = std::isfinite (mixLoudness) ? mixLoudness - track.profile.integrated : 0.0;
        const auto headroom = juce::jmax (0.0, -track.profile.truePeak);
        referenceGain = static_cast<float> (std::pow (10.0, juce::jlimit (-40.0, headroom, matching) / 20.0));
    }

    const auto step = static_cast<float> (1.0 / (0.02 * currentRate)) * (wanted ? 1.0f : -1.0f);
    const auto* left = track.audio.getReadPointer (0);
    const auto* right = track.audio.getReadPointer (track.audio.getNumChannels() - 1);

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        referenceBlend = juce::jlimit (0.0f, 1.0f, referenceBlend + step);
        const auto l = left[referencePosition] * referenceGain;
        const auto r = right[referencePosition] * referenceGain;

        const auto blend = [this] (float& sample, float replacement)
        {
            sample = sample * (1.0f - referenceBlend) + replacement * referenceBlend;
        };

        if (currentChannels == 1)
        {
            blend (buffer.getWritePointer (0)[i], 0.5f * (l + r));
        }
        else
        {
            blend (buffer.getWritePointer (0)[i], l);
            blend (buffer.getWritePointer (1)[i], r);
        }

        if (++referencePosition >= track.audio.getNumSamples())
            referencePosition = 0;
    }
}

void MixVisualizerProcessor::publishReadings() noexcept
{
    const auto profile = analyser.getProfile();
    momentary = static_cast<float> (analyser.loudness.getMomentary());
    shortTerm = static_cast<float> (analyser.loudness.getShortTerm());
    integrated = static_cast<float> (profile.integrated);
    range = static_cast<float> (profile.range);
    maximumTruePeak = static_cast<float> (profile.truePeak);
    measuredSeconds = static_cast<float> (profile.measuredSeconds);
    correlation = stereo.hasSignal() ? stereo.getCorrelation() : MeterReadings::silence;
    width = stereo.hasSignal() ? stereo.getWidth() : MeterReadings::silence;

    for (std::size_t i = 0; i < spectrum.size(); ++i)
    {
        spectrum[i].store (analyser.spectrum.getFrame()[i], std::memory_order_relaxed);
        averageSpectrum[i].store (profile.bands[i], std::memory_order_relaxed);
    }
}

MeterReadings MixVisualizerProcessor::getReadings() const noexcept
{
    // Hosts can stop sending audio, so show a reset at once instead of waiting for it.
    if (resetPending.load())
        return {};

    MeterReadings readings { momentary, shortTerm, integrated, range, maximumTruePeak,
                             measuredSeconds, correlation, width, {}, {} };

    for (std::size_t i = 0; i < spectrum.size(); ++i)
    {
        readings.spectrum[i] = spectrum[i].load (std::memory_order_relaxed);
        readings.averageSpectrum[i] = averageSpectrum[i].load (std::memory_order_relaxed);
    }

    return readings;
}

float MixVisualizerProcessor::takeRecentTruePeak() noexcept
{
    return Analyser::toDecibels (recentPeakGain.exchange (0.0f));
}

std::vector<mixdsp::TimelineCell> MixVisualizerProcessor::getTimeline() const
{
    std::vector<mixdsp::TimelineCell> cells;

    if (! resetPending.load())
    {
        const auto length = timeline.getLength();
        cells.reserve (static_cast<std::size_t> (length));

        for (int i = 0; i < length; ++i)
            cells.push_back (timeline.read (i));
    }

    return cells;
}

void MixVisualizerProcessor::setReferenceFile (const juce::File& file)
{
    const auto request = ++referenceRequest;
    const auto isEmpty = file == juce::File();
    double rate = 0;

    {
        const juce::ScopedLock lock (referenceLock);
        referenceFile = file;
        rate = referenceRate;
        reference = {};
        reference.name = isEmpty ? juce::String() : file.getFileNameWithoutExtension();
        reference.status = isEmpty ? ReferenceStatus::none : ReferenceStatus::loading;
    }

    // Declared outside the lock, so the old audio is freed after the lock is released.
    std::shared_ptr<const ReferenceTrack> old;
    {
        const juce::SpinLock::ScopedLockType lock (playbackLock);
        old = std::exchange (playbackTrack, nullptr);
    }

    if (isEmpty)
        listening = false;

    if (isEmpty || rate <= 0) // prepareToPlay() loads it once the rate is known
        return;

    loader.addJob ([this, request, file, rate]
    {
        juce::String error;
        const auto isOutdated = [this, request] { return referenceRequest != request; };
        auto track = loadReferenceTrack (file, rate, isOutdated, error);

        const juce::ScopedLock lock (referenceLock);

        if (isOutdated())
            return;

        reference.status = track != nullptr ? ReferenceStatus::ready : ReferenceStatus::failed;
        reference.error = error;
        reference.track = track;

        if (track == nullptr)
            listening = false;

        const juce::SpinLock::ScopedLockType playback (playbackLock);
        playbackTrack.swap (track);
        playbackTrackChanged = true;
    });
}

MixVisualizerProcessor::ReferenceInfo MixVisualizerProcessor::getReference() const
{
    const juce::ScopedLock lock (referenceLock);
    return reference;
}

VisualSettings MixVisualizerProcessor::getVisualSettings() const
{
    const juce::ScopedLock lock (visualLock);
    return visualSettings;
}

void MixVisualizerProcessor::setVisualSettings (const VisualSettings& settings)
{
    {
        const juce::ScopedLock lock (visualLock);
        if (std::exchange (visualSettings, settings) == settings)
            return;
    }

    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); // so the host offers to save
}

juce::AudioProcessorEditor* MixVisualizerProcessor::createEditor()
{
    return new MixVisualizerEditor (*this);
}

void MixVisualizerProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    if (const auto state = parameters.copyState().createXml())
    {
        state->setAttribute ("version", 4);
        state->addChildElement (getVisualSettings().createXml().release());

        const juce::ScopedLock lock (referenceLock);
        state->setAttribute ("reference", referenceFile.getFullPathName());
        copyXmlToBinary (*state, destination);
    }
}

void MixVisualizerProcessor::setStateInformation (const void* data, int size)
{
    const auto state = getXmlFromBinary (data, size);

    if (state == nullptr || ! state->hasTagName (parameters.state.getType()))
        return;

    const auto path = state->getStringAttribute ("reference");
    state->removeAttribute ("reference");

    auto* visual = state->getChildByName (VisualSettings::xmlTag);
    {
        const juce::ScopedLock lock (visualLock);
        visualSettings = VisualSettings::fromXml (visual);
    }
    state->removeChildElement (visual, true);
    parameters.replaceState (juce::ValueTree::fromXml (*state));

    const auto file = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    auto changed = false;
    {
        const juce::ScopedLock lock (referenceLock);
        changed = file != referenceFile;
    }

    if (changed)
        setReferenceFile (file);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MixVisualizerProcessor();
}
