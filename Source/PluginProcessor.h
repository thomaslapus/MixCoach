#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <LoudnessMeter.h>
#include <TruePeakMeter.h>

#include <atomic>
#include <limits>

/** Levels in LUFS and dBTP. Negative infinity means nothing has been measured. */
struct MeterReadings
{
    static constexpr float silence = -std::numeric_limits<float>::infinity();

    float momentary = silence;
    float shortTerm = silence;
    float integrated = silence;
    float maximumTruePeak = silence;
};

/** Analyses the audio passing through it without ever changing it. */
class MixCoachProcessor final : public juce::AudioProcessor
{
public:
    MixCoachProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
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

    static constexpr auto peakLimitId = "peakLimit";
    juce::AudioProcessorValueTreeState parameters;

private:
    void publishReadings() noexcept;

    mixcoach::LoudnessMeter loudness;
    mixcoach::TruePeakMeter truePeak;

    std::atomic<float> momentary { MeterReadings::silence };
    std::atomic<float> shortTerm { MeterReadings::silence };
    std::atomic<float> integrated { MeterReadings::silence };
    std::atomic<float> maximumTruePeak { MeterReadings::silence };
    std::atomic<float> recentPeakGain { 0.0f };
    std::atomic<juce::uint32> blockCount { 0 };
    std::atomic<bool> resetPending { false };

    static_assert (std::atomic<float>::is_always_lock_free);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixCoachProcessor)
};
