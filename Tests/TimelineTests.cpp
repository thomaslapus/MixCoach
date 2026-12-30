#include "MusicSignal.h"
#include "ProcessorHelpers.h"

class TimelineTests final : public juce::UnitTest
{
public:
    TimelineTests() : UnitTest ("Timeline") {}

    void runTest() override
    {
        MusicSignal signal;
        signal.seconds = 10.0;
        const auto loud = signal.create();
        signal.level = 0.05f;
        const auto quiet = signal.create();

        MixVisualizerProcessor processor;
        prepare (processor);
        FakePlayHead playHead;

        beginTest ("Fills one cell per second with bar numbers");
        play (processor, loud, &playHead);
        auto cells = processor.getTimeline();
        expectEquals (static_cast<int> (cells.size()), 10);
        expectEquals (cells[0].bar, 1);
        expectEquals (cells[2].bar, 2);
        expectEquals (cells[9].bar, 5);
        for (const auto& cell : cells)
            expect (! cell.isEmpty() && std::isfinite (cell.truePeak) && std::isfinite (cell.presence) && cell.correlation > 0.3f);

        beginTest ("Replaying a section replaces its readings and leaves the rest");
        playHead.seconds = 0;
        play (processor, quiet, &playHead);
        const auto replayed = processor.getTimeline();
        expect (replayed[8].truePeak < cells[8].truePeak - 10.0f);

        beginTest ("Starting later in the song leaves the gap empty");
        playHead.seconds = 20;
        play (processor, loud, &playHead);
        cells = processor.getTimeline();
        expectEquals (static_cast<int> (cells.size()), 30);
        expect (cells[15].isEmpty());
        expect (! cells[25].isEmpty());

        beginTest ("Ignores audio while the transport is stopped");
        playHead.seconds = 100;
        playHead.playing = false;
        play (processor, loud, &playHead);
        expectEquals (static_cast<int> (processor.getTimeline().size()), 30);

        beginTest ("Survives odd positions, and reset empties it");
        playHead.playing = true;
        for (const auto position : { -3.0, 3599.5, 1.0e12 })
        {
            playHead.seconds = position;
            play (processor, loud, &playHead);
        }
        expect (static_cast<int> (processor.getTimeline().size()) <= mixdsp::Timeline::capacity);
        processor.requestReset();
        expect (processor.getTimeline().empty());

        beginTest ("Uses elapsed time when the host has no transport");
        play (processor, loud);
        cells = processor.getTimeline();
        expectEquals (static_cast<int> (cells.size()), 10);
        expectEquals (cells[5].bar, 0);
    }
};

static TimelineTests timelineTests;
