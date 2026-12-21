// Shared tuner: reads the decimated input the audio thread publishes and keeps the detected pitch,
// so the desktop tuner and the iPad remote show the same thing.
#pragma once
#include <juce_events/juce_events.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include "dsp/PitchDetector.h"

namespace apollo
{
class TunerEngine final : private juce::Timer
{
public:
    TunerEngine (std::atomic<bool>& activeFlag, juce::AbstractFifo& f, std::vector<float>& d, std::function<double()> rateFn)
        : active (activeFlag), fifo (f), data (d), rate (std::move (rateFn)) { startTimerHz (30); }
    ~TunerEngine() override { stopTimer(); }
    /** Detected pitch in Hz, 0 when nothing is ringing. */
    std::atomic<float> hz { 0.0f };
private:
    void timerCallback() override
    {
        int s1, n1, s2, n2;
        const int ready = fifo.getNumReady();
        fifo.prepareToRead (ready, s1, n1, s2, n2);
        const bool on = active.load();
        if (on)
        {
            const double r = rate();
            if (n1 > 0) det.push (data.data() + s1, n1, r);
            if (n2 > 0) det.push (data.data() + s2, n2, r);
        }
        fifo.finishedRead (n1 + n2);
        if (! on) { hz.store (0.0f); hold = 0; return; }
        const float f = det.detect();
        if (f > 0.0f) { hz.store (f); hold = 14; }
        else if (hold > 0 && --hold == 0) hz.store (0.0f);
    }
    std::atomic<bool>& active; juce::AbstractFifo& fifo; std::vector<float>& data; std::function<double()> rate;
    PitchDetector det; int hold = 0;
};
} // namespace apollo
