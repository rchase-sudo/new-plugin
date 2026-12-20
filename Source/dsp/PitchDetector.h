// Apollo Trinity - YIN pitch detector for the tuner (runs on the decimated input stream).
#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

namespace apollo
{
inline int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }

/** YIN pitch detector working on the decimated input stream. */
class PitchDetector
{
public:
    void push (const float* d, int n, double rate)
    {
        if (rate != sr) { sr = rate; size = nextPow2 ((int) (rate * 0.16)); ring.assign ((size_t) size * 2, 0.0f); pos = 0; }
        for (int i = 0; i < n; ++i) { ring[(size_t) pos] = d[i]; ring[(size_t) (pos + size)] = d[i]; pos = (pos + 1) % size; }
    }
    /** Returns frequency in Hz, or 0 when there is no clear pitch. */
    float detect()
    {
        if (sr <= 0.0) return 0.0f;
        const float* x = ring.data() + pos;          // the last `size` samples, oldest first
        float rms = 0.0f;
        for (int i = 0; i < size; ++i) rms += x[i] * x[i];
        rms = std::sqrt (rms / (float) size);
        if (rms < 0.0008f) return 0.0f;              // about -62 dBFS
        const int tauMin = std::max (2, (int) (sr / 1100.0)), tauMax = std::min (size / 2 - 2, (int) (sr / 38.0));
        const int W = size - tauMax;
        diff.assign ((size_t) tauMax + 2, 0.0f);
        for (int tau = 1; tau <= tauMax + 1; ++tau)
        {
            float sum = 0.0f;
            for (int i = 0; i < W; ++i) { const float dlt = x[i] - x[i + tau]; sum += dlt * dlt; }
            diff[(size_t) tau] = sum;
        }
        float running = 0.0f; diff[0] = 1.0f;
        for (int tau = 1; tau <= tauMax + 1; ++tau) { running += diff[(size_t) tau]; diff[(size_t) tau] *= (float) tau / std::max (1.0e-12f, running); }
        int best = -1;
        for (int tau = tauMin; tau <= tauMax; ++tau)
            if (diff[(size_t) tau] < 0.12f) { while (tau + 1 <= tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau; best = tau; break; }
        if (best < 0) return 0.0f;
        const float a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
        const float den = a - 2.0f * b + c;
        const float t = (float) best + (std::abs (den) > 1.0e-9f ? 0.5f * (a - c) / den : 0.0f);
        return (float) (sr / t);
    }
private:
    double sr = 0.0; int size = 2048, pos = 0; std::vector<float> ring, diff;
};

} // namespace apollo
