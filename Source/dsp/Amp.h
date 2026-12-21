// Apollo Trinity - circuit-inspired valve amp models.
// Each model follows the gain-stage topology of the amp it is voiced after:
// cascaded triode stages (asymmetric grid-conduction / cut-off clipping, inter-stage
// coupling and treble-bleed networks), an exact FMV tone-stack solution (Yeh & Smith)
// using the real component values, and a push-pull power stage with presence /
// resonance shaping and supply sag.  Runs at the oversampled rate.
#pragma once
#include "Common.h"

namespace apollo
{
enum class AmpType { Recto = 0, Blues = 1, Brit = 2, Ember = 3, Chime = 4, Crystal = 5, Plexus = 6, Fury = 7, Titan = 8 };

struct AmpParams { float gain = 0.5f, bass = 0.5f, mid = 0.5f, treble = 0.5f, presence = 0.5f, master = 0.5f; };

/** Passive Fender/Marshall/Vox style tone stack, discretised with the bilinear transform. */
struct ToneStack
{
    double R1 = 250e3, R2 = 250e3, R3 = 25e3, R4 = 47e3, C1 = 500e-12, C2 = 22e-9, C3 = 22e-9;
    double B[4] {}, A[4] { 1, 0, 0, 0 };
    double x1 = 0, x2 = 0, x3 = 0, y1 = 0, y2 = 0, y3 = 0;

    void setComponents (double r1, double r2, double r3, double r4, double c1, double c2, double c3) noexcept
    { R1 = r1; R2 = r2; R3 = r3; R4 = r4; C1 = c1; C2 = c2; C3 = c3; }

    void reset() noexcept { x1 = x2 = x3 = y1 = y2 = y3 = 0.0; }

    /** t, m, l are the electrical pot positions 0..1 (treble, mid, bass). */
    void update (double t, double m, double l, double fs) noexcept
    {
        t = clampT (t, 0.0, 1.0); m = clampT (m, 0.0, 1.0); l = clampT (l, 0.0, 1.0);
        const double b1 = t * C1 * R1 + m * C3 * R3 + l * (C1 * R2 + C2 * R2) + (C1 * R3 + C2 * R3);
        const double b2 = t * (C1 * C2 * R1 * R4 + C1 * C3 * R1 * R4) - m * m * (C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3)
                        + m * (C1 * C3 * R1 * R3 + C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3)
                        + l * (C1 * C2 * R1 * R2 + C1 * C2 * R2 * R4 + C1 * C3 * R2 * R4)
                        + l * m * (C1 * C3 * R2 * R3 + C2 * C3 * R2 * R3)
                        + (C1 * C2 * R1 * R3 + C1 * C2 * R3 * R4 + C1 * C3 * R3 * R4);
        const double b3 = l * m * (C1 * C2 * C3 * R1 * R2 * R3 + C1 * C2 * C3 * R2 * R3 * R4)
                        - m * m * (C1 * C2 * C3 * R1 * R3 * R3 + C1 * C2 * C3 * R3 * R3 * R4)
                        + m * (C1 * C2 * C3 * R1 * R3 * R3 + C1 * C2 * C3 * R3 * R3 * R4)
                        + t * C1 * C2 * C3 * R1 * R3 * R4 - t * m * C1 * C2 * C3 * R1 * R3 * R4
                        + t * l * C1 * C2 * C3 * R1 * R2 * R4;
        const double a0 = 1.0;
        const double a1 = (C1 * R1 + C1 * R3 + C2 * R3 + C2 * R4 + C3 * R4) + m * C3 * R3 + l * (C1 * R2 + C2 * R2);
        const double a2 = m * (C1 * C3 * R1 * R3 - C2 * C3 * R3 * R4 + C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3)
                        + l * m * (C1 * C3 * R2 * R3 + C2 * C3 * R2 * R3)
                        - m * m * (C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3)
                        + l * (C1 * C2 * R2 * R4 + C1 * C2 * R1 * R2 + C1 * C3 * R2 * R4 + C2 * C3 * R2 * R4)
                        + (C1 * C2 * R1 * R4 + C1 * C3 * R1 * R4 + C1 * C2 * R3 * R4 + C1 * C2 * R1 * R3 + C1 * C3 * R3 * R4 + C2 * C3 * R3 * R4);
        const double a3 = l * m * (C1 * C2 * C3 * R1 * R2 * R3 + C1 * C2 * C3 * R2 * R3 * R4)
                        - m * m * (C1 * C2 * C3 * R1 * R3 * R3 + C1 * C2 * C3 * R3 * R3 * R4)
                        + m * (C1 * C2 * C3 * R3 * R3 * R4 + C1 * C2 * C3 * R1 * R3 * R3 - C1 * C2 * C3 * R1 * R3 * R4)
                        + l * C1 * C2 * C3 * R1 * R2 * R4 + C1 * C2 * C3 * R1 * R3 * R4;

        const double c = 2.0 * fs, c2 = c * c, c3 = c2 * c;
        const double A0 = -a0 - a1 * c - a2 * c2 - a3 * c3;
        B[0] = (-b1 * c - b2 * c2 - b3 * c3) / A0;
        B[1] = (-b1 * c + b2 * c2 + 3 * b3 * c3) / A0;
        B[2] = ( b1 * c + b2 * c2 - 3 * b3 * c3) / A0;
        B[3] = ( b1 * c - b2 * c2 + b3 * c3) / A0;
        A[0] = 1.0;
        A[1] = (-3 * a0 - a1 * c + a2 * c2 + 3 * a3 * c3) / A0;
        A[2] = (-3 * a0 + a1 * c + a2 * c2 - 3 * a3 * c3) / A0;
        A[3] = (-a0 + a1 * c - a2 * c2 + a3 * c3) / A0;
    }

    inline double process (double x) noexcept
    {
        const double y = B[0] * x + B[1] * x1 + B[2] * x2 + B[3] * x3 - A[1] * y1 - A[2] * y2 - A[3] * y3;
        x3 = x2; x2 = x1; x1 = x; y3 = y2; y2 = y1; y1 = y;
        return y;
    }
};

/** Volume pot with a bright (treble-bleed) capacitor across its upper leg:
    a first order shelf from the pot's gain (LF) to unity (HF). */
struct BrightPot
{
    OnePole lp; double g = 1.0, amount = 1.0;
    /** amount < 1 limits how far the treble bleed can lift the highs (cable / source loading). */
    void set (double potGain, double R, double C, double fs, double bleedAmount = 1.0) noexcept
    {
        g = clampT (potGain, 0.0, 1.0); amount = bleedAmount;
        const double d = std::max (g * (1.0 - g), 1.0e-4);
        lp.setCutoff (1.0 / (2.0 * kPi * R * C * d), fs);
    }
    void reset() noexcept { lp.reset(); }
    inline double process (double x) noexcept { return g * x + amount * (1.0 - g) * (x - lp.lp (x)); }
};

class Amp
{
public:
    void prepare (double sampleRate) { fs = sampleRate; paHp.setCutoff (30.0, fs); setType (type); reset(); }

    void reset() noexcept
    {
        for (auto& f : hp) f.reset();
        for (auto& f : lp) f.reset();
        for (auto& f : bq) f.reset();
        pot.reset(); div.reset(); stack.reset(); paHp.reset(); otHp.reset(); otLp.reset(); res.reset(); pres.reset(); hfLift.reset();
        sagEnv = 0.0;
    }

    void setType (AmpType t)
    {
        type = t;
        switch (type)
        {
            case AmpType::Recto:  // Mesa-style: 250k/250k/25k pots, 47k slope, 500p/22n/22n
                stack.setComponents (250e3, 250e3, 25e3, 47e3, 500e-12, 22e-9, 22e-9);
                hp[0].setCutoff (25.0, fs);  hp[1].setCutoff (60.0, fs);  hp[2].setCutoff (45.0, fs);  hp[3].setCutoff (45.0, fs);
                lp[0].setCutoff (14000.0, fs); lp[1].setCutoff (10500.0, fs); lp[2].setCutoff (8500.0, fs); lp[3].setCutoff (7200.0, fs);
                bq[0].setLowShelf (240.0, -4.5, fs);                 // pre-distortion tightening
                bq[1].setPeak (720.0, 0.7, 1.5, fs);                 // low-mid growl into stage 3
                res.setPeak (92.0, 1.1, 5.0, fs);                    // no NFB: speaker resonance comes through
                hfLift.setHighShelf (3200.0, 3.0, fs);
                otHp.setCutoff (32.0, fs); otLp.setCutoff (11000.0, fs);
                paHard = false; sagAmt = 0.18; outTrim = 0.25; paDrive = 6.0;
                break;

            case AmpType::Blues:  // Fender-style: 250k/250k/25k, 100k slope, 250p/22n/22n
                stack.setComponents (250e3, 250e3, 25e3, 100e3, 250e-12, 22e-9, 22e-9);
                hp[0].setCutoff (20.0, fs);  hp[1].setCutoff (28.0, fs);  hp[2].setCutoff (38.0, fs);  hp[3].setCutoff (30.0, fs);
                lp[0].setCutoff (16000.0, fs); lp[1].setCutoff (13000.0, fs); lp[2].setCutoff (11000.0, fs); lp[3].setCutoff (9000.0, fs);
                bq[0].setLowShelf (110.0, -1.5, fs);
                bq[1].setPeak (2400.0, 0.8, 1.5, fs);                // EL84 chime
                res.setPeak (105.0, 1.0, 3.0, fs);
                hfLift.setHighShelf (3500.0, 2.0, fs);
                otHp.setCutoff (48.0, fs); otLp.setCutoff (10000.0, fs);
                paHard = false; sagAmt = 0.30; outTrim = 0.36; paDrive = 5.0;
                break;

            case AmpType::Brit:   // Marshall 2203-style: 220k/1M/25k, 33k slope, 470p/22n/22n
                stack.setComponents (220e3, 1e6, 25e3, 33e3, 470e-12, 22e-9, 22e-9);
                hp[0].setCutoff (20.0, fs);  hp[1].setCutoff (16.0, fs);  hp[2].setCutoff (16.0, fs);  hp[3].setCutoff (30.0, fs);
                lp[0].setCutoff (15000.0, fs); lp[1].setCutoff (12000.0, fs); lp[2].setCutoff (9500.0, fs); lp[3].setCutoff (8000.0, fs);
                bq[0].setLowShelf (170.0, -6.0, fs);                 // 2.7k / 0.68uF first cathode
                bq[1].setPeak (1000.0, 0.7, 0.0, fs);
                div.set (0.5, 940e3, 470e-12, fs);                   // 470k/470k divider with 470pF
                res.setPeak (110.0, 1.0, 2.0, fs);
                hfLift.setHighShelf (4000.0, 0.0, fs);
                otHp.setCutoff (38.0, fs); otLp.setCutoff (10500.0, fs);
                paHard = true; sagAmt = 0.08; outTrim = 0.40; paDrive = 4.5;
                break;
            case AmpType::Ember:  // Orange Rockerverb-style dirty channel: thick, mid-forward, EL34 power, four triode stages
                stack.setComponents (220e3, 1e6, 25e3, 56e3, 470e-12, 22e-9, 22e-9);
                hp[0].setCutoff (22.0, fs);  hp[1].setCutoff (40.0, fs);  hp[2].setCutoff (35.0, fs);  hp[3].setCutoff (30.0, fs);
                lp[0].setCutoff (12500.0, fs); lp[1].setCutoff (9500.0, fs); lp[2].setCutoff (8000.0, fs); lp[3].setCutoff (7000.0, fs);
                bq[0].setLowShelf (160.0, -3.0, fs);
                bq[1].setPeak (560.0, 0.75, 4.0, fs);               // the low-mid "bark"
                res.setPeak (100.0, 1.0, 3.0, fs);
                hfLift.setHighShelf (3000.0, -1.5, fs);
                otHp.setCutoff (36.0, fs); otLp.setCutoff (9500.0, fs);
                paHard = true; sagAmt = 0.14; outTrim = 0.30; paDrive = 5.0;
                break;

            case AmpType::Chime:  // Vox AC30 Top Boost-style: no negative feedback, EL84s, bright and chimey. "Mid" is the Cut control.
                stack.setComponents (1e6, 1e6, 10e3, 100e3, 56e-12, 22e-9, 22e-9);
                hp[0].setCutoff (24.0, fs);  hp[1].setCutoff (32.0, fs);  hp[2].setCutoff (40.0, fs);  hp[3].setCutoff (30.0, fs);
                lp[0].setCutoff (16000.0, fs); lp[1].setCutoff (12500.0, fs); lp[2].setCutoff (10000.0, fs); lp[3].setCutoff (9000.0, fs);
                bq[0].setLowShelf (130.0, -2.5, fs);
                bq[1].setPeak (2900.0, 0.8, 3.0, fs);
                res.setPeak (98.0, 1.0, 4.0, fs);
                hfLift.setHighShelf (3600.0, 2.5, fs);
                otHp.setCutoff (52.0, fs); otLp.setCutoff (10500.0, fs);
                paHard = false; sagAmt = 0.34; outTrim = 0.26; paDrive = 5.5;
                stA = 45.0; stB = 40.0; postGain = 10.0; postStage = 13.0;
                break;

            case AmpType::Crystal: // Fender Twin-style: huge clean headroom, scooped mids, sparkle
                stack.setComponents (250e3, 250e3, 10e3, 100e3, 250e-12, 100e-9, 47e-9);
                hp[0].setCutoff (18.0, fs);  hp[1].setCutoff (24.0, fs);  hp[2].setCutoff (30.0, fs);  hp[3].setCutoff (25.0, fs);
                lp[0].setCutoff (18000.0, fs); lp[1].setCutoff (15000.0, fs); lp[2].setCutoff (13000.0, fs); lp[3].setCutoff (11000.0, fs);
                bq[0].setLowShelf (100.0, 0.0, fs);
                bq[1].setPeak (3600.0, 0.8, 2.0, fs);
                res.setPeak (90.0, 1.0, 1.5, fs);
                hfLift.setHighShelf (4500.0, 1.5, fs);
                otHp.setCutoff (36.0, fs); otLp.setCutoff (12000.0, fs);
                paHard = true; sagAmt = 0.05; outTrim = 1.15; paDrive = 3.2;
                stA = 36.0; stB = 30.0; postGain = 4.5; postStage = 16.0;
                break;

            case AmpType::Plexus: // Marshall 1959 "Plexi"-style: two stages, the power amp does the roaring
                stack.setComponents (250e3, 1e6, 25e3, 33e3, 500e-12, 22e-9, 22e-9);
                hp[0].setCutoff (20.0, fs);  hp[1].setCutoff (22.0, fs);  hp[2].setCutoff (28.0, fs);  hp[3].setCutoff (30.0, fs);
                lp[0].setCutoff (15500.0, fs); lp[1].setCutoff (12500.0, fs); lp[2].setCutoff (10500.0, fs); lp[3].setCutoff (9000.0, fs);
                bq[0].setLowShelf (140.0, -3.5, fs);
                bq[1].setPeak (1200.0, 0.7, 1.0, fs);
                res.setPeak (108.0, 1.0, 2.5, fs);
                hfLift.setHighShelf (3800.0, 1.0, fs);
                otHp.setCutoff (40.0, fs); otLp.setCutoff (10000.0, fs);
                paHard = true; sagAmt = 0.2; outTrim = 0.19; paDrive = 7.5;
                break;

            case AmpType::Fury:   // Peavey 5150-style: very high gain, tight low end, resonance + presence
                stack.setComponents (250e3, 1e6, 25e3, 47e3, 470e-12, 22e-9, 22e-9);
                hp[0].setCutoff (30.0, fs);  hp[1].setCutoff (120.0, fs);  hp[2].setCutoff (70.0, fs);  hp[3].setCutoff (60.0, fs);
                lp[0].setCutoff (13500.0, fs); lp[1].setCutoff (10000.0, fs); lp[2].setCutoff (8200.0, fs); lp[3].setCutoff (7000.0, fs);
                bq[0].setLowShelf (300.0, -7.0, fs);
                bq[1].setPeak (900.0, 0.7, 2.0, fs);
                res.setPeak (100.0, 1.2, 3.5, fs);
                hfLift.setHighShelf (3400.0, 2.0, fs);
                otHp.setCutoff (34.0, fs); otLp.setCutoff (10500.0, fs);
                paHard = true; sagAmt = 0.09; outTrim = 0.27; paDrive = 5.0;
                break;

            case AmpType::Titan:  // Ampeg SVT-style bass amp: full range, big lows, mid growl
                stack.setComponents (250e3, 1e6, 25e3, 56e3, 250e-12, 100e-9, 47e-9);
                hp[0].setCutoff (12.0, fs);  hp[1].setCutoff (16.0, fs);  hp[2].setCutoff (18.0, fs);  hp[3].setCutoff (18.0, fs);
                lp[0].setCutoff (12000.0, fs); lp[1].setCutoff (9000.0, fs); lp[2].setCutoff (8000.0, fs); lp[3].setCutoff (7000.0, fs);
                bq[0].setLowShelf (80.0, 2.0, fs);
                bq[1].setPeak (800.0, 0.7, 2.0, fs);
                res.setPeak (70.0, 1.0, 2.0, fs);
                hfLift.setHighShelf (3000.0, 0.0, fs);
                otHp.setCutoff (24.0, fs); otLp.setCutoff (6500.0, fs);
                paHard = true; sagAmt = 0.06; outTrim = 1.0; paDrive = 3.5;
                stA = 30.0; stB = 20.0; postGain = 3.0; postStage = 14.0;
                break;
        }
        setParams (params);
    }

    void setParams (const AmpParams& p) noexcept
    {
        params = p;
        const double g = std::pow (10.0, -2.0 * (1.0 - (double) clampT (p.gain, 0.0f, 1.0f)));      // log pot
        const double bassPos = std::pow ((double) clampT (p.bass, 0.0f, 1.0f), 1.7);
        stack.update (p.treble, p.mid, bassPos, fs);

        switch (type)
        {
            case AmpType::Recto: pot.set (g, 250e3, 220e-12, fs, 0.25);  pres.setHighShelf (2300.0, -6.0 + 14.0 * p.presence, fs); break;
            case AmpType::Blues: pot.set (g, 1e6, 47e-12, fs);   pres.setHighShelf (2600.0, -4.0 + 10.0 * p.presence, fs); break;
            case AmpType::Brit:  pot.set (g, 1e6, 560e-12, fs, 0.35); pres.setHighShelf (1900.0, 9.0 * p.presence, fs); break;
            case AmpType::Ember: pot.set (g, 1e6, 100e-12, fs, 0.3); pres.setHighShelf (2200.0, -4.0 + 10.0 * p.presence, fs); break;
            case AmpType::Chime:
                stack.update (p.treble, 0.5, bassPos, fs);                                    // no mid pot on a Top Boost
                otLp.setCutoff (11500.0 * std::pow (0.3, (double) clampT (p.mid, 0.0f, 1.0f)), fs);   // Cut
                pot.set (g, 1e6, 100e-12, fs); pres.setHighShelf (2800.0, -3.0 + 8.0 * p.presence, fs); break;
            case AmpType::Crystal: pot.set (g, 1e6, 120e-12, fs); pres.setHighShelf (3000.0, -3.0 + 9.0 * p.presence, fs); break;
            case AmpType::Plexus:  pot.set (g, 1e6, 1000e-12, fs, 0.35); pres.setHighShelf (2000.0, 9.0 * p.presence, fs); break;
            case AmpType::Fury:    pot.set (g, 1e6, 470e-12, fs, 0.3); pres.setHighShelf (2400.0, -5.0 + 13.0 * p.presence, fs); break;
            case AmpType::Titan:   pot.set (g, 1e6, 22e-12, fs); pres.setHighShelf (2500.0, -6.0 + 12.0 * p.presence, fs); break;
        }
        masterGain = std::pow (10.0, -1.5 * (1.0 - (double) clampT (p.master, 0.0f, 1.0f)));
        masterComp = std::pow (masterGain, -0.55);
        sagCoeffA = 1.0 - std::exp (-1.0 / (0.004 * fs));
        sagCoeffR = 1.0 - std::exp (-1.0 / (0.090 * fs));
    }

    AmpType getType() const noexcept { return type; }

    /** x: guitar signal (full scale ~ a hot pickup into an instrument input). */
    inline float process (float in) noexcept
    {
        double s = (double) in * 0.6;      // -> grid-clip units (1.0 = onset of grid conduction)
        switch (type)
        {
            case AmpType::Recto:
                s = hp[0].hp (s);
                s = stage (s, 50.0, 0.0, 1.0, 1.3);
                s = pot.process (s);
                s = bq[0].process (s);
                s = hp[1].hp (s);
                s = lp[0].lp (stage (s, 45.0, -0.08, 1.0, 1.3)) * 0.25;
                s = bq[1].process (hp[2].hp (s));
                s = lp[1].lp (stage (s, 15.0, -0.45, 1.6, 0.55)) * 0.5;     // cold clipper
                s = hp[3].hp (s);
                s = lp[2].lp (stage (s, 45.0, 0.05, 1.0, 1.3));
                s = lp[3].lp (s) * (1.0 / 45.0);
                break;

            case AmpType::Blues:
                s = hp[0].hp (s);
                s = stage (s, 45.0, 0.0, 1.0, 1.4);
                s = pot.process (s);
                s = bq[0].process (hp[1].hp (s));
                s = lp[0].lp (stage (s, 45.0, -0.05, 1.0, 1.4)) * (1.0 / 45.0);
                break;

            case AmpType::Brit:
                s = hp[0].hp (s);
                s = bq[0].process (s);
                s = stage (s, 45.0, 0.0, 1.0, 1.3);
                s = pot.process (s);
                s = hp[1].hp (s);
                s = lp[0].lp (stage (s, 10.0, -0.5, 1.5, 0.5));             // 10k cathode cold clipper
                s = div.process (s);
                s = hp[2].hp (s);
                s = lp[1].lp (stage (s, 28.0, 0.0, 1.0, 1.3));
                s = lp[2].lp (s) * (1.0 / 28.0);
                break;

            case AmpType::Ember:
                s = hp[0].hp (s);
                s = stage (s, 50.0, 0.0, 1.0, 1.3);
                s = pot.process (s);
                s = bq[0].process (s);
                s = hp[1].hp (s);
                s = lp[0].lp (stage (s, 38.0, -0.1, 1.0, 1.2)) * 0.28;
                s = bq[1].process (hp[2].hp (s));
                s = lp[1].lp (stage (s, 18.0, -0.35, 1.4, 0.65)) * 0.5;
                s = hp[3].hp (s);
                s = lp[2].lp (stage (s, 32.0, 0.03, 1.0, 1.3));
                s = lp[3].lp (s) * (1.0 / 32.0);
                break;

            case AmpType::Chime:
            case AmpType::Crystal:
            case AmpType::Titan:        // two triodes, tone stack, then a recovery triode (below)
                s = hp[0].hp (s);
                s = stage (s, stA, 0.0, 1.0, 1.4);
                s = pot.process (s);
                s = bq[0].process (hp[1].hp (s));
                s = lp[0].lp (stage (s, stB, -0.04, 1.0, 1.4)) * (1.0 / stB);
                break;

            case AmpType::Plexus:
                s = hp[0].hp (s);
                s = bq[0].process (s);
                s = stage (s, 45.0, 0.0, 1.0, 1.3);
                s = pot.process (s);
                s = hp[1].hp (s);
                s = lp[0].lp (stage (s, 30.0, -0.06, 1.0, 1.3));
                s = bq[1].process (hp[2].hp (s));
                s = lp[1].lp (s) * (1.0 / 30.0);
                break;

            case AmpType::Fury:
                s = hp[0].hp (s);
                s = stage (s, 50.0, 0.0, 1.0, 1.3);
                s = pot.process (s);
                s = bq[0].process (s);
                s = hp[1].hp (s);
                s = lp[0].lp (stage (s, 50.0, -0.08, 1.0, 1.3)) * 0.3;
                s = bq[1].process (hp[2].hp (s));
                s = lp[1].lp (stage (s, 18.0, -0.42, 1.5, 0.5)) * 0.5;      // cold clipper
                s = hp[3].hp (s);
                s = lp[2].lp (stage (s, 45.0, 0.05, 1.0, 1.3)) * 0.12;
                s = stage (s, 30.0, -0.1, 1.0, 1.2);                        // fifth stage
                s = lp[3].lp (s) * (1.0 / 30.0);
                break;
        }

        s = stack.process (s);

        if (type == AmpType::Chime || type == AmpType::Crystal || type == AmpType::Titan)
        {
            s = hp[2].hp (s) * postGain;
            s = bq[1].process (s);
            s = lp[1].lp (stage (s, postStage, 0.0, 1.0, 1.4)) * (1.0 / postStage) * 1.2;
        }
        if (type == AmpType::Blues)   // third triode after the tone stack
        {
            s = hp[2].hp (s) * 9.0;
            s = bq[1].process (s);
            s = lp[1].lp (stage (s, 14.0, 0.0, 1.0, 1.4)) * (1.0 / 14.0) * 1.2;
        }

        // ---- power amp ----
        s = paHp.hp (s) * masterGain * paDrive;
        s = res.process (s);
        s = hfLift.process (s);
        s = pres.process (s);
        const double sag = 1.0 / (1.0 + sagAmt * sagEnv);
        double y = paHard ? pentodeHard (s * sag + 0.03) - pentodeHard (0.03)
                          : pentodeSoft (s * sag + 0.04) - pentodeSoft (0.04);
        const double a = std::abs (y);
        sagEnv += (a > sagEnv ? sagCoeffA : sagCoeffR) * (a - sagEnv);
        y = otLp.lp (otHp.hp (y));
        return (float) (y * outTrim * masterComp);
    }

private:
    static inline double triode (double v, double pos, double neg) noexcept
    {
        return v >= 0.0 ? pos * std::tanh (v / pos) : neg * std::expm1 (v / neg);
    }
    /** Inverting triode stage: soft grid-conduction clip on one side, cut-off on the other. */
    static inline double stage (double x, double gain, double bias, double pos, double neg) noexcept
    {
        return -gain * (triode (x + bias, pos, neg) - triode (bias, pos, neg));
    }
    static inline double pentodeSoft (double x) noexcept { return x / std::sqrt (1.0 + x * x); }
    static inline double pentodeHard (double x) noexcept { const double x2 = x * x; return x / std::sqrt (std::sqrt (1.0 + x2 * x2)); }

    double fs = 192000.0;
    AmpType type = AmpType::Recto;
    AmpParams params;
    std::array<OnePole, 4> hp, lp;
    std::array<Biquad, 2> bq;
    BrightPot pot, div;
    ToneStack stack;
    OnePole otHp, otLp, paHp;
    Biquad res, pres, hfLift;
    bool paHard = false;
    double sagAmt = 0.1, sagEnv = 0.0, sagCoeffA = 0.01, sagCoeffR = 0.001;
    double masterGain = 0.3, masterComp = 1.0, outTrim = 0.5, paDrive = 10.0;
    double stA = 45.0, stB = 40.0, postGain = 9.0, postStage = 14.0;
};
} // namespace apollo
