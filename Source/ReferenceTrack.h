#pragma once

#include <Analyser.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <functional>
#include <memory>
#include <optional>

/** A song to compare the mix with: its audio at the host's sample rate, and its measurements. */
struct ReferenceTrack
{
    juce::File file;
    double sampleRate = 0;
    juce::AudioBuffer<float> audio;
    mixcoach::MixProfile profile;
    int loudestSample = 0;
};

/** Reads, measures and resamples a file. Slow, so call it from a background thread.
    Returns nullptr and sets error if the file cannot be used or shouldStop returns true.
*/
std::shared_ptr<const ReferenceTrack> loadReferenceTrack (const juce::File&, double sampleRate,
                                                          const std::function<bool()>& shouldStop,
                                                          juce::String& error);
