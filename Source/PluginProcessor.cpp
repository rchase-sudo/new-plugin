#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

using APVTS = juce::AudioProcessorValueTreeState;
using namespace apollo;

namespace
{
constexpr float kCabMakeup = 5.0f;    // compensates juce::dsp::Convolution's IR normalisation

juce::AudioParameterFloatAttributes attrsFor (const juce::String& unit)
{
    // unit-less controls read like amp knobs (0-10); everything else shows its unit
    if (unit.isEmpty())
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v * 10.0f, 1); })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue() / 10.0f; });
    const int decimals = (unit == "Hz" || unit == "ms" || unit == "st") ? 0 : (unit == "s" ? 2 : 1);
    if (unit == "%") return juce::AudioParameterFloatAttributes().withLabel (unit)
        .withStringFromValueFunction ([] (float v, int) { return juce::String (v, v >= 99.95f ? 0 : 1) + "%"; })
        .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
    return juce::AudioParameterFloatAttributes()
        .withLabel (unit)
        .withStringFromValueFunction ([decimals, unit] (float v, int)
                                      { return (unit == "st" && v > 0.0f ? "+" : "") + juce::String (v, decimals) + (unit == ":1" ? "" : " ") + unit; })
        .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
}

std::unique_ptr<juce::AudioParameterFloat> pf (const char* id, const char* name, float lo, float hi, float def,
                                                 const char* unit = "", float skewMid = 0.0f, float step = 0.0f)
{
    juce::NormalisableRange<float> r (lo, hi, step);
    if (skewMid > 0.0f) r.setSkewForCentre (skewMid);
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def, attrsFor (unit));
}
std::unique_ptr<juce::AudioParameterBool> pb (const char* id, const char* name, bool def)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def);
}
std::unique_ptr<juce::AudioParameterChoice> pc (const char* id, const char* name, juce::StringArray c, int def)
{
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, c, def);
}
const char* const ampPrefix[3] { "rect", "blues", "brit" };
const char* const ampNames[3]  { "Riot", "Soloist", "Cathedral" };
}

APVTS::ParameterLayout ApolloAudioProcessor::createLayout()
{
    APVTS::ParameterLayout l;
    l.add (pf ("in_gain", "Input", -24.0f, 24.0f, 0.0f, "dB"), pf ("out_gain", "Output", -36.0f, 12.0f, -6.0f, "dB"),
           pc ("in_chan", "Input Channel", { "Left / 1", "Right / 2", "Both" }, 0),
           pc ("quality", "Oversampling", { "4x", "8x" }, 0));
    l.add (pf ("transpose", "Transpose", -12.0f, 12.0f, 0.0f, "st", 0.0f, 1.0f), pb ("transpose_hq", "Transpose High Quality", true));
    l.add (pb ("gate_on", "Gate", true), pf ("gate_thresh", "Gate Threshold", -90.0f, -20.0f, -58.0f, "dB"));

    l.add (pb ("mv_on", "Multi Voicer", false), pf ("mv_dry", "Voicer Dry", 0.0f, 1.0f, 1.0f),
           pf ("mv1_semi", "Voice 1 Interval", -24.0f, 24.0f, -12.0f, "st", 0.0f, 1.0f), pf ("mv1_level", "Voice 1 Level", 0.0f, 1.0f, 0.6f),
           pf ("mv2_semi", "Voice 2 Interval", -24.0f, 24.0f, 7.0f, "st", 0.0f, 1.0f),   pf ("mv2_level", "Voice 2 Level", 0.0f, 1.0f, 0.0f));

    l.add (pb ("comp_on", "Compressor", false), pf ("comp_thresh", "Comp Threshold", -50.0f, 0.0f, -24.0f, "dB"),
           pf ("comp_ratio", "Comp Ratio", 1.0f, 20.0f, 4.0f, ":1", 5.0f), pf ("comp_attack", "Comp Attack", 0.2f, 60.0f, 12.0f, "ms", 8.0f),
           pf ("comp_release", "Comp Release", 20.0f, 600.0f, 150.0f, "ms", 150.0f), pf ("comp_makeup", "Comp Level", 0.0f, 24.0f, 6.0f, "dB"),
           pf ("comp_mix", "Comp Blend", 0.0f, 1.0f, 1.0f));

    l.add (pb ("od1_on", "Green Drive", false), pf ("od1_drive", "Green Drive Gain", 0.0f, 1.0f, 0.15f),
           pf ("od1_tone", "Green Drive Tone", 0.0f, 1.0f, 0.55f), pf ("od1_level", "Green Drive Level", 0.0f, 1.0f, 0.7f));
    l.add (pb ("od2_on", "Gold Drive", false), pf ("od2_gain", "Gold Drive Gain", 0.0f, 1.0f, 0.35f),
           pf ("od2_treble", "Gold Drive Treble", 0.0f, 1.0f, 0.5f), pf ("od2_level", "Gold Drive Level", 0.0f, 1.0f, 0.55f));

    l.add (pb ("amp_on", "Amp", true), pc ("amp_type", "Amp Type", { "Riot", "Soloist", "Cathedral" }, 0));
    const float defs[3][6] { { 0.55f, 0.45f, 0.45f, 0.58f, 0.5f, 0.5f }, { 0.32f, 0.5f, 0.55f, 0.55f, 0.5f, 0.5f }, { 0.55f, 0.5f, 0.62f, 0.6f, 0.5f, 0.5f } };
    const char* const kn[6] { "gain", "bass", "mid", "treble", "presence", "master" };
    const char* const kN[6] { "Gain", "Bass", "Mid", "Treble", "Presence", "Master" };
    for (int a = 0; a < 3; ++a)
        for (int k = 0; k < 6; ++k)
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { juce::String (ampPrefix[a]) + "_" + kn[k], 1 },
                                                                juce::String (ampNames[a]) + " " + kN[k],
                                                                juce::NormalisableRange<float> (0.0f, 1.0f), defs[a][k], attrsFor ({})));

    l.add (pb ("cab_on", "Cab", true), pc ("cab_type", "Cabinet", { "4x12 Riot", "1x12 Soloist Open Back", "4x12 Cathedral", "User IR" }, 0),
           pf ("cab_locut", "Cab Low Cut", 20.0f, 300.0f, 70.0f, "Hz", 90.0f), pf ("cab_hicut", "Cab High Cut", 2500.0f, 20000.0f, 12000.0f, "Hz", 8000.0f),
           pf ("cab_level", "Cab Level", -18.0f, 18.0f, 0.0f, "dB"));
    l.add (pc ("cab_mic_a", "Mic A", { "Dynamic", "Dynamic Off-Axis", "Ribbon", "Condenser" }, 0),
           pc ("cab_mic_b", "Mic B", { "Dynamic", "Dynamic Off-Axis", "Ribbon", "Condenser" }, 3),
           pf ("cab_mic_mix", "Mic Mix", 0.0f, 100.0f, 30.0f, "%"), pf ("cab_room", "Room", 0.0f, 100.0f, 12.0f, "%"));

    l.add (pb ("eq_on", "EQ", false));
    for (int i = 0; i < GraphicEQ::numBands; ++i)
        l.add (pf (("eq_b" + juce::String (i)).toRawUTF8(), ("EQ " + juce::String (GraphicEQ::freqs[(size_t) i]) + " Hz").toRawUTF8(), -12.0f, 12.0f, 0.0f, "dB"));

    l.add (pb ("cho_on", "Chorus", false), pf ("cho_rate", "Chorus Rate", 0.05f, 6.0f, 0.6f, "Hz", 1.0f),
           pf ("cho_depth", "Chorus Depth", 0.0f, 1.0f, 0.45f), pf ("cho_mix", "Chorus Mix", 0.0f, 1.0f, 0.5f));
    l.add (pb ("dly_on", "Delay", false), pf ("dly_time", "Delay Time", 20.0f, 1500.0f, 380.0f, "ms", 400.0f),
           pf ("dly_fb", "Delay Feedback", 0.0f, 0.95f, 0.32f), pf ("dly_mix", "Delay Mix", 0.0f, 1.0f, 0.25f),
           pf ("dly_tone", "Delay Tone", 0.0f, 1.0f, 0.45f), pb ("dly_ping", "Delay Ping Pong", false));
    l.add (pb ("rev_on", "Reverb", true), pf ("rev_decay", "Reverb Decay", 0.3f, 8.0f, 1.8f, "s", 2.0f),
           pf ("rev_tone", "Reverb Tone", 0.0f, 1.0f, 0.5f), pf ("rev_mix", "Reverb Mix", 0.0f, 1.0f, 0.14f));
    return l;
}

const std::vector<FactoryPreset>& ApolloAudioProcessor::getFactoryPresets()
{
    static const std::vector<FactoryPreset> presets {
        { "Riot Rhythm",      { { "amp_type", 0 }, { "cab_type", 0 }, { "od1_on", 1 }, { "od1_drive", 0.05f }, { "od1_level", 0.78f }, { "rect_gain", 0.55f },
                                 { "rect_bass", 0.42f }, { "rect_mid", 0.42f }, { "rect_treble", 0.6f }, { "rev_on", 0 } } },
        { "Riot Lead",        { { "amp_type", 0 }, { "cab_type", 0 }, { "od1_on", 1 }, { "od1_drive", 0.2f }, { "od1_level", 0.75f }, { "rect_gain", 0.66f },
                                 { "rect_mid", 0.6f }, { "rect_presence", 0.45f }, { "dly_on", 1 }, { "dly_mix", 0.22f }, { "rev_mix", 0.18f } } },
        { "Cathedral Crunch",       { { "amp_type", 2 }, { "cab_level", 3.5f }, { "cab_type", 2 }, { "brit_gain", 0.45f }, { "gate_thresh", -64.0f }, { "rev_mix", 0.1f } } },
        { "Cathedral Lead", { { "amp_type", 2 }, { "cab_level", -6.0f }, { "cab_type", 2 }, { "brit_gain", 0.78f }, { "od1_on", 1 }, { "od1_drive", 0.25f }, { "od1_level", 0.72f },
                                 { "dly_on", 1 }, { "dly_time", 420.0f }, { "dly_mix", 0.2f }, { "rev_mix", 0.16f } } },
        { "Soloist Clean",       { { "amp_type", 1 }, { "cab_level", 4.0f }, { "cab_type", 1 }, { "blues_gain", 0.3f }, { "comp_on", 1 }, { "comp_thresh", -22.0f }, { "comp_ratio", 3.0f },
                                 { "gate_thresh", -70.0f }, { "rev_mix", 0.22f }, { "rev_decay", 2.2f } } },
        { "Soloist Breakup",     { { "amp_type", 1 }, { "cab_level", -5.0f }, { "cab_type", 1 }, { "blues_gain", 0.6f }, { "od2_on", 1 }, { "od2_gain", 0.3f }, { "od2_level", 0.55f },
                                 { "gate_thresh", -66.0f }, { "rev_mix", 0.2f } } },
        { "Glass Chorus",      { { "amp_type", 1 }, { "cab_level", 6.0f }, { "cab_type", 1 }, { "blues_gain", 0.26f }, { "blues_treble", 0.62f }, { "comp_on", 1 }, { "cho_on", 1 },
                                 { "dly_on", 1 }, { "dly_time", 450.0f }, { "dly_mix", 0.2f }, { "dly_ping", 1 }, { "gate_thresh", -70.0f }, { "rev_mix", 0.28f }, { "rev_decay", 3.0f } } },
        { "Octave Voicer Lead",{ { "amp_type", 0 }, { "cab_type", 0 }, { "mv_on", 1 }, { "mv1_semi", -12.0f }, { "mv1_level", 0.55f }, { "rect_gain", 0.6f },
                                 { "rect_mid", 0.58f }, { "dly_on", 1 }, { "dly_mix", 0.18f }, { "rev_mix", 0.16f } } },
    };
    return presets;
}

//==============================================================================
ApolloAudioProcessor::ApolloAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "APOLLO_TRINITY", createLayout())
{
    oversamplers[0] = std::make_unique<juce::dsp::Oversampling<float>> (1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversamplers[1] = std::make_unique<juce::dsp::Oversampling<float>> (1, 3, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
}

ApolloAudioProcessor::~ApolloAudioProcessor() { cancelPendingUpdate(); }

bool ApolloAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo())
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void ApolloAudioProcessor::prepareOversampledChain (int quality)
{
    activeQuality = quality;
    const double osFs = fs * (quality == 0 ? 4.0 : 8.0);
    od1.prepare (osFs); od2.prepare (osFs); amp.prepare (osFs);
    oversamplers[quality]->reset();
    osLatency = (int) std::lround (oversamplers[quality]->getLatencyInSamples());
    pendingLatency.store (osLatency + (transposeState > 0 ? transposer[transposeState - 1].latency() : 0));
}

void ApolloAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate; maxBlock = juce::jmax (16, samplesPerBlock);
    monoBuf.setSize (1, maxBlock);
    for (auto& o : oversamplers) o->initProcessing ((size_t) maxBlock);

    gate.prepare (fs); voicer.prepare (fs); comp.prepare (fs); eq.prepare (fs);
    chorus.prepare (fs); delay.prepare (fs); reverb.prepare (fs);
    transposer[0].prepare (fs, false); transposer[1].prepare (fs, true);
    tunerLp.setCutoff (2500.0, fs); tunerLp.reset(); tunerPhase = 0; muteGain.prepare (fs, 15.0f); muteGain.snap (1.0f);
    transposeState = 0;
    cabLoCut.reset(); cabHiCut.reset();
    micType = { -1, -1 };
    for (auto& chain : micEq) for (auto& b : chain) b.reset();
    micMix.prepare (fs, 40.0f); roomMix.prepare (fs, 40.0f);
    micMix.snap (0.01f * p ("cab_mic_mix")); roomMix.snap (0.01f * p ("cab_room"));
    room.prepare (fs); room.set (0.45f, 0.42f, 1.0f);
    inGain.prepare (fs); outGain.prepare (fs); cabLevel.prepare (fs);
    inGain.snap (dbToGain (p ("in_gain"))); outGain.snap (dbToGain (p ("out_gain"))); cabLevel.snap (dbToGain (p ("cab_level")));

    for (auto& s : ampSmooth) s.cur = -1.0f;
    activeAmp = (int) p ("amp_type");
    amp.setType ((AmpType) activeAmp);
    prepareOversampledChain ((int) p ("quality"));
    setLatencySamples (pendingLatency.load());

    cab.prepare ({ fs, (juce::uint32) maxBlock, 1 });
    cab.reset();
    loadedCab.store (-2);
    requestedCab.store ((int) p ("cab_type"));
    handleAsyncUpdate();
    fadeIn = 0;
}

void ApolloAudioProcessor::handleAsyncUpdate()
{
    const int want = requestedCab.load();
    if (want != loadedCab.load())
    {
        using C = juce::dsp::Convolution;
        if (want == kUserCabIndex)
        {
            juce::File f; { const juce::ScopedLock sl (irLock); f = userIR; }
            if (f.existsAsFile())
                cab.loadImpulseResponse (f, C::Stereo::no, C::Trim::yes, 0, C::Normalise::yes);
        }
        else
        {
            const void* data[3] { BinaryData::cab_recto_412_wav, BinaryData::cab_blues_112_wav, BinaryData::cab_brit_412_wav };
            const int size[3]   { BinaryData::cab_recto_412_wavSize, BinaryData::cab_blues_112_wavSize, BinaryData::cab_brit_412_wavSize };
            const int i = juce::jlimit (0, 2, want);
            cab.loadImpulseResponse (data[i], (size_t) size[i], C::Stereo::no, C::Trim::no, 0, C::Normalise::yes);
        }
        loadedCab.store (want);
    }
    if (getLatencySamples() != pendingLatency.load())
        setLatencySamples (pendingLatency.load());
}

void ApolloAudioProcessor::loadUserIR (const juce::File& f)
{
    { const juce::ScopedLock sl (irLock); userIR = f; }
    apvts.state.setProperty ("userIR", f.getFullPathName(), nullptr);
    loadedCab.store (-2);
    if (auto* prm = apvts.getParameter ("cab_type"))
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) kUserCabIndex));
    requestedCab.store (kUserCabIndex);
    triggerAsyncUpdate();
}

juce::String ApolloAudioProcessor::getUserIRName() const
{
    const juce::ScopedLock sl (irLock);
    return userIR.existsAsFile() ? userIR.getFileNameWithoutExtension() : juce::String ("No IR loaded");
}

void ApolloAudioProcessor::setMic (int slot, int type)
{
    auto& c = micEq[(size_t) slot];
    micType[(size_t) slot] = type;
    switch (type)
    {
        case 1:  // dynamic, off-axis: softer top
            c[0].setHighpass (80.0, 0.7, fs); c[1].setPeak (2800.0, 1.0, 1.5, fs); c[2].setHighShelf (4200.0, -5.0, fs); c[3].setLowpass (9500.0, 0.7, fs); break;
        case 2:  // ribbon: warm, rolled off
            c[0].setLowShelf (160.0, 2.5, fs); c[1].setPeak (900.0, 0.8, 0.8, fs); c[2].setHighShelf (3000.0, -6.0, fs); c[3].setLowpass (8500.0, 0.7, fs); break;
        case 3:  // condenser: full and airy
            c[0].setLowShelf (120.0, 1.0, fs); c[1].setPeak (450.0, 1.0, -1.0, fs); c[2].setPeak (9000.0, 0.8, 2.5, fs); c[3].setLowpass (17000.0, 0.7, fs); break;
        default: // dynamic, on-axis: tight lows, presence bite
            c[0].setHighpass (70.0, 0.7, fs); c[1].setPeak (400.0, 1.0, -1.0, fs); c[2].setPeak (5200.0, 1.0, 4.0, fs); c[3].setLowpass (11500.0, 0.7, fs); break;
    }
}

//==============================================================================
void ApolloAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels(), total = buffer.getNumSamples();
    if (total == 0 || numOut == 0) return;

    const int chan = (int) p ("in_chan");
    float* l = buffer.getWritePointer (0);
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int pos = 0; pos < total; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - pos);
        float* mono = monoBuf.getWritePointer (0);
        if (numIn >= 2 && r != nullptr)
        {
            if (chan == 0)      juce::FloatVectorOperations::copy (mono, l + pos, n);
            else if (chan == 1) juce::FloatVectorOperations::copy (mono, r + pos, n);
            else for (int i = 0; i < n; ++i) mono[i] = 0.5f * (l[pos + i] + r[pos + i]);
        }
        else if (numIn >= 1) juce::FloatVectorOperations::copy (mono, l + pos, n);
        else juce::FloatVectorOperations::clear (mono, n);

        processChunk (mono, l + pos, (r != nullptr && numOut > 1) ? r + pos : nullptr, n);
    }
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, total);
}

void ApolloAudioProcessor::processChunk (float* mono, float* outL, float* outR, int n)
{
    // ---------- parameter pickup (once per chunk) ----------
    inGain.set (dbToGain (p ("in_gain"))); outGain.set (dbToGain (p ("out_gain"))); cabLevel.set (dbToGain (p ("cab_level")));
    const bool gateOn = p ("gate_on") > 0.5f, mvOn = p ("mv_on") > 0.5f, compOn = p ("comp_on") > 0.5f;
    const bool od1On = p ("od1_on") > 0.5f, od2On = p ("od2_on") > 0.5f, ampOn = p ("amp_on") > 0.5f, cabOn = p ("cab_on") > 0.5f;
    const bool eqOn = p ("eq_on") > 0.5f, choOn = p ("cho_on") > 0.5f, dlyOn = p ("dly_on") > 0.5f, revOn = p ("rev_on") > 0.5f;

    gate.setThresholdDb (p ("gate_thresh"));
    {
        const float st = std::round (p ("transpose"));
        const int want = std::abs (st) < 0.5f ? 0 : (p ("transpose_hq") > 0.5f ? 2 : 1);
        if (want != transposeState)
        {
            transposeState = want; fadeIn = 0;
            if (want > 0) transposer[want - 1].reset();
            pendingLatency.store (osLatency + (want > 0 ? transposer[want - 1].latency() : 0));
            triggerAsyncUpdate();
        }
        if (transposeState > 0) transposer[transposeState - 1].setSemitones (st);
    }
    voicer.set (p ("mv_dry"), std::round (p ("mv1_semi")), p ("mv1_level"), std::round (p ("mv2_semi")), p ("mv2_level"));
    comp.setTimes (p ("comp_attack"), p ("comp_release"));
    comp.set (p ("comp_thresh"), p ("comp_ratio"), p ("comp_makeup"), p ("comp_mix"));

    const int quality = (int) p ("quality");
    if (quality != activeQuality) { prepareOversampledChain (quality); fadeIn = 0; triggerAsyncUpdate(); }

    const int ampType = juce::jlimit (0, 2, (int) p ("amp_type"));
    if (ampType != activeAmp) { activeAmp = ampType; amp.setType ((AmpType) ampType); amp.reset(); fadeIn = 0; for (auto& s : ampSmooth) s.cur = -1.0f; }

    od1.set (p ("od1_drive"), p ("od1_tone"), p ("od1_level"));
    od2.set (p ("od2_gain"), p ("od2_treble"), p ("od2_level"));
    {
        static const char* const ids[3][6] {
            { "rect_gain", "rect_bass", "rect_mid", "rect_treble", "rect_presence", "rect_master" },
            { "blues_gain", "blues_bass", "blues_mid", "blues_treble", "blues_presence", "blues_master" },
            { "brit_gain", "brit_bass", "brit_mid", "brit_treble", "brit_presence", "brit_master" } };
        const float a = 1.0f - std::exp (-(float) n / (0.03f * (float) fs));
        float v[6];
        for (int k = 0; k < 6; ++k)
        {
            auto& s = ampSmooth[(size_t) k]; const float t = p (ids[ampType][k]);
            if (s.cur < 0.0f) s.cur = t; else s.cur += a * (t - s.cur);
            v[k] = s.cur;
        }
        amp.setParams ({ v[0], v[1], v[2], v[3], v[4], v[5] });
    }

    const int cabType = (int) p ("cab_type");
    if (cabType != requestedCab.load()) { requestedCab.store (cabType); triggerAsyncUpdate(); }
    cabLoCut.setHighpass (p ("cab_locut"), 0.7071, fs);
    cabHiCut.setLowpass (p ("cab_hicut"), 0.7071, fs);
    for (int m = 0; m < 2; ++m) { const int t = (int) p (m == 0 ? "cab_mic_a" : "cab_mic_b"); if (t != micType[(size_t) m]) setMic (m, t); }
    micMix.set (0.01f * p ("cab_mic_mix")); roomMix.set (0.01f * p ("cab_room"));

    for (int i = 0; i < GraphicEQ::numBands; ++i)
    {
        static const char* const ids[GraphicEQ::numBands] { "eq_b0", "eq_b1", "eq_b2", "eq_b3", "eq_b4", "eq_b5", "eq_b6", "eq_b7", "eq_b8" };
        eq.setBand (i, p (ids[i]));
    }
    chorus.set (p ("cho_rate"), p ("cho_depth"), choOn ? p ("cho_mix") : 0.0f);
    delay.setTone (p ("dly_tone"));
    delay.set (p ("dly_time"), p ("dly_fb"), dlyOn ? p ("dly_mix") : 0.0f, p ("dly_ping") > 0.5f);
    reverb.set (p ("rev_decay"), p ("rev_tone"), revOn ? p ("rev_mix") : 0.0f);

    // ---------- input, gate, voicer, compressor (base rate) ----------
    float inPeak = 0.0f;
    const bool tunerOn = tunerActive.load();
    int tunerCount = 0;
    muteGain.set (tunerOn && tunerMute.load() ? 0.0f : 1.0f);
    for (int i = 0; i < n; ++i)
    {
        float x = mono[i] * inGain.next();
        inPeak = std::max (inPeak, std::abs (x));
        if (tunerOn)
        {
            const float lp = (float) tunerLp.lp (x);
            if (++tunerPhase >= tunerDecimation) { tunerPhase = 0; if (tunerCount < (int) tunerScratch.size()) tunerScratch[(size_t) tunerCount++] = lp; }
        }
        if (transposeState > 0) x = transposer[transposeState - 1].process (x);
        if (gateOn)  x = gate.process (x);
        if (mvOn)    x = voicer.process (x);
        if (compOn)  x = comp.process (x);
        mono[i] = x;
    }
    meterIn.store (inPeak);
    if (tunerCount > 0)
    {
        int s1, n1, s2, n2;
        tunerFifo.prepareToWrite (tunerCount, s1, n1, s2, n2);
        if (n1 > 0) std::copy (tunerScratch.begin(), tunerScratch.begin() + n1, tunerData.begin() + s1);
        if (n2 > 0) std::copy (tunerScratch.begin() + n1, tunerScratch.begin() + n1 + n2, tunerData.begin() + s2);
        tunerFifo.finishedWrite (n1 + n2);
    }
    gateGainMeter.store (gateOn ? gate.currentGain() : 1.0f);
    compGrMeter.store (compOn ? comp.gainReductionDb() : 0.0f);

    // ---------- drives + amp (oversampled) ----------
    if (od1On || od2On || ampOn)
    {
        float* chans[1] { mono };
        juce::dsp::AudioBlock<float> block (chans, 1, (size_t) n);
        auto& os = *oversamplers[activeQuality];
        auto up = os.processSamplesUp (block);
        float* d = up.getChannelPointer (0);
        const int m = (int) up.getNumSamples();
        for (int i = 0; i < m; ++i)
        {
            float x = d[i];
            if (od1On) x = od1.process (x);
            if (od2On) x = od2.process (x);
            if (ampOn) x = amp.process (x);
            d[i] = x;
        }
        os.processSamplesDown (block);
    }

    // ---------- cabinet ----------
    if (cabOn)
    {
        float* chans[1] { mono };
        juce::dsp::AudioBlock<float> block (chans, 1, (size_t) n);
        cab.process (juce::dsp::ProcessContextReplacing<float> (block));
        for (int i = 0; i < n; ++i)
        {
            const double x = cabHiCut.process (cabLoCut.process (mono[i]));
            double a = x, b = x;
            for (auto& f : micEq[0]) a = f.process (a);
            for (auto& f : micEq[1]) b = f.process (b);
            const float mm = micMix.next();
            float y = (float) ((1.0 - mm) * a + mm * b);
            float rl = y, rr = y;
            room.process (y, y, rl, rr);                          // wet-only ambience
            y += roomMix.next() * 0.55f * (0.5f * (rl + rr) - y);
            mono[i] = y * kCabMakeup * cabLevel.next();
        }
    }
    else if (ampOn)
        for (int i = 0; i < n; ++i) mono[i] *= 0.35f;      // raw amp output is much hotter without a speaker

    // ---------- EQ, stereo effects, output ----------
    float outPeak = 0.0f;
    const int fadeLen = (int) (0.02 * fs);
    for (int i = 0; i < n; ++i)
    {
        float x = mono[i];
        if (eqOn) x = eq.process (x);
        if (fadeIn < fadeLen) { x *= (float) fadeIn / (float) fadeLen; ++fadeIn; }
        float a = x, b = x;
        if (choOn) chorus.process (a, b, a, b);
        if (dlyOn) delay.process (a, b, a, b);
        if (revOn) reverb.process (a, b, a, b);
        const float g = outGain.next() * muteGain.next();
        a *= g; b *= g;
        // safety limiter: transparent below -1.5 dBFS, never exceeds full scale
        auto lim = [] (float v) noexcept { const float t = 0.84f, av = std::abs (v); if (av <= t) return v; const float o = (av - t) / (1.0f - t); return std::copysign (t + (1.0f - t) * std::tanh (o), v); };
        a = lim (a); b = lim (b);
        outPeak = std::max (outPeak, std::max (std::abs (a), std::abs (b)));
        if (outR != nullptr) { outL[i] = a; outR[i] = b; }
        else                   outL[i] = 0.5f * (a + b);
    }
    meterOut.store (outPeak);
}

//==============================================================================
int ApolloAudioProcessor::getNumPrograms() { return (int) getFactoryPresets().size(); }
const juce::String ApolloAudioProcessor::getProgramName (int i)
{
    const auto& ps = getFactoryPresets();
    return juce::isPositiveAndBelow (i, (int) ps.size()) ? juce::String (ps[(size_t) i].name) : juce::String();
}

void ApolloAudioProcessor::setCurrentProgram (int index)
{
    const auto& ps = getFactoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) ps.size())) return;
    currentProgram = index;
    static const juce::StringArray keep { "in_gain", "out_gain", "in_chan", "quality", "transpose", "transpose_hq" };   // rig-level settings survive preset changes
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keep.contains (rp->getParameterID()))
                rp->setValueNotifyingHost (rp->getDefaultValue());
    for (const auto& kv : ps[(size_t) index].values)
        if (auto* rp = apvts.getParameter (kv.first))
            rp->setValueNotifyingHost (rp->convertTo0to1 (kv.second));
}

void ApolloAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void ApolloAudioProcessor::applyState (const juce::ValueTree& tree)
{
    if (! tree.isValid() || ! tree.hasType (apvts.state.getType())) return;
    apvts.replaceState (tree);
    currentProgram = (int) apvts.state.getProperty ("program", 0);
    const juce::String path = apvts.state.getProperty ("userIR", "").toString();
    { const juce::ScopedLock sl (irLock); userIR = path.isNotEmpty() ? juce::File (path) : juce::File(); }
    loadedCab.store (-2);
    requestedCab.store ((int) p ("cab_type"));
    triggerAsyncUpdate();
}

void ApolloAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) applyState (juce::ValueTree::fromXml (*xml));
}

bool ApolloAudioProcessor::savePresetToFile (const juce::File& f)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml()) return xml->writeTo (f);
    return false;
}

bool ApolloAudioProcessor::loadPresetFromFile (const juce::File& f)
{
    if (auto xml = juce::XmlDocument::parse (f))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (tree.isValid() && tree.hasType (apvts.state.getType())) { applyState (tree); return true; }
    }
    return false;
}

juce::AudioProcessorEditor* ApolloAudioProcessor::createEditor() { return new ApolloAudioProcessorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ApolloAudioProcessor(); }
