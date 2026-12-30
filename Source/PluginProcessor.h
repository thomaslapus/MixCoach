#pragma once

#include "ReferenceTrack.h"
#include "VisualSettings.h"

#include <Analyser.h>
#include <SampleFeed.h>
#include <StereoMeter.h>
#include <Timeline.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <limits>

/** The latest measurements. Negative infinity means nothing has been measured. */
struct MeterReadings
{
    static constexpr float silence = -std::numeric_limits<float>::infinity();

    float momentary = silence;
    float shortTerm = silence;
    float integrated = silence;
    float range = silence;
    float maximumTruePeak = silence;
    float measuredSeconds = 0;
    float correlation = silence;
    float width = silence;
    mixdsp::SpectrumMeter::Bands spectrum {};
    mixdsp::SpectrumMeter::Bands averageSpectrum {};

    mixdsp::MixProfile getProfile() const
    {
        return { integrated, range, maximumTruePeak, measuredSeconds, averageSpectrum };
    }
};

/** Analyses the audio passing through it, and changes it only while the user listens to the reference. */
class MixVisualizerProcessor final : public juce::AudioProcessor
{
public:
    MixVisualizerProcessor();
    ~MixVisualizerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override                            {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                             { return true; }

    const juce::String getName() const override                 { return JucePlugin_Name; }
    bool acceptsMidi() const override                           { return false; }
    bool producesMidi() const override                          { return false; }
    double getTailLengthSeconds() const override                { return 0.0; }

    int getNumPrograms() override                               { return 1; }
    int getCurrentProgram() override                            { return 0; }
    void setCurrentProgram (int) override                       {}
    const juce::String getProgramName (int) override            { return {}; }
    void changeProgramName (int, const juce::String&) override  {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    /** Safe to call from any thread. */
    MeterReadings getReadings() const noexcept;

    /** Returns the highest true peak in dBTP since the last call. For one caller only: the editor. */
    float takeRecentTruePeak() noexcept;

    /** Changes each time audio is processed, so the editor can tell when the host stops sending it. */
    juce::uint32 getBlockCount() const noexcept   { return blockCount.load (std::memory_order_relaxed); }

    /** Clears every reading. The audio thread does the work before its next block. */
    void requestReset() noexcept                  { resetPending = true; }

    /** Every measured second of the song so far. Allocates, so not for the audio thread. */
    std::vector<mixdsp::TimelineCell> getTimeline() const;

    enum class ReferenceStatus { none, loading, ready, failed };

    struct ReferenceInfo
    {
        ReferenceStatus status = ReferenceStatus::none;
        juce::String name, error;
        std::shared_ptr<const ReferenceTrack> track;
    };

    /** Loads a song in the background. An empty file removes the current one. */
    void setReferenceFile (const juce::File&);
    ReferenceInfo getReference() const;

    /** Switches the output to the reference at the same loudness as the mix. Never saved, and
        never active in an offline bounce, so it cannot end up in an export by accident.
    */
    void setListeningToReference (bool shouldListen) noexcept   { listening = shouldListen; }
    bool isListeningToReference() const noexcept                { return listening; }

    /** The latest audio of the mix, for the visualizer. Safe to read from any thread. */
    const mixdsp::SampleFeed& getFeed() const noexcept          { return feed; }

    /** How the visualizer looks. Saved with the project. */
    VisualSettings getVisualSettings() const;
    void setVisualSettings (const VisualSettings&);

    static constexpr auto peakLimitId = "peakLimit";
    static constexpr auto loudnessTargetId = "loudnessTarget";
    juce::AudioProcessorValueTreeState parameters;

private:
    using AtomicBands = std::array<std::atomic<float>, mixdsp::SpectrumMeter::numBands>;

    void clearMeasurements() noexcept;
    void measure (const juce::AudioBuffer<float>&) noexcept;
    void updateTimeline (float blockPeak, int second, int bar) noexcept;
    void playReference (juce::AudioBuffer<float>&) noexcept;
    void publishReadings() noexcept;

    // Audio thread only.
    mixdsp::Analyser analyser;
    mixdsp::StereoMeter stereo;
    mixdsp::TimelineCell cell;
    int cellSecond = -1;
    double cellPresence = 0, cellTotal = 0;
    std::uint32_t lastFrame = 0;
    juce::int64 samplesMeasured = 0;
    double currentRate = 0;
    int currentChannels = 0;
    int referencePosition = 0;
    float referenceGain = 1.0f, referenceBlend = 0.0f;

    // Written by the audio thread, read by the editor.
    std::atomic<float> momentary { MeterReadings::silence }, shortTerm { MeterReadings::silence };
    std::atomic<float> integrated { MeterReadings::silence }, range { MeterReadings::silence };
    std::atomic<float> maximumTruePeak { MeterReadings::silence }, measuredSeconds { 0.0f };
    std::atomic<float> correlation { MeterReadings::silence }, width { MeterReadings::silence };
    AtomicBands spectrum {}, averageSpectrum {};
    std::atomic<float> recentPeakGain { 0.0f };
    std::atomic<juce::uint32> blockCount { 0 };
    mixdsp::Timeline timeline;
    mixdsp::SampleFeed feed;

    std::atomic<bool> resetPending { false }, listening { false };
    static_assert (std::atomic<float>::is_always_lock_free);

    // The audio thread only ever tries this lock, and plays the mix if it is taken.
    // Others hold it just long enough to swap the pointer.
    juce::SpinLock playbackLock;
    std::shared_ptr<const ReferenceTrack> playbackTrack;
    bool playbackTrackChanged = false;

    juce::CriticalSection visualLock;
    VisualSettings visualSettings;

    juce::CriticalSection referenceLock;
    ReferenceInfo reference;
    juce::File referenceFile;
    double referenceRate = 0;
    std::atomic<int> referenceRequest { 0 };
    juce::ThreadPool loader { juce::ThreadPoolOptions().withThreadName ("Mix Visualizer reference").withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixVisualizerProcessor)
};
