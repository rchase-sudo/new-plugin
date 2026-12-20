// Apollo Trinity - shared DSP building blocks (plain C++, no JUCE dependency)
#pragma once
#include <cmath>
#include <algorithm>
#include <vector>
#include <array>
#include <cstring>

namespace apollo
{
constexpr double kPi = 3.14159265358979323846;

inline float dbToGain (float db) noexcept      { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept       { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
template <typename T> inline T clampT (T v, T lo, T hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }

/** One-pole lowpass / highpass (6 dB/oct). */
struct OnePole
{
    double a = 0.0, z = 0.0;
    void setCutoff (double fc, double fs) noexcept { a = 1.0 - std::exp (-2.0 * kPi * clampT (fc, 1.0, fs * 0.49) / fs); }
    void reset() noexcept { z = 0.0; }
    inline double lp (double x) noexcept { z += a * (x - z); return z; }
    inline double hp (double x) noexcept { z += a * (x - z); return x - z; }
};

/** RBJ biquad, transposed direct form II, double precision state. */
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() noexcept { z1 = z2 = 0.0; }
    inline double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set (double B0, double B1, double B2, double A0, double A1, double A2) noexcept
    { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }

    void setLowpass (double fc, double q, double fs) noexcept
    {
        const double w = 2 * kPi * clampT (fc, 5.0, fs * 0.49) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void setHighpass (double fc, double q, double fs) noexcept
    {
        const double w = 2 * kPi * clampT (fc, 5.0, fs * 0.49) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void setPeak (double fc, double q, double gainDb, double fs) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2 * kPi * clampT (fc, 5.0, fs * 0.49) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void setLowShelf (double fc, double gainDb, double fs, double q = 0.7071) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2 * kPi * clampT (fc, 5.0, fs * 0.49) / fs, c = std::cos (w), al = std::sin (w) / (2 * q), s = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
             (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
    }
    void setHighShelf (double fc, double gainDb, double fs, double q = 0.7071) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2 * kPi * clampT (fc, 5.0, fs * 0.49) / fs, c = std::cos (w), al = std::sin (w) / (2 * q), s = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
             (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
    }
};

/** Simple one-pole parameter smoother. */
struct Smooth
{
    float cur = 0.0f, target = 0.0f, coeff = 0.01f;
    void prepare (double fs, float ms = 20.0f) noexcept { coeff = 1.0f - std::exp (-1.0f / (0.001f * ms * (float) fs)); }
    void snap (float v) noexcept { cur = target = v; }
    void set (float v) noexcept { target = v; }
    inline float next() noexcept { cur += coeff * (target - cur); return cur; }
};

/** Circular delay buffer with linear / Hermite fractional reads. */
struct DelayLine
{
    std::vector<float> buf; int mask = 0, w = 0;
    void prepare (int minSize)
    {
        int n = 16; while (n < minSize + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
    }
    void reset() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    inline void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
    /** delay in samples behind the most recently pushed sample (0 = newest). */
    inline float at (int d) const noexcept { return buf[(size_t) ((w - 1 - d) & mask)]; }
    inline float readLinear (float d) const noexcept
    {
        const int i = (int) d; const float f = d - (float) i;
        return at (i) + f * (at (i + 1) - at (i));
    }
    inline float readHermite (float d) const noexcept
    {
        const int i = (int) d; const float f = d - (float) i;
        const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c = (x1 - xm1) * 0.5f, v = x0 - x1, w2 = c + v, a = w2 + v + (x2 - x0) * 0.5f, b = w2 + a;
        return ((((a * f) - b) * f + c) * f + x0);
    }
};
} // namespace apollo
