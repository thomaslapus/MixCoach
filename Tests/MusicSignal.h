#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

/** Makes repeatable, music-like stereo noise: more bass than treble, with a beat. */
struct MusicSignal
{
    double sampleRate = 48000.0;
    double seconds = 30.0;
    float level = 0.25f;
    float brightness = 0.12f;   // amount of treble
    float sideLevel = 0.35f;    // difference between the channels
    int seed = 1;

    juce::AudioBuffer<float> create() const
    {
        juce::AudioBuffer<float> audio (2, static_cast<int> (seconds * sampleRate));
        juce::Random random (seed);
        float slow[2] {}, slower[2] {};

        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const auto beat = std::fmod (i / sampleRate, 0.5) / 0.5;
            const auto envelope = level * static_cast<float> (0.55 + 0.45 * std::exp (-6.0 * beat));
            float parts[2];

            for (int part = 0; part < 2; ++part)
            {
                const auto noise = random.nextFloat() * 2.0f - 1.0f;
                slow[part] += 0.12f * (noise - slow[part]);
                slower[part] += 0.012f * (noise - slower[part]);
                parts[part] = envelope * (brightness * noise + 0.9f * slow[part] + 5.0f * slower[part]);
            }

            audio.setSample (0, i, parts[0] + sideLevel * parts[1]);
            audio.setSample (1, i, parts[0] - sideLevel * parts[1]);
        }

        return audio;
    }
};
