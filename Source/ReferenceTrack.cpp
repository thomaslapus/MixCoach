#include "ReferenceTrack.h"

std::shared_ptr<const ReferenceTrack> loadReferenceTrack (const juce::File& file, double sampleRate,
                                                          const std::function<bool()>& shouldStop,
                                                          juce::String& error)
{
    constexpr double maximumMinutes = 10.0;
    constexpr int blockSize = 1024;

    if (! file.existsAsFile())
    {
        error = "Can't find " + file.getFileName();
        return nullptr;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->sampleRate <= 0 || reader->lengthInSamples <= 0 || reader->numChannels == 0)
    {
        error = "Can't read " + file.getFileName();
        return nullptr;
    }

    if (static_cast<double> (reader->lengthInSamples) / reader->sampleRate > maximumMinutes * 60.0)
    {
        error = "Choose a song shorter than 10 minutes";
        return nullptr;
    }

    // Measure at the file's own rate, before resampling can change anything.
    const auto length = static_cast<int> (reader->lengthInSamples);
    const auto channels = juce::jmin (2, static_cast<int> (reader->numChannels));
    juce::AudioBuffer<float> source (channels, length);

    mixcoach::Analyser analyser;
    analyser.prepare (reader->sampleRate, channels);
    auto loudest = mixcoach::LoudnessMeter::silence;
    int loudestEnd = 0;

    for (int start = 0; start < length; start += blockSize)
    {
        if (shouldStop())
            return nullptr;

        const auto count = juce::jmin (blockSize, length - start);

        if (! reader->read (&source, start, count, start, true, channels > 1))
        {
            error = "Can't read " + file.getFileName();
            return nullptr;
        }

        const float* data[] { source.getReadPointer (0, start), source.getReadPointer (channels - 1, start) };
        analyser.process (data, count);

        if (analyser.loudness.getShortTerm() > loudest)
        {
            loudest = analyser.loudness.getShortTerm();
            loudestEnd = start + count;
        }
    }

    auto track = std::make_shared<ReferenceTrack>();
    track->file = file;
    track->sampleRate = sampleRate;
    track->profile = analyser.getProfile();

    if (! std::isfinite (track->profile.integrated))
    {
        error = file.getFileName() + " is silent or too short";
        return nullptr;
    }

    const auto ratio = reader->sampleRate / sampleRate;
    const auto loudestStart = juce::jmax (0.0, loudestEnd - 3.0 * reader->sampleRate);

    if (juce::approximatelyEqual (ratio, 1.0))
    {
        track->audio = std::move (source);
    }
    else
    {
        const auto newLength = juce::jmax (1, static_cast<int> (length / ratio));
        track->audio.setSize (channels, newLength);

        for (int channel = 0; channel < channels; ++channel)
        {
            if (shouldStop())
                return nullptr;

            juce::WindowedSincInterpolator interpolator;
            interpolator.process (ratio, source.getReadPointer (channel), track->audio.getWritePointer (channel),
                                  newLength, length, 0);
        }
    }

    track->loudestSample = juce::jlimit (0, track->audio.getNumSamples() - 1, static_cast<int> (loudestStart / ratio));
    return track;
}
