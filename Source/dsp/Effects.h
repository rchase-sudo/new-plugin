// Apollo Trinity - EQ and time-based effects.
#pragma once
#include "Common.h"

namespace apollo
{
/** 9-band graphic EQ, +/-12 dB. */
class GraphicEQ
{
public:
    static constexpr int numBands = 9;
    static constexpr std::array<float, numBands> freqs { 62.5f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f };
    void prepare (double sampleRate) { fs = sampleRate; for (int i = 0; i < numBands; ++i) { gains[(size_t) i] = 999.0f; setBand (i, 0.0f); } reset(); }
    void reset() noexcept { for (auto& b : bands) b.reset(); }
    void setBand (int i, float db) noexcept
    {
        if (std::abs (db - gains[(size_t) i]) < 0.01f) return;
        gains[(size_t) i] = db;
        const double f = std::min ((double) freqs[(size_t) i], fs * 0.45);
        bands[(size_t) i].setPeak (f, 1.25, (double) db, fs);
    }
    inline float process (float x) noexcept
    {
        double s = x;
        for (auto& b : bands) s = b.process (s);
        return (float) s;
    }
private:
    double fs = 48000.0; std::array<Biquad, numBands> bands; std::array<float, numBands> gains {};
};

/** Stereo chorus (mono in, stereo out), BBD-flavoured. */
class Chorus
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; line.prepare ((int) (0.04 * fs)); toneL.setCutoff (7000.0, fs); toneR.setCutoff (7000.0, fs);
        mix.prepare (fs); depth.prepare (fs, 60.0f); reset();
    }
    void reset() noexcept { line.reset(); toneL.reset(); toneR.reset(); phase = 0.0; }
    void set (float rateHz, float depthK, float mixK) noexcept { inc = (double) rateHz / fs; depth.set (depthK); mix.set (mixK); }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        const float in = 0.5f * (inL + inR);
        line.push (in);
        phase += inc; if (phase >= 1.0) phase -= 1.0;
        const float d = depth.next(), m = mix.next();
        const float base = 0.0075f * (float) fs, sw = d * 0.0032f * (float) fs;
        const float lfoL = std::sin ((float) (2.0 * kPi * phase));
        const float lfoR = std::sin ((float) (2.0 * kPi * (phase + 0.25)));
        const float wl = (float) toneL.lp (line.readHermite (base + sw * lfoL));
        const float wr = (float) toneR.lp (line.readHermite (base + sw * lfoR));
        outL = inL * (1.0f - 0.3f * m) + wl * m * 0.8f;
        outR = inR * (1.0f - 0.3f * m) + wr * m * 0.8f;
    }
private:
    double fs = 48000.0, phase = 0.0, inc = 0.0; DelayLine line; OnePole toneL, toneR; Smooth mix, depth;
};

/** Stereo delay with filtered feedback and ping-pong. */
class Delay
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; const int n = (int) (2.1 * fs);
        l.prepare (n); r.prepare (n); time.prepare (fs, 90.0f); mix.prepare (fs); fb.prepare (fs);
        hpL.setCutoff (110.0, fs); hpR.setCutoff (110.0, fs); setTone (0.5f); reset();
    }
    void reset() noexcept { l.reset(); r.reset(); hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset(); time.snap (time.target); }
    void setTone (float k) noexcept { const double fc = 1200.0 * std::pow (10.0, (double) k); lpL.setCutoff (fc, fs); lpR.setCutoff (fc, fs); }
    void set (float timeMs, float feedback, float mixK, bool pingPong) noexcept
    {
        time.set (clampT (timeMs, 10.0f, 2000.0f) * 0.001f * (float) fs);
        fb.set (clampT (feedback, 0.0f, 0.95f)); mix.set (mixK); ping = pingPong;
    }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        const float t = time.next(), f = fb.next(), m = mix.next();
        const float dl = l.readLinear (t - 1.0f), dr = r.readLinear (t - 1.0f);
        const float fl = (float) lpL.lp (hpL.hp (dl)), fr = (float) lpR.lp (hpR.hp (dr));
        if (ping) { l.push (0.5f * (inL + inR) + fr * f); r.push (fl * f); }
        else      { l.push (inL + fl * f);               r.push (inR + fr * f); }
        outL = inL + m * fl; outR = inR + m * fr;
    }
private:
    double fs = 48000.0; DelayLine l, r; Smooth time, mix, fb; OnePole hpL, hpR, lpL, lpR; bool ping = false;
};

/** 8-line feedback delay network reverb with input diffusion. */
class Reverb
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        static const int base[N] { 1423, 1637, 1871, 2131, 2377, 2647, 2927, 3251 };   // samples @ 48k
        for (int i = 0; i < N; ++i) { len[i] = (int) (base[i] * fs / 48000.0); lines[i].prepare (len[i] + 4); }
        static const int ap[4] { 229, 347, 463, 587 };
        for (int i = 0; i < 4; ++i) { apLen[i] = (int) (ap[i] * fs / 48000.0); apLine[i].prepare (apLen[i] + 4); }
        pre.prepare ((int) (0.05 * fs)); inHp.setCutoff (160.0, fs); mix.prepare (fs);
        set (2.0f, 0.5f, 0.2f); reset();
    }
    void reset() noexcept
    {
        for (auto& d : lines) d.reset();
        for (auto& d : apLine) d.reset();
        for (auto& d : damp) d.reset();
        pre.reset(); inHp.reset();
    }
    void set (float decaySec, float toneK, float mixK) noexcept
    {
        for (int i = 0; i < N; ++i)
        {
            fbGain[i] = (float) std::pow (10.0, -3.0 * len[i] / ((double) std::max (0.2f, decaySec) * fs));
            damp[i].setCutoff (1800.0 * std::pow (7.0, (double) toneK), fs);
        }
        mix.set (mixK);
    }
    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        float x = (float) inHp.hp (0.5f * (inL + inR));
        pre.push (x); x = pre.at ((int) (0.018 * fs));
        for (int i = 0; i < 4; ++i)      // Schroeder all-pass diffusers
        {
            const float d = apLine[i].at (apLen[i] - 1);
            const float v = x + 0.6f * d;
            apLine[i].push (v);
            x = d - 0.6f * v;
        }
        float o[N]; float sum = 0.0f;
        for (int i = 0; i < N; ++i) { o[i] = (float) damp[i].lp (lines[i].at (len[i] - 1)); sum += o[i]; }
        sum *= 2.0f / (float) N;         // Householder reflection
        for (int i = 0; i < N; ++i) lines[i].push (x + (o[i] - sum) * fbGain[i]);
        const float wl = 0.35f * (o[0] - o[2] + o[4] - o[6]);
        const float wr = 0.35f * (o[1] - o[3] + o[5] - o[7]);
        const float m = mix.next();
        outL = inL + m * wl; outR = inR + m * wr;
    }
private:
    static constexpr int N = 8;
    double fs = 48000.0; DelayLine lines[N], apLine[4], pre; int len[N] {}, apLen[4] {}; float fbGain[N] {};
    OnePole damp[N], inHp; Smooth mix;
};
} // namespace apollo
