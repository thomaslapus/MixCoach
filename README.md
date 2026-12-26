# MixCoach

A master-bus analyser for Logic Pro, built in C++20 with JUCE 8. The goal is to
measure a mix accurately, compare it with a reference track, and explain what to
fix in plain English.

**Status:** milestone 2 of 7. Loudness and true peak meters work. Spectrum and
stereo meters come next.

![MixCoach showing loudness and true peak readings](docs/screenshot.png)

- Momentary, short-term and integrated loudness in LUFS (ITU-R BS.1770)
- Current and highest true peak in dBTP, with an adjustable warning limit
- Audio passes through bit for bit, with no added latency

## Accuracy

The tests generate the sine-based signals described in EBU Tech 3341 and check
them against its tolerances: cases 1 to 5, 9, 10, 12 and 13 for loudness
(+/-0.1 LU), and cases 15 to 19 for true peak (+0.2/-0.4 dB).

Not yet covered: case 6 (surround, which MixCoach does not support), cases 7 and
8 (programme material), 11 and 14 (live maximum readings), and 20 to 23 (true
peak files). The official EBU audio files have not been run yet.

## Build

Requires macOS, Xcode, CMake 3.22+ and Ninja.

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release
```

The build downloads JUCE 8.0.10 and installs the Audio Unit into
`~/Library/Audio/Plug-Ins/Components`. To use a JUCE copy you already have, add
`-DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE` to the first command.

## Validate

```bash
auval -strict -v aufx Mxch Midp
```

CI also runs [pluginval](https://github.com/Tracktion/pluginval) at its highest
strictness level.

## Roadmap

1. Pass-through plugin and automated builds
2. Loudness and true peak, checked against EBU test signals
3. Spectrum and stereo
4. Main interface
5. Reference match
6. Timeline and coach
7. Release

## License

MixCoach is licensed under the [GNU AGPLv3](LICENSE). It uses
[JUCE](https://juce.com) under the same license.
