// Apollo Nexus - additional effect models (on top of the shared Trinity DSP).
#pragma once
#include "../dsp/Common.h"
#include "../dsp/MultiVoicer.h"
#include <juce_core/juce_core.h>

namespace apollo
{
/** Phaser: 4 / 8 first-order all-pass stages swept by an LFO, with feedback (Phase 90 / Small Stone style). */
class Phaser
{
public:
    void prepare (double sampleRate) { fs = sampleRate; mixS.prepare (fs); reset(); }
    void reset() noexcept { for (auto& ch : z) for (auto& v : ch) v = 0.0f; fbL = fbR = 0.0f; phase = 0.0; }
    void set (float rateHz, float depth, float feedback, float mix, int stagesCount) noexcept
    { inc = rateHz / fs; dep = depth; fb = feedback * 0.85f; mixS.set (mix); stages = stagesCount; }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        phase += inc; if (phase >= 1.0) phase -= 1.0;
        const float m = mixS.next();
        auto sweep = [&] (double ph) { const double l = 0.5 + 0.5 * std::sin (2.0 * kPi * ph);
            const double f = 180.0 * std::pow (16.0, (double) dep * l + (1.0 - (double) dep) * 0.35); return (float) ((1.0 - std::tan (kPi * f / fs)) / (1.0 + std::tan (kPi * f / fs))); };
        const float aL = sweep (phase), aR = sweep (phase + 0.18);
        auto run = [&] (float x, float a, float* zz, float& fbs) { float v = x + fbs * fb;
            for (int i = 0; i < stages; ++i) { const float y = -a * v + zz[i]; zz[i] = v + a * y; v = y; } fbs = v; return v; };
        const float wl = run (inL, aL, z[0], fbL), wr = run (inR, aR, z[1], fbR);
        outL = inL * (1.0f - 0.5f * m) + wl * 0.5f * m * 1.4f;
        outR = inR * (1.0f - 0.5f * m) + wr * 0.5f * m * 1.4f;
    }
private:
    double fs = 48000.0, phase = 0.0, inc = 0.0; float dep = 0.6f, fb = 0.3f, fbL = 0, fbR = 0, z[2][8] {}; int stages = 4; Smooth mixS;
};

/** Flanger: short modulated delay with feedback. */
class Flanger
{
public:
    void prepare (double sampleRate) { fs = sampleRate; for (auto& l : line) l.prepare ((int) (0.02 * fs)); mixS.prepare (fs); reset(); }
    void reset() noexcept { for (auto& l : line) l.reset(); fbL = fbR = 0.0f; phase = 0.0; }
    void set (float rateHz, float depth, float feedback, float mix) noexcept { inc = rateHz / fs; dep = depth; fb = feedback * 0.9f; mixS.set (mix); }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        phase += inc; if (phase >= 1.0) phase -= 1.0;
        const float m = mixS.next(), base = 0.0008f * (float) fs, sw = dep * 0.0045f * (float) fs;
        const float dL = base + sw * (0.5f + 0.5f * (float) std::sin (2.0 * kPi * phase));
        const float dR = base + sw * (0.5f + 0.5f * (float) std::sin (2.0 * kPi * (phase + 0.25)));
        line[0].push (inL + fbL * fb); line[1].push (inR + fbR * fb);
        fbL = line[0].readHermite (dL); fbR = line[1].readHermite (dR);
        outL = inL * (1.0f - 0.5f * m) + fbL * m * 0.7f; outR = inR * (1.0f - 0.5f * m) + fbR * m * 0.7f;
    }
private:
    double fs = 48000.0, phase = 0.0, inc = 0.0; float dep = 0.5f, fb = 0.4f, fbL = 0, fbR = 0; DelayLine line[2]; Smooth mixS;
};

/** Tremolo: smooth (opto) to choppy (square) amplitude modulation, optional stereo (panning) mode. */
class Tremolo
{
public:
    void prepare (double sampleRate) { fs = sampleRate; depthS.prepare (fs); reset(); }
    void reset() noexcept { phase = 0.0; }
    void set (float rateHz, float depth, float shape, bool stereo) noexcept { inc = rateHz / fs; depthS.set (depth); shp = shape; pan = stereo; }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        phase += inc; if (phase >= 1.0) phase -= 1.0;
        auto wave = [&] (double ph) { const double s = std::sin (2.0 * kPi * ph); const double k = 1.0 + 30.0 * (double) shp * (double) shp;
            return (float) (0.5 + 0.5 * std::tanh (k * s) / std::tanh (k)); };
        const float d = depthS.next();
        const float gL = 1.0f - d * wave (phase), gR = 1.0f - d * wave (pan ? phase + 0.5 : phase);
        outL = inL * gL; outR = inR * gR;
    }
private:
    double fs = 48000.0, phase = 0.0, inc = 0.0; float shp = 0.2f; bool pan = false; Smooth depthS;
};

/** Vibrato: pitch wobble from a modulated delay (no dry signal). */
class Vibrato
{
public:
    void prepare (double sampleRate) { fs = sampleRate; for (auto& l : line) l.prepare ((int) (0.02 * fs)); reset(); }
    void reset() noexcept { for (auto& l : line) l.reset(); phase = 0.0; }
    void set (float rateHz, float depth) noexcept { inc = rateHz / fs; dep = depth; }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        phase += inc; if (phase >= 1.0) phase -= 1.0;
        const float d = 0.002f * (float) fs + dep * 0.0025f * (float) fs * (0.5f + 0.5f * (float) std::sin (2.0 * kPi * phase));
        line[0].push (inL); line[1].push (inR);
        outL = line[0].readHermite (d); outR = line[1].readHermite (d);
    }
private:
    double fs = 48000.0, phase = 0.0, inc = 0.0; float dep = 0.4f; DelayLine line[2];
};

/** Tape / analog delay: repeats get darker and saturated, with wow & flutter (tape) or BBD-style softness (analog). */
class TapeDelay
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (auto& l : line) l.prepare ((int) (2.1 * fs));
        timeS.prepare (fs, 250.0f); mixS.prepare (fs); reset();
    }
    void reset() noexcept { for (auto& l : line) l.reset(); for (auto& f : lp) f.reset(); for (auto& f : hp) f.reset(); wow = flut = 0.0; fbL = fbR = 0.0f; }
    void set (float timeMs, float feedback, float mix, float age, float wowFlutter, bool analog) noexcept
    {
        timeS.set (timeMs * 0.001f * (float) fs); fb = feedback; mixS.set (mix); wf = wowFlutter; isAnalog = analog;
        const double fc = (analog ? 2600.0 : 4200.0) * std::pow (0.35, (double) age);
        for (auto& f : lp) f.setCutoff (fc, fs);
        for (auto& f : hp) f.setCutoff (analog ? 90.0 : 140.0, fs);
    }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        wow += 2.0 * kPi * 0.55 / fs; flut += 2.0 * kPi * 6.3 / fs;
        if (wow > 2.0 * kPi) wow -= 2.0 * kPi; if (flut > 2.0 * kPi) flut -= 2.0 * kPi;
        const float mod = (float) (wf * (0.0022 * std::sin (wow) + 0.0004 * std::sin (flut)) * fs);
        const float d = juce::jlimit (8.0f, (float) (2.0 * fs), timeS.next() + mod);
        const float m = mixS.next();
        const float yl = line[0].readHermite (d), yr = line[1].readHermite (d * 1.012f);
        auto sat = [&] (float x) { return isAnalog ? std::tanh (x * 1.1f) / 1.1f : x / (1.0f + 0.35f * std::abs (x)); };
        fbL = sat ((float) lp[0].lp (hp[0].hp ((double) yl))); fbR = sat ((float) lp[1].lp (hp[1].hp ((double) yr)));
        line[0].push (inL + fbL * fb); line[1].push (inR + fbR * fb);
        outL = inL + m * yl; outR = inR + m * yr;
    }
private:
    double fs = 48000.0, wow = 0.0, flut = 0.0; float fb = 0.4f, wf = 0.5f, fbL = 0, fbR = 0; bool isAnalog = false;
    DelayLine line[2]; OnePole lp[2], hp[2]; Smooth timeS, mixS;
};

/** Spring reverb: dispersive all-pass chains give the "boing" chirp, a long delay loop the drip and decay. */
class SpringReverb
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (int t = 0; t < 2; ++t) { loop[t].prepare ((int) (0.09 * fs)); for (auto& a : ap[t]) a.prepare (8); }
        mixS.prepare (fs); hp.setCutoff (300.0, fs); for (auto& f : lp) f.setCutoff (4200.0, fs); reset();
    }
    void reset() noexcept { for (int t = 0; t < 2; ++t) { loop[t].reset(); for (auto& a : ap[t]) a.reset(); lp[t].reset(); } hp.reset(); }
    void set (float decay, float tone, float mix) noexcept
    {
        fb = 0.55f + 0.42f * decay; mixS.set (mix);
        for (auto& f : lp) f.setCutoff (1800.0 * std::pow (3.5, (double) tone), fs);
    }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        const float x = (float) hp.hp (0.5 * (inL + inR));
        const int len[2] { (int) (0.0371 * fs), (int) (0.0433 * fs) };
        float w[2];
        for (int t = 0; t < 2; ++t)
        {
            float v = x + fb * (float) lp[t].lp (loop[t].at (len[t]));
            for (int i = 0; i < kStages; ++i)        // stretched all-passes: high frequencies arrive late -> chirp
            {
                const float d = ap[t][i].at (1), a = 0.62f;
                const float y = -a * v + d; ap[t][i].push (v + a * y); v = y;
            }
            loop[t].push (v);
            w[t] = v;
        }
        const float m = mixS.next();
        outL = inL + m * 0.9f * w[0]; outR = inR + m * 0.9f * w[1];
    }
private:
    static constexpr int kStages = 24;
    double fs = 48000.0; float fb = 0.8f; DelayLine loop[2], ap[2][kStages]; OnePole hp, lp[2]; Smooth mixS;
};

/** Fuzz (Big Muff-style: two cascaded clipping stages with a mid-scooped tone control). */
class Fuzz
{
public:
    void prepare (double sampleRate) { fs = sampleRate; inHp.setCutoff (40.0, fs); hp1.setCutoff (120.0, fs); toneLp.setCutoff (700.0, fs); toneHp.setCutoff (1200.0, fs); out.setCutoff (9000.0, fs); }
    void reset() noexcept { inHp.reset(); hp1.reset(); toneLp.reset(); toneHp.reset(); out.reset(); }
    void set (float sustain, float tone, float level) noexcept { g = 4.0 + 600.0 * (double) sustain * (double) sustain; t = tone; lvl = 1.2 * (double) level * (double) level; }
    inline float process (float x) noexcept
    {
        double v = inHp.hp ((double) x) * g;
        v = std::tanh (v); v = hp1.hp (v) * 12.0; v = std::tanh (v * 1.5) * 0.8;
        const double y = (1.0 - t) * toneLp.lp (v) + t * toneHp.hp (v);
        return (float) (out.lp (y) * lvl * 1.6);
    }
private:
    double fs = 48000.0, g = 40.0, t = 0.5, lvl = 0.5; OnePole inHp, hp1, toneLp, toneHp, out;
};

/** Distortion (RAT-style: op-amp gain with hard silicon clipping and a filter knob). */
class Distortion
{
public:
    void prepare (double sampleRate) { fs = sampleRate; inHp.setCutoff (60.0, fs); gbw.setCutoff (8000.0, fs); filt.setCutoff (5000.0, fs); }
    void reset() noexcept { inHp.reset(); gbw.reset(); filt.reset(); }
    void set (float dist, float filter, float level) noexcept
    {
        g = 2.0 + 1100.0 * (double) dist * (double) dist;
        gbw.setCutoff (juce::jlimit (1500.0, 20000.0, 1.0e6 / g), fs);     // op-amp loses treble at high gain
        filt.setCutoff (12000.0 * std::pow (0.04, (double) filter), fs);
        lvl = 1.2 * (double) level * (double) level;
    }
    inline float process (float x) noexcept
    {
        double v = gbw.lp (inHp.hp ((double) x) * g);
        v = juce::jlimit (-1.0, 1.0, v * 0.9) * 0.6 + 0.4 * std::tanh (v);
        return (float) (filt.lp (v) * lvl * 0.9);
    }
private:
    double fs = 48000.0, g = 40.0, lvl = 0.5; OnePole inHp, gbw, filt;
};

/** Clean boost with a treble/bass tilt. */
class Boost
{
public:
    void prepare (double sampleRate) { fs = sampleRate; tilt.setHighShelf (900.0, 0.0, fs); }
    void reset() noexcept { tilt.reset(); }
    void set (float gainDb, float tone) noexcept { g = std::pow (10.0, gainDb / 20.0); tilt.setHighShelf (900.0, -9.0 + 18.0 * (double) tone, fs); }
    inline float process (float x) noexcept { return (float) std::tanh (tilt.process ((double) x * g) * 0.9) / 0.9f; }
private:
    double fs = 48000.0, g = 2.0; Biquad tilt;
};

/** Wah: resonant band-pass swept by a pedal position or by the playing dynamics (auto-wah). */
class Wah
{
public:
    void prepare (double sampleRate) { fs = sampleRate; env.setCutoff (8.0, fs); posS.prepare (fs, 25.0f); reset(); }
    void reset() noexcept { s1 = s2 = 0.0; env.reset(); }
    void set (float position, float q, float autoAmt, float mix) noexcept { posS.set (position); res = 1.5 + 8.0 * q; aut = autoAmt; mx = mix; }
    inline float process (float x) noexcept
    {
        const double e = env.lp (std::abs ((double) x)) * 6.0;
        const double p = juce::jlimit (0.0, 1.0, (double) posS.next() + aut * e);
        const double f = 380.0 * std::pow (2200.0 / 380.0, p);
        const double g = std::tan (kPi * f / fs), k = 1.0 / res;
        const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1;
        const double v1 = a1 * s1 + a2 * ((double) x - s2), v2 = s2 + g * v1;
        s1 = 2.0 * v1 - s1; s2 = 2.0 * v2 - s2;
        const double wah = 0.55 * v2 + 2.6 * k * v1;           // resonant low-pass + peak, like the inductor wah
        return (float) ((1.0 - mx) * x + mx * wah);
    }
private:
    double fs = 48000.0, s1 = 0, s2 = 0, res = 5, aut = 0, mx = 1; OnePole env; Smooth posS;
};

/** Parametric EQ: low cut, low shelf, mid peak (sweepable), high shelf, high cut. */
class ParamEQ
{
public:
    void prepare (double sampleRate) { fs = sampleRate; set (80.0f, 0, 800, 0, 1, 0, 9000); }
    void reset() noexcept { for (auto& b : bq) b.reset(); }
    void set (float lowCut, float lowDb, float midHz, float midDb, float midQ, float highDb, float highCut) noexcept
    {
        bq[0].setHighpass (lowCut, 0.707, fs); bq[1].setLowShelf (120.0, lowDb, fs); bq[2].setPeak (midHz, midQ, midDb, fs);
        bq[3].setHighShelf (4000.0, highDb, fs); bq[4].setLowpass (highCut, 0.707, fs);
    }
    inline float process (float x) noexcept { double v = x; for (auto& b : bq) v = b.process (v); return (float) v; }
private:
    double fs = 48000.0; Biquad bq[5];
};

/** Octaver: one octave down and/or up voices from the period-aligned pitch shifter, blended with the dry note. */
class Octaver
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; line.prepare ((int) (0.1 * fs));
        down.prepare (fs, &line, 8.0, 6.0, 28.0, 14.0); down.setSemitones (-12.0f);
        up.prepare (fs, &line, 8.0, 6.0, 28.0, 14.0); up.setSemitones (12.0f);
        lp.setCutoff (1800.0, fs);
    }
    void reset() noexcept { line.reset(); down.reset(); up.reset(); lp.reset(); }
    void set (float dry, float lower, float upper) noexcept { d = dry; lo = lower; hi = upper; }
    inline float process (float x) noexcept
    {
        line.push (x);
        const float dn = (float) lp.lp ((double) down.process());
        return d * x + lo * 1.2f * dn + hi * 0.8f * up.process();
    }
private:
    double fs = 48000.0; float d = 1, lo = 0.6f, hi = 0; DelayLine line; PitchVoice down, up; OnePole lp;
};
} // namespace apollo
