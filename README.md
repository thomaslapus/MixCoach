# Mix Visualizer

[![Build and validate](https://github.com/thomaslapus/MixCoach/actions/workflows/build.yml/badge.svg)](https://github.com/thomaslapus/MixCoach/actions/workflows/build.yml)

**A big, customizable frequency visualizer and mix coach for Logic Pro.** It shows
your mix, measures it, compares it with a song you like, and tells you what to fix
in plain English. Built from scratch in C++20 with JUCE 8.

![The visualizer with the meters beside it](docs/visualizer.png)

| Ridges style | Full meters |
|---|---|
| ![The Ridges style](docs/ridges.png) | ![The full meters](docs/screenshot.png) |

*Shown with generated test audio.*

## What it does

- **Visualizer:** one button fills the window with a smooth frequency graph
  and moves every meter into a strip beside it. Choose from six styles
  (Curve, Bars, Blocks, Dots, Mirror, Ridges) and seven color themes, or pick your
  own colors. Adjust line, fill, glow, motion, detail, height and tilt. Point at the
  graph to read the frequency, note and level. The look is saved with your project.
- **Levels:** momentary, short-term and integrated loudness (LUFS), loudness
  range, and true peak with a limit you choose.
- **Tone:** a third-octave spectrum of your mix against a reference song, matched
  for loudness so the comparison is fair.
- **Reference listening:** switch between your mix and the reference at the same
  volume. It starts at the loudest part of the song.
- **Stereo:** correlation and width.
- **Timeline:** loudness for every second of the song, with clipping and mono
  problems marked by bar number. Replaying a section updates just that section.
- **Coach:** the three most important problems, with the evidence and a
  suggested fix. The rules are fixed and explainable. There is no AI in it.

Your audio passes through **bit for bit, with no added latency**. It changes only
while you listen to the reference. That is clearly marked, never saved, and
switched off during offline bounces.

## Use it

1. In Logic, add **Audio Units > Mid Productions > Mix Visualizer** as the last plug-in
   on the Stereo Out.
2. Drop a finished song you like onto the window, or click **Load reference**.
3. Click **Reset** and play your song from start to finish.
4. Read the coach, fix one thing, and play that section again.
5. Click **Visualizer** for the big graph, and **Customize** to change how it looks.

## Install

Requires macOS 11 or later. Download the `MixVisualizer-installer` artifact from the
latest successful run on the
[Actions page](https://github.com/thomaslapus/MixCoach/actions) (you need to be
signed in to GitHub). The installer is **not signed or notarised**, so macOS will
warn you about it. Building it yourself avoids that.

This plug-in was called MixCoach up to version 1.0. Delete `MixCoach.component` from
`Library/Audio/Plug-Ins/Components` if you installed it. Projects that used it open
with Mix Visualizer.

## Build

Requires Xcode, CMake 3.22 or later, and Ninja.

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release --parallel 4
```

The build downloads JUCE 8.0.10 and installs the Audio Unit in
`~/Library/Audio/Plug-Ins/Components`. To use a copy of JUCE you already have, add
`-DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE` to the first command.

To make an installer, run `scripts/make-installer.sh`.

## How it works

```mermaid
flowchart LR
    Host[Logic Pro] --> Audio[Audio thread: measure the mix]
    Audio --> Atomics[Lock-free readings and timeline]
    Atomics --> Window[Window: meters, coach and visualizer]
    Audio --> Feed[Lock-free audio feed]
    Feed --> Window
    File[Reference song] --> Loader[Background thread: measure and resample]
    Loader --> Window
    Loader --> Audio
```

| Folder | Contents |
|---|---|
| `DSP` | Meters and coach rules. Plain C++ with no JUCE, so they can be tested alone |
| `Source` | The plug-in, reference loading and window |
| `Tests` | Unit tests, CPU benchmark and screenshot tool |

Some decisions worth knowing about:

- **The audio thread never allocates or waits for a lock.** A test counts
  allocations while audio plays. Integrated loudness uses a fixed-size histogram,
  so memory use does not grow with song length.
- **All measuring happens on the audio thread,** so nothing is skipped when an
  offline bounce runs faster than real time. The visualizer is the exception: it only
  needs the latest sound, so the window does that work itself.
- **The mix and reference use the same analyser.** Comparing a song with itself
  shows less than 0.1 dB of difference in every band.
- **Advice does not flicker.** Problems must last long enough to matter, and a
  rule that has fired only clears once the problem is clearly gone.

## Accuracy and testing

The tests generate the sine-based signals described by the EBU and check them
against its published tolerances:

| Measurement | Cases checked | Tolerance |
|---|---|---|
| Loudness (EBU Tech 3341) | 1 to 5, 9, 10, 12, 13 | +/-0.1 LU |
| True peak (EBU Tech 3341) | 15 to 19 | +0.2/-0.4 dB |
| Loudness range (EBU Tech 3342) | 1 to 4 | +/-1 LU |

Every push is built on a clean Mac, tested, and validated with Apple's `auval`
and [pluginval](https://github.com/Tracktion/pluginval) at its highest strictness.

**CPU:** on an Apple silicon Mac with a 128-sample buffer, the audio code uses
about 0.6% of the available time at 48 kHz and 0.8% at 96 kHz. Measure your own
with `MixVisualizerTests --benchmark`. Drawing the graph on a Retina screen takes 4 to 6 ms a
frame at the default size. If it ever takes longer, the frame rate drops so that
Logic's own windows stay responsive.

## Known limits

- The official EBU audio files have not been run. The cases that need them (real
  programme material and some true peak files) are untested, and so are the live
  maximum cases, 11 and 14.
- The advice thresholds are sensible starting points tested with generated audio,
  not yet tuned on a large set of real mixes.
- Bar numbers assume one time signature for the whole song.
- The timeline covers the first hour. References can be up to 10 minutes long.
- Mono and stereo only. macOS only.

## Ideas for later

Comparing saved mix versions, phone and car playback previews, a corrective EQ and
limiter, and finding tracks that clash with each other.

## License

[GNU AGPLv3](LICENSE). Mix Visualizer uses [JUCE](https://juce.com) under the same license.
