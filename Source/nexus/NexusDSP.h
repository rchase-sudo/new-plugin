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

/** Rotary speaker: horn and drum spin at different speeds with Doppler pitch wobble and amplitude swirl;
    the speed switch ramps up and down like the real motors. */
class Rotary
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; for (auto& l : line) l.prepare ((int) (0.01 * fs));
        xl.setCutoff (800.0, fs); xh.setCutoff (800.0, fs); mixS.prepare (fs); reset();
    }
    void reset() noexcept { for (auto& l : line) l.reset(); xl.reset(); xh.reset(); ph = pd = 0.0; hornHz = 0.8; drumHz = 0.7; }
    void set (bool fast, float depth, float mix) noexcept { tgtHorn = fast ? 6.7 : 0.8; tgtDrum = fast ? 5.7 : 0.66; dep = depth; mixS.set (mix); }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        hornHz += (tgtHorn - hornHz) * (1.0 / (0.9 * fs)); drumHz += (tgtDrum - drumHz) * (1.0 / (2.8 * fs));   // drum is heavier
        ph += hornHz / fs; if (ph >= 1.0) ph -= 1.0; pd += drumHz / fs; if (pd >= 1.0) pd -= 1.0;
        const float in = 0.5f * (inL + inR);
        const float lo = (float) xl.lp ((double) in), hi = (float) xh.hp ((double) in);
        line[0].push (hi); line[1].push (lo);
        const float sh = (float) std::sin (2.0 * kPi * ph), ch = (float) std::cos (2.0 * kPi * ph);
        const float sd = (float) std::sin (2.0 * kPi * pd);
        const float base = 0.0012f * (float) fs, sw = dep * 0.0007f * (float) fs;
        const float hL = line[0].readHermite (base + sw * sh) * (1.0f + 0.45f * dep * ch);
        const float hR = line[0].readHermite (base - sw * sh) * (1.0f - 0.45f * dep * ch);
        const float d = line[1].readHermite (base + 0.4f * sw * sd) * (1.0f + 0.25f * dep * sd);
        const float m = mixS.next();
        outL = inL * (1.0f - m) + m * (hL + d); outR = inR * (1.0f - m) + m * (hR + d);
    }
private:
    double fs = 48000.0, ph = 0, pd = 0, hornHz = 0.8, drumHz = 0.7, tgtHorn = 0.8, tgtDrum = 0.66; float dep = 0.7f;
    DelayLine line[2]; OnePole xl, xh; Smooth mixS;
};

/** Uni-Vibe: four staggered phase stages driven by a lamp-like (lopsided) LFO. Chorus mode mixes in the dry signal. */
class UniVibe
{
public:
    void prepare (double sampleRate) { fs = sampleRate; lamp.setCutoff (9.0, fs); reset(); }
    void reset() noexcept { for (auto& ch : z) for (auto& v : ch) v = 0.0f; phase = 0.0; lamp.reset(); }
    void set (float rateHz, float depth, bool chorusMode) noexcept { inc = rateHz / fs; dep = depth; chorus = chorusMode; }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        phase += inc; if (phase >= 1.0) phase -= 1.0;
        const double raw = 0.5 + 0.5 * std::sin (2.0 * kPi * phase);
        const double l = lamp.lp (raw * raw);                                     // bulb brightens fast, dims slowly
        static const double centre[4] { 78.0, 240.0, 640.0, 2300.0 };              // the four staggered capacitors
        float a[4];
        for (int i = 0; i < 4; ++i) { const double f = centre[i] * std::pow (5.5, (double) dep * l); const double t = std::tan (kPi * std::min (f, fs * 0.45) / fs); a[i] = (float) ((1.0 - t) / (1.0 + t)); }
        auto run = [&] (float x, float* zz) { float v = x; for (int i = 0; i < 4; ++i) { const float y = -a[i] * v + zz[i]; zz[i] = v + a[i] * y; v = y; } return v; };
        const float wl = run (inL, z[0]), wr = run (inR, z[1]);
        if (chorus) { outL = 0.6f * (inL + wl); outR = 0.6f * (inR + wr); } else { outL = wl; outR = wr; }
    }
private:
    double fs = 48000.0, phase = 0.0, inc = 0.0; float dep = 0.7f, z[2][4] {}; bool chorus = true; OnePole lamp;
};

/** Auto swell: every new note fades in (violin-style volume swells without touching the knob). */
class AutoSwell
{
public:
    void prepare (double sampleRate) { fs = sampleRate; env.setCutoff (30.0, fs); reset(); }
    void reset() noexcept { env.reset(); gain = 0.0f; armed = true; }
    void set (float attackMs, float sensitivityDb) noexcept { rise = 1.0f / (0.001f * attackMs * (float) fs); onThr = dbToGain (sensitivityDb); offThr = onThr * 0.45f; }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        const float e = (float) env.lp (std::abs (0.5 * (inL + inR))) * 1.6f;
        if (e < offThr) { armed = true; gain = std::max (0.0f, gain - 6.0f / (float) fs); }
        else if (armed && e > onThr) { armed = false; gain = 0.0f; }
        if (! armed) gain = std::min (1.0f, gain + rise);
        const float g = gain * gain * (3.0f - 2.0f * gain);
        outL = inL * g; outR = inR * g;
    }
private:
    double fs = 48000.0; OnePole env; float gain = 0, rise = 0.001f, onThr = 0.02f, offThr = 0.01f; bool armed = true;
};

/** Reverse delay: each slice of what you play comes back played backwards. */
class ReverseDelay
{
public:
    void prepare (double sampleRate) { fs = sampleRate; for (auto& l : line) l.prepare ((int) (4.2 * fs)); mixS.prepare (fs); reset(); }
    void reset() noexcept { for (auto& l : line) l.reset(); pos = 0; fbL = fbR = 0.0f; }
    void set (float timeMs, float feedback, float mix) noexcept { len = juce::jlimit (256, (int) (2.0 * fs), (int) (timeMs * 0.001 * fs)); fb = feedback; mixS.set (mix); }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        line[0].push (inL + fbL * fb); line[1].push (inR + fbR * fb);
        // two read heads running backwards half a slice apart, crossfaded with a triangle window
        if (++pos >= len) pos = 0;
        const int p2 = (pos + len / 2) % len;
        auto win = [&] (int p) { const float t = (float) p / (float) len; return 1.0f - std::abs (2.0f * t - 1.0f); };
        const float w1 = win (pos), w2 = win (p2);
        const float yl = line[0].at (2 * pos) * w1 + line[0].at (2 * p2) * w2;
        const float yr = line[1].at (2 * pos) * w1 + line[1].at (2 * p2) * w2;
        fbL = yl; fbR = yr;
        const float m = mixS.next();
        outL = inL * (1.0f - 0.4f * m) + m * yl; outR = inR * (1.0f - 0.4f * m) + m * yr;
    }
private:
    double fs = 48000.0; int len = 24000, pos = 0; float fb = 0.2f, fbL = 0, fbR = 0; DelayLine line[2]; Smooth mixS;
};

/** Dual delay: independent left and right delay times, with cross-feedback for rhythmic patterns. */
class DualDelay
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; for (auto& l : line) l.prepare ((int) (2.1 * fs));
        tL.prepare (fs, 120.0f); tR.prepare (fs, 120.0f); mixS.prepare (fs); for (auto& f : lp) f.setCutoff (6000.0, fs); reset();
    }
    void reset() noexcept { for (auto& l : line) l.reset(); for (auto& f : lp) f.reset(); }
    void set (float leftMs, float rightMs, float feedback, float cross, float mix) noexcept
    { tL.set (leftMs * 0.001f * (float) fs); tR.set (rightMs * 0.001f * (float) fs); fb = feedback; cr = cross; mixS.set (mix); }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        const float yl = line[0].readHermite (juce::jlimit (8.0f, (float) (2.0 * fs), tL.next()));
        const float yr = line[1].readHermite (juce::jlimit (8.0f, (float) (2.0 * fs), tR.next()));
        const float fl = (float) lp[0].lp ((double) yl), fr = (float) lp[1].lp ((double) yr);
        line[0].push (inL + fb * ((1.0f - cr) * fl + cr * fr));
        line[1].push (inR + fb * ((1.0f - cr) * fr + cr * fl));
        const float m = mixS.next();
        outL = inL + m * yl; outR = inR + m * yr;
    }
private:
    double fs = 48000.0; float fb = 0.35f, cr = 0.0f; DelayLine line[2]; OnePole lp[2]; Smooth tL, tR, mixS;
};

/** Looper: record, play, overdub, up to 60 seconds, stereo. */
class Looper
{
public:
    enum State { stopped = 0, recording = 1, playing = 2, overdubbing = 3 };
    void prepare (double sampleRate) { fs = sampleRate; cap = (int) (60.0 * fs); for (auto& b : buf) b.assign ((size_t) cap, 0.0f); reset(); lvl.prepare (fs); fade.prepare (fs, 6.0f); }
    void reset() noexcept { len = 0; pos = 0; state = stopped; }
    int getState() const noexcept { return state; }
    /** want: the state the switch asks for; clear wipes the loop. */
    void set (int want, bool clear, float level) noexcept
    {
        lvl.set (level);
        if (clear) { if (! cleared) { len = 0; pos = 0; state = stopped; cleared = true; } return; }
        cleared = false;
        if (want == state) return;
        if (want == recording) { len = 0; pos = 0; state = recording; }
        else if (want == playing) { if (state == recording) { len = pos; pos = 0; } if (len > 0) { if (state == stopped) pos = 0; state = playing; } else state = stopped; }
        else if (want == overdubbing) { if (state == recording) { len = pos; pos = 0; } state = len > 0 ? overdubbing : recording; }
        else state = stopped;
    }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        float pl = 0.0f, pr = 0.0f;
        if (state == recording)
        {
            if (pos < cap) { buf[0][(size_t) pos] = inL; buf[1][(size_t) pos] = inR; ++pos; }
            else { len = cap; pos = 0; state = playing; }
        }
        else if ((state == playing || state == overdubbing) && len > 0)
        {
            pl = buf[0][(size_t) pos]; pr = buf[1][(size_t) pos];
            if (state == overdubbing) { buf[0][(size_t) pos] = pl * 0.98f + inL; buf[1][(size_t) pos] = pr * 0.98f + inR; }
            if (++pos >= len) pos = 0;
        }
        fade.set (state == playing || state == overdubbing ? 1.0f : 0.0f);
        const float g = lvl.next() * fade.next();
        outL = inL + g * pl; outR = inR + g * pr;
    }
    float progress() const noexcept { return len > 0 ? (float) pos / (float) len : 0.0f; }
private:
    double fs = 48000.0; int cap = 0, len = 0, pos = 0, state = stopped; bool cleared = false;
    std::vector<float> buf[2]; Smooth lvl, fade;
};

/** Bit crusher: lower bit depth and sample rate for lo-fi grit. */
class BitCrusher
{
public:
    void prepare (double sampleRate) { fs = sampleRate; mixS.prepare (fs); reset(); }
    void reset() noexcept { hold[0] = hold[1] = 0.0f; count = 0.0; }
    void set (float bits, float rateHz, float mix) noexcept { steps = std::pow (2.0f, bits) * 0.5f; step = (double) rateHz / fs; mixS.set (mix); }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        count += step;
        if (count >= 1.0) { count -= 1.0; hold[0] = std::round (inL * steps) / steps; hold[1] = std::round (inR * steps) / steps; }
        const float m = mixS.next();
        outL = inL + m * (hold[0] - inL); outR = inR + m * (hold[1] - inR);
    }
private:
    double fs = 48000.0, step = 0.25, count = 0.0; float steps = 128.0f, hold[2] {}; Smooth mixS;
};

/** Ring modulator: multiplies your signal with a sine for bell-like, robotic tones. */
class RingMod
{
public:
    void prepare (double sampleRate) { fs = sampleRate; mixS.prepare (fs); phase = 0.0; }
    void reset() noexcept { phase = 0.0; }
    void set (float freqHz, float mix) noexcept { inc = (double) freqHz / fs; mixS.set (mix); }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        phase += inc; if (phase >= 1.0) phase -= 1.0;
        const float c = (float) std::sin (2.0 * kPi * phase), m = mixS.next();
        outL = inL + m * (inL * c - inL); outR = inR + m * (inR * c - inR);
    }
private:
    double fs = 48000.0, phase = 0.0, inc = 0.01; Smooth mixS;
};

/** Optical compressor (LA-2A style): smooth, program-dependent release from a fast and a slow cell. */
class OptoComp
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() noexcept { fast = slow = 0.0f; }
    void set (float reduction, float gainDb, float mix) noexcept { thr = dbToGain (-6.0f - 34.0f * reduction); makeup = dbToGain (gainDb); mx = mix; }
    inline float process (float x) noexcept
    {
        const float d = std::abs (x);
        const float over = d > thr ? d / thr : 1.0f;
        const float target = 20.0f * std::log10 (over) * 0.72f;             // dB of gain reduction wanted (soft ~3.5:1)
        const float aA = 1.0f - std::exp (-1.0f / (0.010f * (float) fs));
        const float rF = 1.0f - std::exp (-1.0f / (0.060f * (float) fs)), rS = 1.0f - std::exp (-1.0f / (1.2f * (float) fs));
        fast += (target > fast ? aA : rF) * (target - fast);
        slow += (target > slow ? aA * 0.2f : rS) * (target - slow);
        const float gr = dbToGain (-(0.6f * fast + 0.4f * slow));
        return (1.0f - mx) * x + mx * x * gr * makeup;
    }
private:
    double fs = 48000.0; float fast = 0, slow = 0, thr = 0.1f, makeup = 1, mx = 1;
};

/** Treble booster (Rangemaster-style): germanium boost that pushes the upper mids into the amp. */
class TrebleBooster
{
public:
    void prepare (double sampleRate) { fs = sampleRate; hp.setCutoff (1800.0, fs); out.setCutoff (30.0, fs); }
    void reset() noexcept { hp.reset(); out.reset(); }
    void set (float boost, float range, float level) noexcept { g = 2.0 + 28.0 * (double) boost; hp.setCutoff (2600.0 * std::pow (0.12, (double) range), fs); lvl = 1.4 * (double) level * (double) level; }
    inline float process (float x) noexcept
    {
        const double v = hp.hp ((double) x) * g + 0.12;                     // germanium transistor: lopsided soft clip
        const double y = (v >= 0.0 ? std::tanh (v) : 0.6 * std::tanh (v / 0.6)) - std::tanh (0.12);
        return (float) (out.hp (y) * lvl);
    }
private:
    double fs = 48000.0, g = 10.0, lvl = 0.6; OnePole hp, out;
};

/** Octave fuzz (Octavia-style): full-wave rectified fuzz that adds an octave above, strongest past the 12th fret. */
class OctaveFuzz
{
public:
    void prepare (double sampleRate) { fs = sampleRate; inHp.setCutoff (120.0, fs); dc.setCutoff (30.0, fs); tone.setCutoff (4000.0, fs); }
    void reset() noexcept { inHp.reset(); dc.reset(); tone.reset(); }
    void set (float fuzz, float toneK, float level) noexcept { g = 6.0 + 220.0 * (double) fuzz * (double) fuzz; tone.setCutoff (900.0 * std::pow (9.0, (double) toneK), fs); lvl = 0.9 * (double) level * (double) level; }
    inline float process (float x) noexcept
    {
        const double v = inHp.hp ((double) x) * g;
        const double rect = dc.hp (std::abs (std::tanh (v)));                // rectifier doubles the frequency
        const double y = std::tanh (rect * 3.0 + 0.35 * std::tanh (v));
        return (float) (tone.lp (y) * lvl);
    }
private:
    double fs = 48000.0, g = 40.0, lvl = 0.5; OnePole inHp, dc, tone;
};
} // namespace apollo
