// Apollo Trinity - transpose (drop / raise tuning).
// Time-domain shifter: a read head moving through a delay line at the new pitch, with splice points
// chosen by cross-correlation and long crossfades. Because it resamples, every partial of a chord moves
// by exactly the same ratio, so chords and low strings stay in tune.
#pragma once
#include "MultiVoicer.h"

namespace apollo
{
class Transposer
{
public:
    void prepare (double sampleRate, bool highQuality)
    {
        line.prepare ((int) (0.12 * sampleRate));
        if (highQuality) voice.prepare (sampleRate, &line, 12.0, 6.0, 24.0, 14.0);   // smoother splices, a little more delay
        else             voice.prepare (sampleRate, &line, 6.0, 5.0, 24.0, 12.0);
        reset();
    }
    void reset() { line.reset(); voice.reset(); }
    void setSemitones (float st) noexcept { voice.setSemitones (st); }
    int latency() const noexcept { return voice.nominalDelay(); }
    inline float process (float x) noexcept { line.push (x); return voice.process(); }
private:
    DelayLine line; PitchVoice voice;
};
} // namespace apollo
