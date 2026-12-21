// Apollo Nexus - effect blocks: every model the signal path can hold, with its parameters.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include "../dsp/Amp.h"
#include "../dsp/Pedals.h"
#include "../dsp/Effects.h"
#include "../dsp/MultiVoicer.h"
#include "NexusDSP.h"
#include "NamModel.h"
#include "../dsp/Transposer.h"
#include "BinaryData.h"

namespace nexus
{
using apollo::Smooth;

struct ParamSpec
{
    juce::String id, name, unit;
    float min = 0, max = 1, def = 0.5f, skew = 1.0f, step = 0.0f;
    juce::StringArray choices;   // non-empty: a switch with these positions
    bool isBool = false;
    float toNorm (float v) const { const float p = (v - min) / (max - min); return std::pow (juce::jlimit (0.0f, 1.0f, p), skew); }
    float fromNorm (float p) const
    {
        float v = min + (max - min) * std::pow (juce::jlimit (0.0f, 1.0f, p), 1.0f / skew);
        if (step > 0) v = min + std::round ((v - min) / step) * step;
        return juce::jlimit (min, max, v);
    }
    juce::String text (float v) const
    {
        if (isBool) return v > 0.5f ? "On" : "Off";
        if (choices.size() > 0) return choices[juce::jlimit (0, choices.size() - 1, (int) std::round (v))];
        if (unit.isEmpty()) return juce::String (v * 10.0f, 1);                  // amp-style 0-10 knob
        if (unit == "%") return juce::String (juce::roundToInt (v * 100.0f)) + "%";
        if (unit == "st") return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " st";
        if (unit == "Hz") return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (v, v < 10 ? 2 : 0) + " Hz";
        if (unit == "ms") return juce::String (juce::roundToInt (v)) + " ms";
        if (unit == "dB") return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB";
        if (unit == ":1") return juce::String (v, 1) + ":1";
        if (unit == "s") return juce::String (v, 1) + " s";
        return juce::String (v, 2) + " " + unit;
    }
};

enum class Category { Dynamics, Drive, Amp, Cab, Modulation, Pitch, Filter, Delay, Reverb, Utility };
inline const char* categoryName (Category c)
{
    static const char* n[] { "Dynamics", "Drive", "Amp", "Cab", "Modulation", "Pitch", "Filter", "Delay", "Reverb", "Utility" };
    return n[(int) c];
}
inline juce::Colour categoryColour (Category c)
{
    static const juce::uint32 col[] { 0xff3f8cff, 0xffff5a3a, 0xffd8b45c, 0xffc08a4a, 0xff3fa8ff, 0xff3fcf8a, 0xff9ad1ff, 0xffff8a2a, 0xffa76cff, 0xff9a9aa8 };
    return juce::Colour (col[(int) c]);
}

struct ModelInfo
{
    juce::String id, name, blurb;
    Category category;
    std::vector<ParamSpec> params;
    bool trails = false;      // keeps ringing after bypass (delays, reverbs)
    juce::uint32 colour = 0;  // 0 = category colour
    juce::Colour getColour() const { return colour != 0 ? juce::Colour (colour) : categoryColour (category); }
};

//==============================================================================
/** One block in the signal path. Parameters are atomics: the UI and the iPad set them, the audio thread reads them. */
class Block
{
public:
    explicit Block (const ModelInfo& m) : info (m), values (new std::atomic<float>[m.params.size() + 1]), paramCC (new std::atomic<int>[m.params.size() + 1])
    {
        for (size_t i = 0; i < m.params.size(); ++i) { values[i].store (m.params[i].def); paramCC[i].store (-1); }
        static std::atomic<int> nextUid { 1 };
        uid = nextUid.fetch_add (1);
    }
    virtual ~Block() = default;

    const ModelInfo& info;
    std::atomic<bool> enabled { true };
    int uid = 0;                                   // identity across moves, used by scenes
    std::atomic<int> bypassCC { -1 };              // MIDI CC that switches this block (-1 = none)
    std::unique_ptr<std::atomic<int>[]> paramCC;   // MIDI CC per parameter
    std::atomic<float>* tempo = nullptr;           // global BPM for tempo-synced blocks
    juce::String userFile;                         // e.g. a loaded impulse response (message thread)
    virtual void fileChanged() {}
    /** Called with the audio thread held off, right after fileChanged(): swap in whatever it loaded. */
    virtual void commitFile() {}
    /** Something to tell the user about the loaded file (empty = fine). */
    virtual juce::String fileStatus() const { return {}; }
    /** Folder the iPad can pick this block's files from, and the file pattern ("" = block takes no file). */
    virtual juce::String fileKind() const { return {}; }
    static juce::File userFolder (const juce::String& kind)
    {
        auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (kind == "nam" ? "Apollo Nexus Captures" : "Apollo Nexus IRs");
        d.createDirectory(); return d;
    }
    float bpm() const noexcept { return tempo != nullptr ? tempo->load (std::memory_order_relaxed) : 120.0f; }
    /** Delay time for a sync choice (0 = off -> ms). */
    float syncedMs (float ms, float syncChoice) const noexcept
    {
        static const float beats[] { 0.0f, 2.0f, 1.0f, 0.75f, 2.0f / 3.0f, 0.5f, 0.25f };
        const int k = juce::jlimit (0, 6, (int) std::round (syncChoice));
        return k == 0 ? ms : 60000.0f / juce::jmax (30.0f, bpm()) * beats[k];
    }

    // ---- scenes: each block remembers its bypass + settings per scene (message thread) ----
    static constexpr int numScenes = 8;
    struct SceneData { bool used = false, on = true; std::vector<float> v; };
    SceneData scene[numScenes];
    void storeScene (int s) { auto& d = scene[s]; d.used = true; d.on = enabled.load(); d.v.resize ((size_t) numParams()); for (int i = 0; i < numParams(); ++i) d.v[(size_t) i] = get (i); }
    void recallScene (int s)
    {
        const auto& d = scene[s]; if (! d.used) return;
        enabled.store (d.on);
        for (int i = 0; i < juce::jmin (numParams(), (int) d.v.size()); ++i) set (i, d.v[(size_t) i]);
    }

    int numParams() const noexcept { return (int) info.params.size(); }
    float get (int i) const noexcept { return values[(size_t) i].load (std::memory_order_relaxed); }
    void set (int i, float v) noexcept { if (juce::isPositiveAndBelow (i, numParams())) values[(size_t) i].store (juce::jlimit (info.params[(size_t) i].min, info.params[(size_t) i].max, v)); }
    int indexOf (const juce::String& id) const { for (int i = 0; i < numParams(); ++i) if (info.params[(size_t) i].id == id) return i; return -1; }

    void prepareBlock (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        dryL.assign ((size_t) maxBlock, 0.0f); dryR.assign ((size_t) maxBlock, 0.0f);
        wet.prepare (fs, 8.0f); wet.snap (enabled.load() ? 1.0f : 0.0f);
        prepare (sampleRate, maxBlock);
    }

    /** Stereo, in place. Bypass crossfades; delays/reverbs keep their tails after bypass. */
    void run (float* L, float* R, int n) noexcept
    {
        const bool on = enabled.load (std::memory_order_relaxed);
        wet.set (on ? 1.0f : 0.0f);
        if (on) tailSamples = (int) (12.0 * fs);
        const bool fading = std::abs (wet.cur - wet.target) > 1.0e-4f;
        if (! on && ! fading)
        {
            if (info.trails && tailSamples > 0)        // feed silence, add the tail on top of the dry signal
            {
                tailSamples -= n;
                std::fill (dryL.begin(), dryL.begin() + n, 0.0f); std::fill (dryR.begin(), dryR.begin() + n, 0.0f);
                process (dryL.data(), dryR.data(), n);
                for (int i = 0; i < n; ++i) { L[i] += dryL[(size_t) i]; R[i] += dryR[(size_t) i]; }
            }
            return;
        }
        if (! fading && on) { process (L, R, n); return; }
        std::copy (L, L + n, dryL.begin()); std::copy (R, R + n, dryR.begin());
        process (L, R, n);
        for (int i = 0; i < n; ++i)
        {
            const float w = wet.next();
            L[i] = dryL[(size_t) i] + w * (L[i] - dryL[(size_t) i]);
            R[i] = dryR[(size_t) i] + w * (R[i] - dryR[(size_t) i]);
        }
    }

    virtual void reset() {}
    virtual int latency() const { return 0; }

protected:
    virtual void prepare (double sampleRate, int maxBlock) = 0;
    virtual void process (float* L, float* R, int n) noexcept = 0;
    double fs = 48000.0;

private:
    std::unique_ptr<std::atomic<float>[]> values;
    std::vector<float> dryL, dryR;
    Smooth wet; int tailSamples = 0;
};

//==============================================================================
// Helpers
/** Mono blocks (drives, amps, cab): sum to mono, process, copy to both sides. */
template <typename Fn> inline void monoRun (float* L, float* R, int n, Fn&& fn)
{
    for (int i = 0; i < n; ++i) { const float y = fn (0.5f * (L[i] + R[i])); L[i] = y; R[i] = y; }
}

/** 4x oversampled mono processing for anything that distorts. */
class Oversampled
{
public:
    void prepare (int maxBlock) { os.initProcessing ((size_t) maxBlock); os.reset(); buf.assign ((size_t) maxBlock, 0.0f); }
    double factor() const { return 4.0; }
    int latency() const { return (int) std::round (os.getLatencyInSamples()); }
    template <typename Fn> void run (float* L, float* R, int n, Fn&& fn)
    {
        for (int i = 0; i < n; ++i) buf[(size_t) i] = 0.5f * (L[i] + R[i]);
        float* ch[1] { buf.data() };
        juce::dsp::AudioBlock<float> block (ch, 1, (size_t) n);
        auto up = os.processSamplesUp (block);
        float* d = up.getChannelPointer (0);
        for (size_t i = 0; i < up.getNumSamples(); ++i) d[i] = fn (d[i]);
        os.processSamplesDown (block);
        std::copy (buf.begin(), buf.begin() + n, L); std::copy (buf.begin(), buf.begin() + n, R);
    }
private:
    juce::dsp::Oversampling<float> os { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    std::vector<float> buf;
};

//==============================================================================
// Blocks
class GateBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { g.prepare (s); }
    void reset() override { g.reset(); }
    void process (float* L, float* R, int n) noexcept override
    {
        g.setThresholdDb (get (0));
        for (int i = 0; i < n; ++i) { const float m = 0.5f * (L[i] + R[i]); const float y = g.process (m); const float k = std::abs (m) > 1.0e-9f ? y / m : g.currentGain(); L[i] *= k; R[i] *= k; }
    }
private:
    apollo::NoiseGate g;
};

class CompBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { c.prepare (s); }
    void process (float* L, float* R, int n) noexcept override
    {
        c.setTimes (get (2), get (3)); c.set (get (0), get (1), get (4), get (5));
        monoRun (L, R, n, [&] (float x) { return c.process (x); });
    }
private:
    apollo::Compressor c;
};

template <typename Drive>
class DriveBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int maxBlock) override { d.prepare (s * 4.0); os.prepare (maxBlock); }
    void reset() override { d.reset(); }
    int latency() const override { return os.latency(); }
    void process (float* L, float* R, int n) noexcept override
    {
        d.set (get (0), get (1), get (2));
        os.run (L, R, n, [&] (float x) { return d.process (x); });
    }
private:
    Drive d; Oversampled os;
};

class BoostBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { b.prepare (s); }
    void process (float* L, float* R, int n) noexcept override { b.set (get (0), get (1)); monoRun (L, R, n, [&] (float x) { return b.process (x); }); }
private:
    apollo::Boost b;
};

class AmpBlock final : public Block
{
public:
    AmpBlock (const ModelInfo& m, apollo::AmpType t) : Block (m), type (t) {}
    void prepare (double s, int maxBlock) override { amp.prepare (s * 4.0); amp.setType (type); amp.reset(); os.prepare (maxBlock); }
    void reset() override { amp.reset(); }
    int latency() const override { return os.latency(); }
    void process (float* L, float* R, int n) noexcept override
    {
        amp.setParams ({ get (0), get (1), get (2), get (3), get (4), get (5) });
        os.run (L, R, n, [&] (float x) { return amp.process (x); });
        for (int i = 0; i < n; ++i) { L[i] *= 0.35f; R[i] *= 0.35f; }   // raw amp output is hot without a speaker
    }
private:
    apollo::AmpType type; apollo::Amp amp; Oversampled os;
};

/** NAM capture: plays a Neural Amp Modeler (.nam) capture of a real amp, pedal or full rig. */
class NamBlock final : public Block
{
public:
    using Block::Block;
    juce::String fileKind() const override { return "nam"; }
    juce::String fileStatus() const override { return status; }
    void prepare (double s, int maxBlock) override
    {
        mb = maxBlock; tmp.assign ((size_t) maxBlock, 0.0f); inG.prepare (s); outG.prepare (s); ready = true;
        fileChanged(); commitFile();
    }
    void fileChanged() override
    {
        pending.reset(); hasPending = false;
        if (! ready) return;
        if (userFile.isEmpty()) { status = "No capture loaded - the signal passes straight through."; hasPending = true; return; }
        std::string err;
        pending = NamModel::load (userFile.toStdString(), fs, mb, err);
        hasPending = true;
        if (pending == nullptr) status = "Couldn't load " + juce::File (userFile).getFileName() + ": " + juce::String (err);
        else if (std::abs (pending->modelRate - fs) > 1.0) status = "Made at " + juce::String (pending->modelRate / 1000.0, 1) + " kHz - set your interface to that rate for the true tone.";
        else status = {};
    }
    void commitFile() override { if (hasPending) { std::swap (model, pending); hasPending = false; } }
    void process (float* L, float* R, int n) noexcept override
    {
        inG.set (apollo::dbToGain (get (0)));
        const float norm = get (2) > 0.5f && model != nullptr && model->hasLoudness ? apollo::dbToGain ((float) (-18.0 - model->loudness)) : 1.0f;
        outG.set (apollo::dbToGain (get (1)) * (model != nullptr ? 0.5f * norm : 1.0f));
        for (int i = 0; i < n; ++i) tmp[(size_t) i] = 0.5f * (L[i] + R[i]) * inG.next();
        if (model != nullptr) model->process (tmp.data(), n);
        for (int i = 0; i < n; ++i) { const float y = tmp[(size_t) i] * outG.next(); L[i] = y; R[i] = y; }
    }
private:
    std::unique_ptr<NamModel> model, pending; bool hasPending = false, ready = false; int mb = 512;
    std::vector<float> tmp; apollo::Smooth inG, outG; juce::String status;
};

/** Cabinet: five built-in IRs (all loaded, so switching is instant), two mics blended, room, cuts. */
class CabBlock final : public Block
{
public:
    using Block::Block;
    static constexpr int numCabs = 11, userCab = 10;
    juce::String fileKind() const override { return "ir"; }
    void prepare (double s, int maxBlock) override
    {
        static const char* const irs[numCabs] { "cab_recto_412_wav", "cab_brit_412_wav", "cab_blues_112_wav", "cab_ember_412_wav", "cab_open_212_wav",
                                                "cab_blue_212_wav", "cab_crystal_212_wav", "cab_tweed_410_wav", "cab_fury_412_wav", "cab_titan_810_wav", "cab_recto_412_wav" };
        juce::dsp::ProcessSpec spec { s, (juce::uint32) maxBlock, 1 };
        for (int i = 0; i < numCabs; ++i)
        {
            conv[i] = std::make_unique<juce::dsp::Convolution> (juce::dsp::Convolution::NonUniform { 256 });
            conv[i]->prepare (spec);
            int size = 0;
            if (auto* d = BinaryData::getNamedResource (irs[i], size))
                conv[i]->loadImpulseResponse (d, (size_t) size, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no, 0, juce::dsp::Convolution::Normalise::yes);
        }
        a.assign ((size_t) maxBlock, 0.0f); b.assign ((size_t) maxBlock, 0.0f);
        room.prepare (s, 0.3); room.set (0.5f, 0.4f, 1.0f);
        mixS.prepare (s); roomS.prepare (s); level.prepare (s);
        current = juce::roundToInt (get (0)); setMics (-1, -1);
        ready = true;
        fileChanged();
    }
    /** Loads the user's own impulse response (WAV/AIFF) into the "User IR" slot. Message thread. */
    void fileChanged() override
    {
        const juce::File f (userFile);
        if (ready && f.existsAsFile())
            conv[userCab]->loadImpulseResponse (f, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0, juce::dsp::Convolution::Normalise::yes);
    }
    void reset() override { for (auto& c : conv) if (c) c->reset(); room.reset(); }
    void process (float* L, float* R, int n) noexcept override
    {
        const int want = juce::jlimit (0, numCabs - 1, juce::roundToInt (get (0)));
        if (want != current) { previous = current; current = want; xf = xfLen; }
        setMics (juce::roundToInt (get (1)), juce::roundToInt (get (2)));
        loCut.setHighpass (get (5), 0.7071, fs); hiCut.setLowpass (get (6), 0.7071, fs);
        mixS.set (get (3)); roomS.set (get (4)); level.set (juce::Decibels::decibelsToGain (get (7)));
        for (int i = 0; i < n; ++i) a[(size_t) i] = b[(size_t) i] = 0.5f * (L[i] + R[i]);
        convolve (current, a.data(), n);
        if (xf > 0) convolve (previous, b.data(), n);
        for (int i = 0; i < n; ++i)
        {
            float x = a[(size_t) i];
            if (xf > 0) { const float t = (float) xf / (float) xfLen; x = (1.0f - t) * x + t * b[(size_t) i]; --xf; }
            const double c = hiCut.process (loCut.process (x));
            double ma = c, mb = c;
            for (auto& f : eq[0]) ma = f.process (ma);
            for (auto& f : eq[1]) mb = f.process (mb);
            const float mm = mixS.next();
            float y = (float) ((1.0 - mm) * ma + mm * mb);
            float rl = y, rr = y; room.process (y, y, rl, rr);
            const float rm = roomS.next() * 0.55f, g = 5.0f * level.next();
            L[i] = (y + rm * (rl - y)) * g; R[i] = (y + rm * (rr - y)) * g;
        }
    }
private:
    void convolve (int which, float* d, int n)
    {
        float* ch[1] { d };
        juce::dsp::AudioBlock<float> blk (ch, 1, (size_t) n);
        conv[which]->process (juce::dsp::ProcessContextReplacing<float> (blk));
    }
    void setMics (int ma, int mb)
    {
        for (int slot = 0; slot < 2; ++slot)
        {
            const int t = slot == 0 ? ma : mb;
            if (t == micType[slot] && t >= 0) continue;
            const int type = t < 0 ? juce::roundToInt (get (slot + 1)) : t;
            micType[slot] = type;
            auto& c = eq[slot];
            switch (type)
            {
                case 1:  c[0].setHighpass (80.0, 0.7, fs); c[1].setPeak (2800.0, 1.0, 1.5, fs); c[2].setHighShelf (4200.0, -5.0, fs); c[3].setLowpass (9500.0, 0.7, fs); break;
                case 2:  c[0].setLowShelf (160.0, 2.5, fs); c[1].setPeak (900.0, 0.8, 0.8, fs); c[2].setHighShelf (3000.0, -6.0, fs); c[3].setLowpass (8500.0, 0.7, fs); break;
                case 3:  c[0].setLowShelf (120.0, 1.0, fs); c[1].setPeak (450.0, 1.0, -1.0, fs); c[2].setPeak (9000.0, 0.8, 2.5, fs); c[3].setLowpass (17000.0, 0.7, fs); break;
                default: c[0].setHighpass (70.0, 0.7, fs); c[1].setPeak (400.0, 1.0, -1.0, fs); c[2].setPeak (5200.0, 1.0, 4.0, fs); c[3].setLowpass (11500.0, 0.7, fs); break;
            }
        }
    }
    std::unique_ptr<juce::dsp::Convolution> conv[numCabs];
    std::vector<float> a, b;
    apollo::Biquad eq[2][4], loCut, hiCut; int micType[2] { -1, -1 };
    apollo::Reverb room; Smooth mixS, roomS, level;
    int current = 0, previous = 0, xf = 0, xfLen = 2048; bool ready = false;
};

template <typename Fx>
class StereoFxBlock : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { fx.prepare (s); }
    void reset() override { fx.reset(); }
protected:
    void loop (float* L, float* R, int n) noexcept { for (int i = 0; i < n; ++i) fx.process (L[i], R[i], L[i], R[i]); }
    Fx fx;
};

class ChorusBlock final : public StereoFxBlock<apollo::Chorus>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1), get (2)); loop (L, R, n); } };

class PhaserBlock final : public StereoFxBlock<apollo::Phaser>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1), get (2), get (3), get (4) > 0.5f ? 8 : 4); loop (L, R, n); } };

class FlangerBlock final : public StereoFxBlock<apollo::Flanger>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1), get (2), get (3)); loop (L, R, n); } };

class TremoloBlock final : public StereoFxBlock<apollo::Tremolo>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1), get (2), get (3) > 0.5f); loop (L, R, n); } };

class VibratoBlock final : public StereoFxBlock<apollo::Vibrato>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1)); loop (L, R, n); } };

class DoublerBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { d.prepare (s); }
    void reset() override { d.reset(); }
    void process (float* L, float* R, int n) noexcept override
    { d.set (get (0), get (1), get (2)); for (int i = 0; i < n; ++i) d.process (0.5f * (L[i] + R[i]), L[i], R[i]); }
private:
    apollo::Doubler d;
};

class HarmonyBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { v.prepare (s); }
    void reset() override { v.reset(); }
    void process (float* L, float* R, int n) noexcept override
    {
        v.set (get (4), std::round (get (0)), get (1), std::round (get (2)), get (3));
        monoRun (L, R, n, [&] (float x) { return v.process (x); });
    }
private:
    apollo::MultiVoicer v;
};

class OctaverBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { o.prepare (s); }
    void reset() override { o.reset(); }
    void process (float* L, float* R, int n) noexcept override { o.set (get (0), get (1), get (2)); monoRun (L, R, n, [&] (float x) { return o.process (x); }); }
private:
    apollo::Octaver o;
};

class WahBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { w.prepare (s); }
    void reset() override { w.reset(); }
    void process (float* L, float* R, int n) noexcept override { w.set (get (0), get (1), get (2), get (3)); monoRun (L, R, n, [&] (float x) { return w.process (x); }); }
private:
    apollo::Wah w;
};

class GraphicEqBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { for (auto& e : eq) e.prepare (s); }
    void process (float* L, float* R, int n) noexcept override
    {
        for (auto& e : eq) for (int b = 0; b < apollo::GraphicEQ::numBands; ++b) e.setBand (b, get (b));
        for (int i = 0; i < n; ++i) { L[i] = eq[0].process (L[i]); R[i] = eq[1].process (R[i]); }
        const float g = juce::Decibels::decibelsToGain (get (apollo::GraphicEQ::numBands));
        for (int i = 0; i < n; ++i) { L[i] *= g; R[i] *= g; }
    }
private:
    apollo::GraphicEQ eq[2];
};

class ParamEqBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { for (auto& e : eq) e.prepare (s); }
    void process (float* L, float* R, int n) noexcept override
    {
        for (auto& e : eq) e.set (get (0), get (1), get (2), get (3), get (4), get (5), get (6));
        for (int i = 0; i < n; ++i) { L[i] = eq[0].process (L[i]); R[i] = eq[1].process (R[i]); }
    }
private:
    apollo::ParamEQ eq[2];
};

class DigitalDelayBlock final : public StereoFxBlock<apollo::Delay>
{
public:
    using StereoFxBlock::StereoFxBlock;
    void process (float* L, float* R, int n) noexcept override { fx.setTone (get (3)); fx.set (syncedMs (get (0), get (5)), get (1), get (2), get (4) > 0.5f); loop (L, R, n); }
};

class TapeDelayBlock final : public StereoFxBlock<apollo::TapeDelay>
{
public:
    TapeDelayBlock (const ModelInfo& m, bool analogMode) : StereoFxBlock (m), analog (analogMode) {}
    void process (float* L, float* R, int n) noexcept override { fx.set (syncedMs (get (0), get (5)), get (1), get (2), get (3), get (4), analog); loop (L, R, n); }
private:
    bool analog;
};

class HallBlock final : public Block
{
public:
    HallBlock (const ModelInfo& m, double sz) : Block (m), size (sz) {}
    void prepare (double s, int) override { r.prepare (s, size); }
    void reset() override { r.reset(); }
    void process (float* L, float* R, int n) noexcept override
    {
        r.set (get (0), get (1), get (2));
        r.setShimmer (numParams() > 3 && get (3) > 0.5f);
        for (int i = 0; i < n; ++i) r.process (L[i], R[i], L[i], R[i]);
    }
private:
    double size; apollo::Reverb r;
};

class SpringBlock final : public StereoFxBlock<apollo::SpringReverb>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1), get (2)); loop (L, R, n); } };

class VolumeBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { g.prepare (s); pan.prepare (s); }
    void process (float* L, float* R, int n) noexcept override
    {
        g.set (juce::Decibels::decibelsToGain (get (0), -60.0f)); pan.set (get (1));
        for (int i = 0; i < n; ++i)
        {
            const float k = g.next(), p = pan.next();
            L[i] *= k * std::min (1.0f, 1.0f - p); R[i] *= k * std::min (1.0f, 1.0f + p);
        }
    }
private:
    Smooth g, pan;
};

class RotaryBlock final : public StereoFxBlock<apollo::Rotary>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0) > 0.5f, get (1), get (2)); loop (L, R, n); } };

class UniVibeBlock final : public StereoFxBlock<apollo::UniVibe>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1), get (2) < 0.5f); loop (L, R, n); } };

class AutoSwellBlock final : public StereoFxBlock<apollo::AutoSwell>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1)); loop (L, R, n); } };

class ReverseDelayBlock final : public StereoFxBlock<apollo::ReverseDelay>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (syncedMs (get (0), get (3)), get (1), get (2)); loop (L, R, n); } };

class DualDelayBlock final : public StereoFxBlock<apollo::DualDelay>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1), get (2), get (3), get (4)); loop (L, R, n); } };

class BitCrusherBlock final : public StereoFxBlock<apollo::BitCrusher>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1), get (2)); loop (L, R, n); } };

class RingModBlock final : public StereoFxBlock<apollo::RingMod>
{ public: using StereoFxBlock::StereoFxBlock; void process (float* L, float* R, int n) noexcept override { fx.set (get (0), get (1)); loop (L, R, n); } };

class OptoCompBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { c.prepare (s); }
    void reset() override { c.reset(); }
    void process (float* L, float* R, int n) noexcept override { c.set (get (0), get (1), get (2)); monoRun (L, R, n, [&] (float x) { return c.process (x); }); }
private:
    apollo::OptoComp c;
};

/** Looper: Record / Play / Overdub / Stop switch plus Clear. Sits wherever you put it in the path. */
class LooperBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { lp.prepare (s); }
    void process (float* L, float* R, int n) noexcept override
    {
        lp.set ((int) std::round (get (0)), get (2) > 0.5f, get (1));
        for (int i = 0; i < n; ++i) lp.process (L[i], R[i], L[i], R[i]);
    }
private:
    apollo::Looper lp;
};

/** Pitch shifter: a fixed interval blended with the dry note (drop-tune one block, or a whammy-style harmony). */
class PitchBlock final : public Block
{
public:
    using Block::Block;
    void prepare (double s, int) override { t.prepare (s, true); mix.prepare (s); dry.prepare ((int) (0.2 * s)); }
    void reset() override { t.reset(); dry.reset(); }
    void process (float* L, float* R, int n) noexcept override
    {
        t.setSemitones (std::round (get (0))); mix.set (get (1));
        const int lat = t.latency();
        monoRun (L, R, n, [&] (float x) { dry.push (x); const float w = t.process (x), m = mix.next(); return (1.0f - m) * dry.at (lat) + m * w; });
    }
private:
    apollo::Transposer t; apollo::Smooth mix; apollo::DelayLine dry;
};

//==============================================================================
/** Every model, in picker order. */
inline const std::vector<ModelInfo>& catalog()
{
    static const std::vector<ModelInfo> list = []
    {
        auto P = [] (const char* id, const char* name, float mn, float mx, float def, const char* unit = "", float skew = 1.0f, float step = 0.0f)
        { ParamSpec p; p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skew = skew; p.step = step; return p; };
        auto C = [] (const char* id, const char* name, juce::StringArray ch, int def)
        { ParamSpec p; p.id = id; p.name = name; p.min = 0; p.max = (float) (ch.size() - 1); p.def = (float) def; p.step = 1; p.choices = ch; return p; };
        auto B = [] (const char* id, const char* name, bool def)
        { ParamSpec p; p.id = id; p.name = name; p.min = 0; p.max = 1; p.def = def ? 1.0f : 0.0f; p.step = 1; p.isBool = true; return p; };
        auto amp = [&] (const char* id, const char* name, const char* blurb, float g)
        {
            return ModelInfo { id, name, blurb, Category::Amp,
                { P ("gain", "Gain", 0, 1, g), P ("bass", "Bass", 0, 1, 0.5f), P ("mid", "Middle", 0, 1, 0.5f), P ("treble", "Treble", 0, 1, 0.55f),
                  P ("presence", "Presence", 0, 1, 0.5f), P ("master", "Master", 0, 1, 0.5f) } };
        };
        const juce::StringArray mics { "Dynamic", "Dynamic Off-Axis", "Ribbon", "Condenser" };
        std::vector<ModelInfo> v;
        const juce::StringArray sync { "Off", "1/2", "1/4", "1/8 dotted", "1/4 triplet", "1/8", "1/16" };
        v.push_back ({ "gate", "Noise Gate", "Closes between notes so high gain stays quiet.", Category::Dynamics, { P ("thresh", "Threshold", -90, -20, -58, "dB") } });
        v.push_back ({ "comp", "Compressor", "Evens out your dynamics and adds sustain.", Category::Dynamics,
            { P ("thresh", "Threshold", -50, 0, -24, "dB"), P ("ratio", "Ratio", 1, 20, 4, ":1", 0.5f), P ("attack", "Attack", 0.2f, 60, 12, "ms", 0.5f),
              P ("release", "Release", 20, 600, 150, "ms", 0.5f), P ("level", "Level", 0, 24, 6, "dB"), P ("blend", "Blend", 0, 1, 1, "%") } });
        v.push_back ({ "opto", "Opto Compressor", "Smooth, musical levelling (LA-2A style).", Category::Dynamics,
            { P ("reduction", "Peak Reduction", 0, 1, 0.45f), P ("gain", "Gain", 0, 24, 6, "dB"), P ("mix", "Mix", 0, 1, 1, "%") } });
        v.push_back ({ "swell", "Auto Swell", "Every note fades in, like riding the volume knob.", Category::Dynamics,
            { P ("attack", "Attack", 20, 1500, 280, "ms", 0.5f), P ("sens", "Sensitivity", -60, -15, -38, "dB") } });
        v.push_back ({ "boost", "Clean Boost", "Pushes the amp harder without adding its own dirt.", Category::Drive, { P ("gain", "Boost", 0, 20, 8, "dB"), P ("tone", "Tone", 0, 1, 0.5f) } });
        v.push_back ({ "green", "Green Drive", "Mid-humped overdrive, tightens the low end (TS-style).", Category::Drive,
            { P ("drive", "Drive", 0, 1, 0.3f), P ("tone", "Tone", 0, 1, 0.55f), P ("level", "Level", 0, 1, 0.7f) }, false, 0xff3fcf8a });
        v.push_back ({ "gold", "Gold Drive", "Transparent overdrive that keeps your clean tone in the mix.", Category::Drive,
            { P ("gain", "Gain", 0, 1, 0.35f), P ("treble", "Treble", 0, 1, 0.5f), P ("level", "Output", 0, 1, 0.55f) }, false, 0xffe3b23c });
        v.push_back ({ "dist", "Op-Amp Distortion", "Gritty, hard-clipped distortion with a filter knob.", Category::Drive,
            { P ("dist", "Distortion", 0, 1, 0.5f), P ("filter", "Filter", 0, 1, 0.4f), P ("level", "Level", 0, 1, 0.6f) } });
        v.push_back ({ "treble", "Treble Booster", "Germanium boost that pushes the upper mids (Rangemaster style).", Category::Drive,
            { P ("boost", "Boost", 0, 1, 0.6f), P ("range", "Range", 0, 1, 0.4f), P ("level", "Level", 0, 1, 0.6f) } });
        v.push_back ({ "octfuzz", "Octave Fuzz", "Fuzz with a ringing octave above (Octavia style).", Category::Drive,
            { P ("fuzz", "Fuzz", 0, 1, 0.6f), P ("tone", "Tone", 0, 1, 0.5f), P ("level", "Level", 0, 1, 0.55f) } });
        v.push_back ({ "fuzz", "Silicon Fuzz", "Thick, sustaining fuzz with a scooped tone control.", Category::Drive,
            { P ("sustain", "Sustain", 0, 1, 0.6f), P ("tone", "Tone", 0, 1, 0.5f), P ("level", "Volume", 0, 1, 0.55f) } });
        v.push_back (amp ("riot", "Riot", "High-gain, voiced after a Mesa Dual Rectifier.", 0.6f));
        v.push_back (amp ("cathedral", "Cathedral", "British crunch and lead, voiced after a Marshall JCM800.", 0.55f));
        v.push_back (amp ("soloist", "Soloist", "Chimey clean to breakup, voiced after a Fender Blues Junior.", 0.3f));
        v.push_back (amp ("ember", "Ember", "Thick, mid-forward British gain, voiced after an Orange Rockerverb.", 0.6f));
        v.push_back (amp ("fury", "Fury", "Very high gain with a tight low end, voiced after a Peavey 5150.", 0.6f));
        v.push_back (amp ("plexus", "Plexus", "Classic rock roar from the power amp, voiced after a Marshall Plexi.", 0.7f));
        {
            auto chime = amp ("chime", "Chime", "Bright, jangly breakup, voiced after a Vox AC30 Top Boost.", 0.45f);
            chime.params[2].name = "Cut"; chime.params[2].def = 0.35f;
            v.push_back (chime);
        }
        v.push_back (amp ("crystal", "Crystal", "Loud, sparkling clean with scooped mids, voiced after a Fender Twin.", 0.35f));
        v.push_back (amp ("titan", "Titan Bass", "Big, punchy bass amp, voiced after an Ampeg SVT.", 0.4f));
        v.push_back ({ "nam", "NAM Capture", "Plays a Neural Amp Modeler capture (.nam) of a real amp, pedal or full rig.", Category::Amp,
            { P ("input", "Input", -20, 20, 0, "dB"), P ("output", "Output", -20, 20, 0, "dB"), B ("norm", "Normalize", true) } });
        v.push_back ({ "cab", "Cabinet", "Speaker cabinet with two mics and room.", Category::Cab,
            { C ("model", "Cabinet", { "4x12 Riot", "4x12 Cathedral", "1x12 Soloist", "4x12 Ember", "2x12 Open Back", "2x12 Chime Blue", "2x12 Crystal", "4x10 Tweed", "4x12 Fury", "8x10 Titan Bass", "User IR" }, 0),
              C ("micA", "Mic A", mics, 0), C ("micB", "Mic B", mics, 3), P ("mix", "Mic Mix", 0, 1, 0.3f, "%"), P ("room", "Room", 0, 1, 0.12f, "%"),
              P ("locut", "Low Cut", 20, 300, 70, "Hz", 0.4f), P ("hicut", "High Cut", 2500, 20000, 12000, "Hz", 0.6f), P ("level", "Level", -12, 12, 0, "dB") } });
        v.push_back ({ "chorus", "Chorus", "Lush stereo chorus.", Category::Modulation,
            { P ("rate", "Rate", 0.05f, 6, 0.6f, "Hz", 0.5f), P ("depth", "Depth", 0, 1, 0.45f), P ("mix", "Mix", 0, 1, 0.5f, "%") } });
        v.push_back ({ "phaser", "Phaser", "Swirling 4 or 8-stage phaser.", Category::Modulation,
            { P ("rate", "Rate", 0.05f, 8, 0.5f, "Hz", 0.5f), P ("depth", "Depth", 0, 1, 0.7f), P ("fb", "Feedback", 0, 1, 0.35f), P ("mix", "Mix", 0, 1, 1, "%"), C ("stages", "Stages", { "4", "8" }, 0) } });
        v.push_back ({ "flanger", "Flanger", "Jet-plane sweep.", Category::Modulation,
            { P ("rate", "Rate", 0.05f, 5, 0.25f, "Hz", 0.5f), P ("depth", "Depth", 0, 1, 0.6f), P ("fb", "Feedback", 0, 1, 0.5f), P ("mix", "Mix", 0, 1, 0.6f, "%") } });
        v.push_back ({ "tremolo", "Tremolo", "Smooth to choppy volume pulse, mono or stereo.", Category::Modulation,
            { P ("rate", "Rate", 0.5f, 15, 4.5f, "Hz", 0.5f), P ("depth", "Depth", 0, 1, 0.6f), P ("shape", "Shape", 0, 1, 0.2f), B ("stereo", "Stereo", false) } });
        v.push_back ({ "vibrato", "Vibrato", "Pitch wobble.", Category::Modulation, { P ("rate", "Rate", 0.5f, 10, 5, "Hz", 0.5f), P ("depth", "Depth", 0, 1, 0.4f) } });
        v.push_back ({ "doubler", "Doubler", "Two extra takes spread left and right.", Category::Modulation,
            { P ("mix", "Mix", 0, 1, 0.6f, "%"), P ("spread", "Spread", 0, 1, 0.45f), P ("detune", "Detune", 0, 1, 0.35f) }, false, 0xff4fd1d9 });
        v.push_back ({ "rotary", "Rotary Speaker", "Spinning horn and drum, slow or fast.", Category::Modulation,
            { C ("speed", "Speed", { "Slow", "Fast" }, 0), P ("depth", "Depth", 0, 1, 0.7f), P ("mix", "Mix", 0, 1, 1, "%") } });
        v.push_back ({ "univibe", "Vibe", "Throbbing, lopsided phase swirl (Uni-Vibe style).", Category::Modulation,
            { P ("rate", "Rate", 0.3f, 10, 2.2f, "Hz", 0.5f), P ("depth", "Depth", 0, 1, 0.7f), C ("mode", "Mode", { "Chorus", "Vibrato" }, 0) } });
        v.push_back ({ "ringmod", "Ring Modulator", "Bell-like and robotic tones.", Category::Modulation,
            { P ("freq", "Frequency", 20, 2000, 220, "Hz", 0.4f), P ("mix", "Mix", 0, 1, 0.5f, "%") } });
        v.push_back ({ "crusher", "Bit Crusher", "Lo-fi bit depth and sample rate reduction.", Category::Filter,
            { P ("bits", "Bits", 2, 16, 8, "", 1, 1), P ("rate", "Sample Rate", 500, 48000, 8000, "Hz", 0.35f), P ("mix", "Mix", 0, 1, 1, "%") } });
        v.push_back ({ "pitch", "Pitch Shifter", "Shift by a fixed interval and blend with the dry note.", Category::Pitch,
            { P ("semi", "Interval", -24, 24, -12, "st", 1, 1), P ("mix", "Mix", 0, 1, 1, "%") } });
        v.push_back ({ "harmony", "Harmony", "Up to two pitch-shifted voices.", Category::Pitch,
            { P ("semi1", "Voice 1", -24, 24, -12, "st", 1, 1), P ("level1", "Level 1", 0, 1, 0.6f), P ("semi2", "Voice 2", -24, 24, 7, "st", 1, 1), P ("level2", "Level 2", 0, 1, 0),
              P ("dry", "Dry", 0, 1, 1) } });
        v.push_back ({ "octaver", "Octaver", "Sub octave and octave up.", Category::Pitch, { P ("dry", "Dry", 0, 1, 1), P ("down", "Oct Down", 0, 1, 0.6f), P ("up", "Oct Up", 0, 1, 0) } });
        v.push_back ({ "wah", "Wah", "Set the pedal position, or let your playing open it (auto).", Category::Filter,
            { P ("pos", "Position", 0, 1, 0.5f), P ("q", "Resonance", 0, 1, 0.5f), P ("auto", "Auto", 0, 1, 0), P ("mix", "Mix", 0, 1, 1, "%") } });
        {
            ModelInfo geq { "geq", "Graphic EQ", "Nine-band graphic EQ.", Category::Filter, {} };
            for (int i = 0; i < apollo::GraphicEQ::numBands; ++i)
            {
                const float f = apollo::GraphicEQ::freqs[(size_t) i];
                const auto label = f >= 1000.0f ? juce::String (f / 1000.0f, f >= 10000.0f ? 0 : 1) + "k" : juce::String ((int) f);
                geq.params.push_back (P (("b" + juce::String (i)).toRawUTF8(), label.toRawUTF8(), -12, 12, 0, "dB"));
            }
            geq.params.push_back (P ("level", "Level", -12, 12, 0, "dB"));
            v.push_back (geq);
        }
        v.push_back ({ "peq", "Parametric EQ", "Low cut, shelves, sweepable mid, high cut.", Category::Filter,
            { P ("locut", "Low Cut", 20, 400, 60, "Hz", 0.4f), P ("low", "Low", -12, 12, 0, "dB"), P ("midf", "Mid Freq", 200, 5000, 800, "Hz", 0.4f), P ("mid", "Mid", -12, 12, 0, "dB"),
              P ("q", "Mid Q", 0.3f, 4, 0.9f, "", 0.6f), P ("high", "High", -12, 12, 0, "dB"), P ("hicut", "High Cut", 2000, 20000, 14000, "Hz", 0.6f) } });
        v.push_back ({ "delay", "Digital Delay", "Clean stereo repeats, optional ping-pong.", Category::Delay,
            { P ("time", "Time", 20, 1500, 380, "ms", 0.5f), P ("fb", "Repeats", 0, 0.95f, 0.32f, "%"), P ("mix", "Mix", 0, 1, 0.25f, "%"), P ("tone", "Tone", 0, 1, 0.45f), B ("ping", "Ping Pong", false),
              C ("sync", "Tempo Sync", sync, 0) }, true });
        v.push_back ({ "tape", "Tape Delay", "Warm, wobbly repeats that darken and saturate.", Category::Delay,
            { P ("time", "Time", 40, 2000, 420, "ms", 0.5f), P ("fb", "Repeats", 0, 1.05f, 0.4f, "%"), P ("mix", "Mix", 0, 1, 0.3f, "%"), P ("age", "Age", 0, 1, 0.4f), P ("wow", "Wow & Flutter", 0, 1, 0.45f), C ("sync", "Tempo Sync", sync, 0) }, true });
        v.push_back ({ "analog", "Analog Delay", "Dark, soft bucket-brigade style repeats.", Category::Delay,
            { P ("time", "Time", 30, 800, 320, "ms", 0.5f), P ("fb", "Repeats", 0, 1.05f, 0.45f, "%"), P ("mix", "Mix", 0, 1, 0.3f, "%"), P ("age", "Darkness", 0, 1, 0.5f), P ("wow", "Modulation", 0, 1, 0.2f), C ("sync", "Tempo Sync", sync, 0) }, true });
        v.push_back ({ "reverse", "Reverse Delay", "What you play comes back backwards.", Category::Delay,
            { P ("time", "Time", 100, 2000, 600, "ms", 0.5f), P ("fb", "Repeats", 0, 0.9f, 0.15f, "%"), P ("mix", "Mix", 0, 1, 0.5f, "%"), C ("sync", "Tempo Sync", sync, 0) }, true });
        v.push_back ({ "dual", "Dual Delay", "Separate left and right delay times with cross-feedback.", Category::Delay,
            { P ("left", "Left Time", 20, 2000, 375, "ms", 0.5f), P ("right", "Right Time", 20, 2000, 500, "ms", 0.5f), P ("fb", "Repeats", 0, 0.95f, 0.35f, "%"),
              P ("cross", "Cross", 0, 1, 0.3f, "%"), P ("mix", "Mix", 0, 1, 0.28f, "%") }, true });
        v.push_back ({ "hall", "Hall Reverb", "Big, smooth hall with optional shimmer.", Category::Reverb,
            { P ("decay", "Decay", 0.3f, 8, 2.2f, "s", 0.5f), P ("tone", "Tone", 0, 1, 0.5f), P ("mix", "Mix", 0, 1, 0.25f, "%"), B ("shimmer", "Shimmer", false) }, true });
        v.push_back ({ "plate", "Plate Reverb", "Bright, dense studio plate.", Category::Reverb,
            { P ("decay", "Decay", 0.3f, 6, 1.6f, "s", 0.5f), P ("tone", "Tone", 0, 1, 0.7f), P ("mix", "Mix", 0, 1, 0.22f, "%"), B ("shimmer", "Shimmer", false) }, true });
        v.push_back ({ "room", "Room Reverb", "Small room ambience.", Category::Reverb,
            { P ("decay", "Decay", 0.2f, 3, 0.7f, "s", 0.5f), P ("tone", "Tone", 0, 1, 0.5f), P ("mix", "Mix", 0, 1, 0.2f, "%") }, true });
        v.push_back ({ "spring", "Spring Reverb", "Surfy amp-style spring tank.", Category::Reverb,
            { P ("decay", "Dwell", 0, 1, 0.5f), P ("tone", "Tone", 0, 1, 0.5f), P ("mix", "Mix", 0, 1, 0.3f, "%") }, true });
        v.push_back ({ "looper", "Looper", "Record a part and play over it. Up to 60 seconds.", Category::Utility,
            { C ("state", "Transport", { "Stop", "Record", "Play", "Overdub" }, 0), P ("level", "Loop Level", 0, 1.5f, 1.0f), B ("clear", "Clear", false) } });
        v.push_back ({ "volume", "Volume / Pan", "Level and stereo position.", Category::Utility, { P ("gain", "Level", -60, 12, 0, "dB"), P ("pan", "Pan", -1, 1, 0) } });
        return v;
    }();
    return list;
}

inline const ModelInfo* findModel (const juce::String& id)
{
    for (auto& m : catalog()) if (m.id == id) return &m;
    return nullptr;
}

inline std::unique_ptr<Block> createBlock (const juce::String& id)
{
    auto* m = findModel (id);
    if (m == nullptr) return {};
    const auto& i = *m;
    if (id == "gate")      return std::make_unique<GateBlock> (i);
    if (id == "comp")      return std::make_unique<CompBlock> (i);
    if (id == "boost")     return std::make_unique<BoostBlock> (i);
    if (id == "green")     return std::make_unique<DriveBlock<apollo::GreenDrive>> (i);
    if (id == "gold")      return std::make_unique<DriveBlock<apollo::GoldDrive>> (i);
    if (id == "dist")      return std::make_unique<DriveBlock<apollo::Distortion>> (i);
    if (id == "fuzz")      return std::make_unique<DriveBlock<apollo::Fuzz>> (i);
    if (id == "riot")      return std::make_unique<AmpBlock> (i, apollo::AmpType::Recto);
    if (id == "cathedral") return std::make_unique<AmpBlock> (i, apollo::AmpType::Brit);
    if (id == "soloist")   return std::make_unique<AmpBlock> (i, apollo::AmpType::Blues);
    if (id == "ember")     return std::make_unique<AmpBlock> (i, apollo::AmpType::Ember);
    if (id == "fury")      return std::make_unique<AmpBlock> (i, apollo::AmpType::Fury);
    if (id == "plexus")    return std::make_unique<AmpBlock> (i, apollo::AmpType::Plexus);
    if (id == "chime")     return std::make_unique<AmpBlock> (i, apollo::AmpType::Chime);
    if (id == "crystal")   return std::make_unique<AmpBlock> (i, apollo::AmpType::Crystal);
    if (id == "titan")     return std::make_unique<AmpBlock> (i, apollo::AmpType::Titan);
    if (id == "nam")       return std::make_unique<NamBlock> (i);
    if (id == "opto")      return std::make_unique<OptoCompBlock> (i);
    if (id == "swell")     return std::make_unique<AutoSwellBlock> (i);
    if (id == "treble")    return std::make_unique<DriveBlock<apollo::TrebleBooster>> (i);
    if (id == "octfuzz")   return std::make_unique<DriveBlock<apollo::OctaveFuzz>> (i);
    if (id == "rotary")    return std::make_unique<RotaryBlock> (i);
    if (id == "univibe")   return std::make_unique<UniVibeBlock> (i);
    if (id == "ringmod")   return std::make_unique<RingModBlock> (i);
    if (id == "crusher")   return std::make_unique<BitCrusherBlock> (i);
    if (id == "pitch")     return std::make_unique<PitchBlock> (i);
    if (id == "reverse")   return std::make_unique<ReverseDelayBlock> (i);
    if (id == "dual")      return std::make_unique<DualDelayBlock> (i);
    if (id == "looper")    return std::make_unique<LooperBlock> (i);
    if (id == "cab")       return std::make_unique<CabBlock> (i);
    if (id == "chorus")    return std::make_unique<ChorusBlock> (i);
    if (id == "phaser")    return std::make_unique<PhaserBlock> (i);
    if (id == "flanger")   return std::make_unique<FlangerBlock> (i);
    if (id == "tremolo")   return std::make_unique<TremoloBlock> (i);
    if (id == "vibrato")   return std::make_unique<VibratoBlock> (i);
    if (id == "doubler")   return std::make_unique<DoublerBlock> (i);
    if (id == "harmony")   return std::make_unique<HarmonyBlock> (i);
    if (id == "octaver")   return std::make_unique<OctaverBlock> (i);
    if (id == "wah")       return std::make_unique<WahBlock> (i);
    if (id == "geq")       return std::make_unique<GraphicEqBlock> (i);
    if (id == "peq")       return std::make_unique<ParamEqBlock> (i);
    if (id == "delay")     return std::make_unique<DigitalDelayBlock> (i);
    if (id == "tape")      return std::make_unique<TapeDelayBlock> (i, false);
    if (id == "analog")    return std::make_unique<TapeDelayBlock> (i, true);
    if (id == "hall")      return std::make_unique<HallBlock> (i, 1.0);
    if (id == "plate")     return std::make_unique<HallBlock> (i, 0.55);
    if (id == "room")      return std::make_unique<HallBlock> (i, 0.3);
    if (id == "spring")    return std::make_unique<SpringBlock> (i);
    if (id == "volume")    return std::make_unique<VolumeBlock> (i);
    return {};
}
} // namespace nexus
