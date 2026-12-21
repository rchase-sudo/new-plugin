// Apollo Trinity - stomp-box style processors.
#pragma once
#include "Common.h"

namespace apollo
{
/** Noise gate with hysteresis and hold. */
class NoiseGate
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; det.setCutoff (70.0, fs);
        envA = 1.0f - std::exp (-1.0f / (0.0005f * (float) fs));
        envR = 1.0f - std::exp (-1.0f / (0.015f * (float) fs));
        gA   = 1.0f - std::exp (-1.0f / (0.0015f * (float) fs));
        gR   = 1.0f - std::exp (-1.0f / (0.060f * (float) fs));
        holdSamples = (int) (0.045 * fs);
        reset();
    }
    void reset() noexcept { det.reset(); env = 0; gain = 1; hold = 0; open = true; }
    void setThresholdDb (float db) noexcept { openLin = dbToGain (db); closeLin = dbToGain (db - 5.0f); }
    inline float process (float x) noexcept
    {
        const float d = std::abs ((float) det.hp (x));
        env += (d > env ? envA : envR) * (d - env);
        if (env > openLin)            { open = true; hold = holdSamples; }
        else if (env < closeLin)      { if (hold > 0) --hold; else open = false; }
        const float target = open ? 1.0f : 0.0f;
        gain += (target > gain ? gA : gR) * (target - gain);
        return x * gain;
    }
    float currentGain() const noexcept { return gain; }
private:
    double fs = 48000.0; OnePole det;
    float env = 0, gain = 1, envA = 0, envR = 0, gA = 0, gR = 0, openLin = 0.001f, closeLin = 0.0005f;
    int hold = 0, holdSamples = 0; bool open = true;
};

/** Feed-forward soft-knee compressor with parallel blend. */
class Compressor
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); setTimes (10.0f, 120.0f); }
    void reset() noexcept { envDb = -120.0f; grDb = 0.0f; }
    void setTimes (float attackMs, float releaseMs) noexcept
    {
        aC = 1.0f - std::exp (-1.0f / (0.001f * std::max (0.05f, attackMs) * (float) fs));
        rC = 1.0f - std::exp (-1.0f / (0.001f * std::max (1.0f, releaseMs) * (float) fs));
    }
    void set (float thresholdDb, float ratio_, float makeupDb, float mix_) noexcept
    { thresh = thresholdDb; ratio = std::max (1.0f, ratio_); makeup = dbToGain (makeupDb); mix = clampT (mix_, 0.0f, 1.0f); }
    inline float process (float x) noexcept
    {
        const float lvl = gainToDb (std::abs (x));
        const float over = lvl - thresh;
        const float knee = 6.0f;
        float gr;
        if (over <= -knee * 0.5f)      gr = 0.0f;
        else if (over >= knee * 0.5f)  gr = over * (1.0f / ratio - 1.0f);
        else { const float t = over + knee * 0.5f; gr = (1.0f / ratio - 1.0f) * t * t / (2.0f * knee); }
        grDb += (gr < grDb ? aC : rC) * (gr - grDb);
        const float wet = x * dbToGain (grDb) * makeup;
        return x + mix * (wet - x);
    }
    float gainReductionDb() const noexcept { return grDb; }
private:
    double fs = 48000.0; float envDb = -120, grDb = 0, aC = 0.01f, rC = 0.001f, thresh = -20, ratio = 4, makeup = 1, mix = 1;
};

/** "Green Drive": op-amp overdrive with diodes in the feedback loop (808-style).
    Clean signal + clipped, mid-focused signal => tight low end and the classic mid hump. */
class GreenDrive
{
public:
    void prepare (double sampleRate) { fs = sampleRate; hp.setCutoff (720.0, fs); inHp.setCutoff (16.0, fs); set (0.2f, 0.5f, 0.7f); reset(); }
    void reset() noexcept { hp.reset(); lp.reset(); tone.reset(); inHp.reset(); }
    void set (float drive, float toneK, float levelK) noexcept
    {
        const double R = 51e3 + 500e3 * (double) drive * (double) drive;
        gain = 1.75 * R / 4.7e3;                                        // +75% over the stock circuit
        cleanBlend = 1.0 - 0.55 * (double) drive;
        lp.setCutoff (1.0 / (2.0 * kPi * R * 51e-12), fs);
        tone.setCutoff (650.0 * std::pow (5200.0 / 650.0, (double) toneK), fs);
        level = 2.2 * (double) levelK * (double) levelK;
    }
    inline float process (float x) noexcept
    {
        const double in = inHp.hp ((double) x) * 1.5;                  // roughly volts
        const double v = lp.lp (hp.hp (in) * gain);
        const double clipped = 0.14 * std::asinh (v / 0.14);            // log-law diode pair
        const double y = tone.lp (in * cleanBlend + clipped);
        return (float) (y * level / 1.5);
    }
private:
    double fs = 192000.0, gain = 20.0, level = 1.0, cleanBlend = 1.0; OnePole hp, lp, tone, inHp;
};

/** "Gold Drive": transparent overdrive - clean path summed with a germanium-clipped path. */
class GoldDrive
{
public:
    void prepare (double sampleRate) { fs = sampleRate; hp.setCutoff (210.0, fs); lp.setCutoff (7500.0, fs); inHp.setCutoff (16.0, fs); set (0.3f, 0.5f, 0.6f); reset(); }
    void reset() noexcept { hp.reset(); lp.reset(); shelf.reset(); inHp.reset(); }
    void set (float gainK, float trebleK, float levelK) noexcept
    {
        g = clampT ((double) gainK, 0.0, 1.0);
        dirtyGain = 1.75 * (2.0 + 90.0 * g * g);                         // +75% gain
        cleanMix = 1.0 - 0.75 * g;
        dirtyMix = 0.35 + 1.4 * g;
        shelf.setHighShelf (1600.0, -9.0 + 18.0 * (double) trebleK, fs);
        level = 3.0 * (double) levelK * (double) levelK;
    }
    inline float process (float x) noexcept
    {
        const double in = inHp.hp ((double) x) * 1.5;
        const double v = hp.hp (in) * dirtyGain;
        const double a = std::abs (v) / 0.42;
        const double clipped = v / std::cbrt (1.0 + a * a * a);         // firmer germanium knee, ~0.42 V
        const double y = shelf.process (cleanMix * in + dirtyMix * lp.lp (clipped));
        return (float) (y * level / 1.5);
    }
private:
    double fs = 192000.0, g = 0.3, dirtyGain = 10, cleanMix = 1, dirtyMix = 1, level = 1; OnePole hp, lp, inHp; Biquad shelf;
};
} // namespace apollo
