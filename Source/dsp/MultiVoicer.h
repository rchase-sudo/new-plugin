// Apollo Trinity - Multi Voicer: adds up to two pitch-shifted harmony voices.
// Time-domain shifter: a moving read head on a delay line; whenever the head has to
// jump, the jump distance is chosen by cross-correlation so the splice lands
// period-aligned (keeps single notes and simple intervals free of the usual warble).
#pragma once
#include "Common.h"

namespace apollo
{
inline int juce_max_int (int a, int b) noexcept { return a > b ? a : b; }

class PitchVoice
{
public:
    void prepare (double sampleRate, const DelayLine* shared, double xfMs = 5.0, double lagMinMs = 9.0, double lagMaxMs = 27.0, double winMs = 10.0)
    {
        fs = sampleRate; line = shared;
        xfLen   = (int) (0.001 * xfMs * fs);
        lagMin  = (int) (0.001 * lagMinMs * fs);
        lagMax  = (int) (0.001 * lagMaxMs * fs);
        winLen  = (int) (0.001 * winMs * fs);
        reset();
    }
    int nominalDelay() const noexcept { return (lagMin + lagMax) / 2; }
    void reset() noexcept { dA = (float) lagMax; dB = dA; xf = 0; }
    void setSemitones (float st) noexcept { ratio = std::pow (2.0f, st / 12.0f); }

    /** Call after the shared line has been pushed for this sample. */
    inline float process() noexcept
    {
        const float step = 1.0f - ratio;        // delay growth per sample
        if (std::abs (step) < 1.0e-5f)
            return line->at (lagMin);           // unison: fixed short delay (doubling)

        dA += step;
        float out;
        if (xf > 0)
        {
            dB += step;
            const float t = (float) xf / (float) xfLen;      // 1 -> 0 : old -> new
            out = t * line->readHermite (dA) + (1.0f - t) * line->readHermite (dB);
            if (--xf == 0) dA = dB;
        }
        else
        {
            out = line->readHermite (dA);
            const float margin = std::abs (step) * (float) (xfLen + 2) + 3.0f;
            if (step < 0.0f && dA < margin)                              splice (dA, +1, margin);   // pitch up: jump back in time
            else if (step > 0.0f && dA > (float) lagMax + margin + 4.0f) splice (dA, -1, margin);   // pitch down: jump forward
        }
        return out;
    }

private:
    void splice (float d, int dir, float margin) noexcept
    {
        // when pitching up the new head must not run out of buffer during the crossfade
        const int minLag = dir > 0 ? juce_max_int (lagMin, (int) std::ceil (2.0f * margin - d) + 2) : lagMin;
        const int maxLag = juce_max_int (lagMax, minLag + 2);
        // compare the audio just behind the current read head with candidates one "lag" away
        const int d0 = (int) d;
        float bestScore = -1.0e9f; int bestLag = minLag;
        float refE = 1.0e-9f;
        for (int k = 0; k < winLen; k += 2) { const float a = line->at (d0 + k); refE += a * a; }
        for (int lag = minLag; lag <= maxLag; lag += 2)
        {
            const int c0 = d0 + dir * lag;
            if (c0 < 2) break;
            float num = 0.0f, e = 1.0e-9f;
            for (int k = 0; k < winLen; k += 2)
            {
                const float a = line->at (d0 + k), b = line->at (c0 + k);
                num += a * b; e += b * b;
            }
            const float score = num / std::sqrt (e * refE);
            if (score > bestScore) { bestScore = score; bestLag = lag; }
        }
        // refine +/-1 sample
        int refined = bestLag; float best = -1.0e9f;
        for (int lag = juce_max_int (minLag, bestLag - 1); lag <= bestLag + 1; ++lag)
        {
            const int c0 = d0 + dir * lag; if (c0 < 2) continue;
            float num = 0.0f, e = 1.0e-9f;
            for (int k = 0; k < winLen; ++k) { const float b = line->at (c0 + k); num += line->at (d0 + k) * b; e += b * b; }
            const float score = num / std::sqrt (e);
            if (score > best) { best = score; refined = lag; }
        }
        dB = d + (float) (dir * refined);
        if (dB < margin) dB = margin;
        xf = xfLen;
    }

    double fs = 48000.0; const DelayLine* line = nullptr;
    float ratio = 1.0f, dA = 512.0f, dB = 512.0f; int xf = 0, xfLen = 240, lagMin = 432, lagMax = 1296, winLen = 480;
};

class MultiVoicer
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; line.prepare ((int) (0.12 * fs));
        for (auto& v : voices) v.prepare (fs, &line);
        for (auto& s : lvl) s.prepare (fs, 30.0f);
        dry.prepare (fs, 30.0f); aa.setLowpass (std::min (7000.0, fs * 0.2), 0.7071, fs);
        reset();
    }
    void reset() noexcept { line.reset(); for (auto& v : voices) v.reset(); aa.reset(); }
    void set (float dryLevel, float semi1, float level1, float semi2, float level2) noexcept
    {
        dry.set (dryLevel);
        voices[0].setSemitones (semi1); lvl[0].set (level1);
        voices[1].setSemitones (semi2); lvl[1].set (level2);
    }
    inline float process (float x) noexcept
    {
        line.push (x);
        float wet = 0.0f;
        for (int i = 0; i < 2; ++i)
        {
            const float g = lvl[(size_t) i].next();
            if (g > 1.0e-4f || lvl[(size_t) i].target > 1.0e-4f) wet += g * voices[(size_t) i].process();
        }
        return dry.next() * x + (float) aa.process (wet);
    }
private:
    double fs = 48000.0; DelayLine line; std::array<PitchVoice, 2> voices; std::array<Smooth, 2> lvl; Smooth dry; Biquad aa;
};
} // namespace apollo
