#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"
#include "Remote.h"

#if JUCE_MAC
namespace apollo { void preventAppNap(); }
#endif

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
           pf ("rev_tone", "Reverb Tone", 0.0f, 1.0f, 0.5f), pf ("rev_mix", "Reverb Mix", 0.0f, 1.0f, 0.14f),
           pb ("rev_shimmer", "Reverb Shimmer", false));
    l.add (pb ("dbl_on", "Doubler", false), pf ("dbl_mix", "Doubler Mix", 0.0f, 1.0f, 0.6f),
           pf ("dbl_spread", "Doubler Spread", 0.0f, 1.0f, 0.45f), pf ("dbl_detune", "Doubler Detune", 0.0f, 1.0f, 0.35f));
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
    if (! juce::SystemStats::getEnvironmentVariable ("APOLLO_NO_REMOTE", {}).isNotEmpty())
    {
        remote = std::make_unique<RemoteServer> (*this);
        remote->start();
       #if JUCE_MAC
        apollo::preventAppNap();
       #endif
    }
}

ApolloAudioProcessor::~ApolloAudioProcessor() { remote.reset(); cancelPendingUpdate(); }

int ApolloAudioProcessor::getRemotePort() const { return remote != nullptr ? remote->port() : 0; }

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
    od1.prepare (osFs); od2.prepare (osFs);
    for (auto& a : amps) a.prepare (osFs);
    ampXfade = 0; ampXfadeLen = juce::jmax (1, (int) (0.04 * osFs));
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
    chorus.prepare (fs); doubler.prepare (fs);
    for (auto& f : fx)
    {
        f.delay.prepare (fs); f.reverb.prepare (fs);
        f.input.prepare (fs, 12.0f); f.dlyIn.prepare (fs, 12.0f); f.revIn.prepare (fs, 12.0f);
        f.input.snap (0.0f); f.dlyIn.snap (0.0f); f.revIn.snap (0.0f); f.dlyRun = f.revRun = false;
    }
    fxCur = 0; fx[0].input.snap (1.0f); seenPatchGen = patchGen.load();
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
    ampCur = 0;
    prepareOversampledChain ((int) p ("quality"));
    amps[0].setType ((AmpType) activeAmp); amps[0].reset();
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

    // transport requests from the audio thread / MIDI
    if (const int ms = midiSong.exchange (-1); ms >= 0) loadSong (ms);
    if (const int pc = midiProgram.exchange (-1); pc >= 0) jumpToSection (pc, false);
    if (const int want = sectionRequest.load(); want >= 0 && want != appliedSection) applySection (want);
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
void ApolloAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels(), total = buffer.getNumSamples();
    runTransport (midi, total);
    midi.clear();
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
    if (ampType != activeAmp)
    {
        // gapless: the new amp warms up in the spare slot and crossfades in over 40 ms
        activeAmp = ampType; ampCur ^= 1;
        amps[(size_t) ampCur].setType ((AmpType) ampType); amps[(size_t) ampCur].reset();
        ampXfade = ampXfadeLen;
        for (auto& s : ampSmooth) s.cur = -1.0f;
    }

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
        amps[(size_t) ampCur].setParams ({ v[0], v[1], v[2], v[3], v[4], v[5] });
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
    const bool dblOn = p ("dbl_on") > 0.5f;
    doubler.set (dblOn ? p ("dbl_mix") : 0.0f, p ("dbl_spread"), p ("dbl_detune"));
    // patch change: the current effects become trails (input fades out, tails keep ringing), fresh slot takes over
    if (const int g = patchGen.load(); g != seenPatchGen)
    {
        seenPatchGen = g;
        fx[(size_t) fxCur].input.set (0.0f);
        fxCur ^= 1;
        auto& f = fx[(size_t) fxCur];
        f.delay.reset(); f.reverb.reset();
        f.dlyRun = f.revRun = false;
        f.input.snap (1.0f); f.dlyIn.snap (0.0f); f.revIn.snap (0.0f);
    }
    {
        auto& f = fx[(size_t) fxCur];
        f.delay.setTone (p ("dly_tone"));
        f.delay.set (p ("dly_time"), p ("dly_fb"), p ("dly_mix"), p ("dly_ping") > 0.5f);
        f.reverb.set (p ("rev_decay"), p ("rev_tone"), p ("rev_mix"));
        f.reverb.setShimmer (p ("rev_shimmer") > 0.5f);
        f.input.set (1.0f);
        f.dlyIn.set (dlyOn ? 1.0f : 0.0f); f.revIn.set (revOn ? 1.0f : 0.0f);   // bypass also lets the tail ring out
        if (dlyOn) { f.dlyRun = true; f.dlyQuiet = 0; }
        if (revOn) { f.revRun = true; f.revQuiet = 0; }
    }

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
            if (ampOn)
            {
                if (ampXfade > 0)
                {
                    const float t = (float) ampXfade / (float) ampXfadeLen; --ampXfade;
                    x = (1.0f - t) * amps[(size_t) ampCur].process (x) + t * amps[(size_t) (ampCur ^ 1)].process (x);
                }
                else x = amps[(size_t) ampCur].process (x);
            }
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
        doubler.process (x, a, b);       // mix ramps to 0 when off, so switching is click-free
        if (choOn) chorus.process (a, b, a, b);
        {
            // delay -> reverb in each slot; the dry signal passes once, slots add their wet parts
            float wetL = 0.0f, wetR = 0.0f;
            const int quietLen = (int) (0.4 * fs);
            for (auto& f : fx)
            {
                if (! f.dlyRun && ! f.revRun) { f.input.next(); continue; }
                const float in = f.input.next();
                const float sl = a * in, sr = b * in;
                float dl = 0.0f, dr = 0.0f;
                if (f.dlyRun)
                {
                    const float g = f.dlyIn.next(), il = sl * g, ir = sr * g;
                    float ol, orr; f.delay.process (il, ir, ol, orr);
                    dl = ol - il; dr = orr - ir;
                    if (g < 1.0e-4f && std::abs (dl) + std::abs (dr) < 1.0e-6f) { if (++f.dlyQuiet > quietLen) { f.dlyRun = false; f.delay.reset(); } }
                    else f.dlyQuiet = 0;
                }
                float rl = 0.0f, rr = 0.0f;
                if (f.revRun)
                {
                    const float g = f.revIn.next(), il = (sl + dl) * g, ir = (sr + dr) * g;
                    float ol, orr; f.reverb.process (il, ir, ol, orr);
                    rl = ol - il; rr = orr - ir;
                    if (g < 1.0e-4f && std::abs (rl) + std::abs (rr) < 1.0e-6f) { if (++f.revQuiet > quietLen) { f.revRun = false; f.reverb.reset(); } }
                    else f.revQuiet = 0;
                }
                wetL += dl + rl; wetR += dr + rr;
            }
            a += wetL; b += wetR;
        }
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
    beginPatchChange();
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
    beginPatchChange();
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
void PresetManager::refresh()
    {
        entries.clear();
        const auto& fp = ApolloAudioProcessor::getFactoryPresets();
        for (int i = 0; i < (int) fp.size(); ++i) entries.push_back ({ fp[(size_t) i].name, true, i, {} });
        auto files = dir().findChildFiles (juce::File::findFiles, false, "*.apollo");
        files.sort();
        for (auto& f : files) entries.push_back ({ f.getFileNameWithoutExtension(), false, -1, f });
        if (current >= (int) entries.size()) current = -1;
    }
bool PresetManager::load (int i)
    {
        if (! juce::isPositiveAndBelow (i, (int) entries.size())) return false;
        const auto& e = entries[(size_t) i];
        bool ok = true;
        if (e.factory) proc.setCurrentProgram (e.index); else ok = proc.loadPresetFromFile (e.file);
        if (ok) { current = i; proc.soundLabel = {}; proc.changeCount++; }
        return ok;
    }
int PresetManager::save (const juce::String& rawName)
    {
        const auto name = juce::File::createLegalFileName (rawName.trim());
        if (name.isEmpty()) return -1;
        const auto f = dir().getChildFile (name + ".apollo");
        if (! proc.savePresetToFile (f)) return -1;
        refresh();
        for (int i = 0; i < (int) entries.size(); ++i) if (! entries[(size_t) i].factory && entries[(size_t) i].name == name) { current = i; proc.soundLabel = {}; proc.changeCount++; return i; }
        return -1;
    }

//==============================================================================
// Sounds
//==============================================================================
namespace
{
const juce::StringArray& rigLevelParams() { static const juce::StringArray k { "in_gain", "out_gain", "in_chan", "quality" }; return k; }
}

juce::var ApolloAudioProcessor::captureSound() const
{
    auto* o = new juce::DynamicObject();
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! rigLevelParams().contains (rp->getParameterID()))
                o->setProperty (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()));
    if (userIR.existsAsFile()) o->setProperty ("_userIR", userIR.getFullPathName());
    return juce::var (o);
}

void ApolloAudioProcessor::applySound (const juce::var& sound)
{
    auto* o = sound.getDynamicObject();
    if (o == nullptr) return;
    beginPatchChange();
    if (const auto ir = o->getProperty ("_userIR").toString(); ir.isNotEmpty() && juce::File (ir).existsAsFile() && juce::File (ir) != userIR)
    { const juce::ScopedLock sl (irLock); userIR = juce::File (ir); loadedCab.store (-2); apvts.state.setProperty ("userIR", ir, nullptr); }
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            const auto id = rp->getParameterID();
            if (rigLevelParams().contains (id)) continue;
            const float v = o->hasProperty (id) ? rp->convertTo0to1 ((float) o->getProperty (id)) : rp->getDefaultValue();
            if (std::abs (v - rp->getValue()) > 1.0e-6f) rp->setValueNotifyingHost (v);
        }
    triggerAsyncUpdate();
}

juce::String ApolloAudioProcessor::presetDisplayName() const { return soundLabel.isNotEmpty() ? soundLabel : presets.displayName(); }

//==============================================================================
// Songs and transport
//==============================================================================
void ApolloAudioProcessor::loadSong (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) songs.songs.size())) return;
    songIndex = index;
    {
        const juce::SpinLock::ScopedLockType sl (timelineLock);
        pendingTimeline.build (songs.songs[(size_t) index]);
        timelineDirty.store (true);
    }
    playing.store (false); queuedSection.store (-1);
    seekTo.store (0.0); posBeats.store (0.0);
    appliedSection = -1;
    applySection (0);
}

void ApolloAudioProcessor::songEdited()
{
    if (currentSong() == nullptr) return;
    const juce::SpinLock::ScopedLockType sl (timelineLock);
    pendingTimeline.build (*currentSong());
    timelineDirty.store (true);
    changeCount++;
}

void ApolloAudioProcessor::play()
{
    if (currentSong() == nullptr) { if (songs.songs.empty()) return; loadSong (0); }
    const double pending = seekTo.load(), pos = pending >= 0.0 ? pending : posBeats.load();
    if (pos >= pendingTimeline.length() - 1.0e-6) { seekTo.store (0.0); applySection (0); }
    playing.store (true); changeCount++;
}

void ApolloAudioProcessor::stop() { playing.store (false); changeCount++; }

void ApolloAudioProcessor::jumpToSection (int index, bool queued)
{
    auto* s = currentSong();
    if (s == nullptr || ! juce::isPositiveAndBelow (index, (int) s->sections.size())) return;
    if (queued && playing.load()) { queuedSection.store (index); changeCount++; return; }
    queuedSection.store (-1);
    apollo::SongTimeline t; t.build (*s);
    seekTo.store (t.start[index]);
    applySection (index);
}

void ApolloAudioProcessor::applySection (int index)
{
    auto* s = currentSong();
    if (s == nullptr || ! juce::isPositiveAndBelow (index, (int) s->sections.size())) return;
    if (index != appliedSection)
    {
        appliedSection = index;
        const auto& snd = s->sections[(size_t) index].sound;
        if (snd.isObject()) { applySound (snd); soundLabel = s->name + " - " + s->sections[(size_t) index].name; presets.current = -1; }
    }
    changeCount++;
}

void ApolloAudioProcessor::captureSection (int index)
{
    if (! juce::isPositiveAndBelow (songIndex, (int) songs.songs.size())) return;
    auto song = songs.songs[(size_t) songIndex];
    if (! juce::isPositiveAndBelow (index, (int) song.sections.size())) return;
    song.sections[(size_t) index].sound = captureSound();
    songs.save (song);
    changeCount++;
}

void ApolloAudioProcessor::runTransport (juce::MidiBuffer& midi, int n)
{
    if (timelineDirty.load())
    {
        const juce::SpinLock::ScopedTryLockType tl (timelineLock);
        if (tl.isLocked()) { timeline = pendingTimeline; timelineDirty.store (false); }
    }
    double pos = posBeats.load();
    if (const double s = seekTo.exchange (-1.0); s >= 0.0) { pos = s; audioSection = timeline.sectionAt (pos); }

    const bool follow = followMidi.load();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isMidiClock())       { lastClockSample = sampleCounter + meta.samplePosition; if (follow && extRunning) pos += 1.0 / 24.0; }
        else if (m.isMidiStart())  { if (follow) { extRunning = true; pos = 0.0; playing.store (true); } }
        else if (m.isMidiContinue()) { if (follow) { extRunning = true; playing.store (true); } }
        else if (m.isMidiStop())   { if (follow) { extRunning = false; playing.store (false); } }
        else if (m.isSongPositionPointer()) { if (follow) pos = m.getSongPositionPointerMidiBeat() / 4.0; }
        else if (m.isProgramChange()) { midiProgram.store (m.getProgramChangeNumber()); triggerAsyncUpdate(); }
        else if (m.isController() && m.getControllerNumber() == 16) { midiSong.store (m.getControllerValue()); triggerAsyncUpdate(); }
    }
    const bool ext = follow && (sampleCounter - lastClockSample) < (juce::int64) (0.5 * fs);
    extClockActive.store (ext);

    // inside a DAW, follow the host's song position
    bool hostDriven = false;
    if (follow && ! ext && wrapperType != wrapperType_Standalone)
        if (auto* ph = getPlayHead())
            if (auto info = ph->getPosition(); info && info->getIsPlaying() && info->getPpqPosition())
            { pos = *info->getPpqPosition(); hostDriven = true; if (! playing.load()) playing.store (true); }

    if (timeline.count > 0)
    {
        if (audioSection < 0) audioSection = timeline.sectionAt (pos);
        const int cur = juce::jlimit (0, timeline.count - 1, audioSection);
        if (playing.load() && ! ext && ! hostDriven) pos += (double) n / fs * timeline.bpm[cur] / 60.0;

        const double end = timeline.start[cur + 1];
        const bool externallyDriven = ext || hostDriven;
        if (pos >= end)
        {
            const int q = queuedSection.exchange (-1);
            if (q >= 0 && q < timeline.count && ! externallyDriven) { pos = timeline.start[q] + (pos - end); audioSection = q; }
            else if (loopOn.load() && ! externallyDriven)       { pos -= end - timeline.start[cur]; audioSection = cur; }
            else if (cur + 1 >= timeline.count)                  { pos = timeline.length(); playing.store (false); audioSection = cur; }
            else                                                 audioSection = timeline.sectionAt (pos);
        }
        else if (externallyDriven || pos < timeline.start[cur]) audioSection = timeline.sectionAt (pos);

        // switch the sound ~25 ms before the downbeat so the first note lands on the new patch
        int target = audioSection;
        const double look = 0.025 * timeline.bpm[juce::jlimit (0, timeline.count - 1, audioSection)] / 60.0;
        if (playing.load() && pos + look >= timeline.start[audioSection + 1])
        {
            const int q = queuedSection.load();
            if (q >= 0 && ! externallyDriven) target = q;
            else if (loopOn.load() && ! externallyDriven) target = audioSection;
            else if (audioSection + 1 < timeline.count) target = audioSection + 1;
        }
        if (target != sectionRequest.load()) { sectionRequest.store (target); triggerAsyncUpdate(); }
    }
    posBeats.store (pos);
    sampleCounter += n;
}

//==============================================================================
// iPad remote
//==============================================================================
void RemoteServer::handle (juce::StreamingSocket& s, std::shared_ptr<std::atomic<bool>> a)
{
    juce::String method, path, body;
    if (! readRequest (s, method, path, body)) return;
    if (method == "OPTIONS") { send (s, 200, "text/plain", "", 0); return; }

    const auto route = path.upToFirstOccurrenceOf ("?", false, false);
    if (! route.startsWith ("/api/"))
    {
        int size = 0; const char* data = nullptr; juce::String type = "text/html; charset=utf-8";
        if (route == "/" || route == "/index.html") data = BinaryData::getNamedResource ("remote_html", size);
        else if (route == "/icon.png") { data = BinaryData::getNamedResource ("knob_png", size); type = "image/png"; }
        else if (route == "/bg.jpg") { data = BinaryData::getNamedResource ("background_jpg", size); type = "image/jpeg"; }
        else if (route == "/title.png") { data = BinaryData::getNamedResource ("title_png", size); type = "image/png"; }
        else if (route.startsWith ("/pedal/")) { data = BinaryData::getNamedResource (("tall_" + route.fromLastOccurrenceOf ("/", false, false) + "_png").toRawUTF8(), size); type = "image/png"; }
        else if (route == "/font/display.ttf") { data = BinaryData::getNamedResource ("CinzelBold_ttf", size); type = "font/ttf"; }
        else if (route == "/font/text.ttf") { data = BinaryData::getNamedResource ("InterMedium_ttf", size); type = "font/ttf"; }
        else if (route == "/font/text-bold.ttf") { data = BinaryData::getNamedResource ("InterSemiBold_ttf", size); type = "font/ttf"; }
        else if (route == "/manifest.json")
        {
            const juce::String m = R"({"name":"Apollo Trinity","short_name":"Trinity","display":"standalone","background_color":"#07080c","theme_color":"#07080c","start_url":"/","icons":[{"src":"/icon.png","sizes":"161x158","type":"image/png"}]})";
            send (s, 200, "application/manifest+json", m.toRawUTF8(), m.getNumBytesAsUTF8()); return;
        }
        if (data == nullptr) { send (s, 404, "text/plain", "not found", 9); return; }
        send (s, 200, type, data, (size_t) size); return;
    }

    auto shared = std::make_shared<Shared>();
    const auto parsed = body.isNotEmpty() ? juce::JSON::parse (body) : juce::var();
    auto* p = &proc;
    juce::MessageManager::callAsync ([shared, a, p, method, path, parsed]
    {
        if (a->load()) shared->result = p->remoteRequest (method, path, parsed, shared->status);
        else shared->status = 503;
        shared->done.signal();
    });
    if (! shared->done.wait (2000)) { send (s, 503, "text/plain", "busy", 4); return; }
    const auto json = juce::JSON::toString (shared->result, true);
    send (s, shared->status, "application/json", json.toRawUTF8(), json.getNumBytesAsUTF8());
}

namespace
{
juce::var obj (std::initializer_list<std::pair<const char*, juce::var>> kv)
{
    auto* o = new juce::DynamicObject();
    for (auto& [k, v] : kv) o->setProperty (k, v);
    return juce::var (o);
}
juce::String queryParam (const juce::String& path, const juce::String& key)
{
    for (auto& part : juce::StringArray::fromTokens (path.fromFirstOccurrenceOf ("?", false, false), "&", ""))
        if (part.upToFirstOccurrenceOf ("=", false, false) == key)
            return juce::URL::removeEscapeChars (part.fromFirstOccurrenceOf ("=", false, false).replaceCharacter ('+', ' '));
    return {};
}
juce::var songSummary (const apollo::Song& s, bool withSound)
{
    auto v = s.toVar();
    if (! withSound)
        if (auto* arr = v.getProperty ("sections", {}).getArray())
            for (auto& sec : *arr)
                if (auto* o = sec.getDynamicObject()) { o->setProperty ("hasSound", o->getProperty ("sound").isObject()); o->removeProperty ("sound"); }
    return v;
}
}

namespace
{
// Preset grid layout for the iPad (QC-style banks of 8): order of slots and a colour per preset.
// Documents/Apollo Trinity Presets/layout.json  { "slots": [key or "", ...], "colours": { key: "#rrggbb" } }
struct PresetLayout
{
    juce::StringArray slots; juce::NamedValueSet colours;
    static juce::File file() { return PresetManager::dir().getChildFile ("layout.json"); }
    void load()
    {
        const auto v = juce::JSON::parse (file());
        slots.clear(); colours.clear();
        if (auto* a = v.getProperty ("slots", {}).getArray()) for (auto& x : *a) slots.add (x.toString());
        if (auto* o = v.getProperty ("colours", {}).getDynamicObject()) colours = o->getProperties();
    }
    void save() const
    {
        auto* o = new juce::DynamicObject(); auto* c = new juce::DynamicObject();
        juce::Array<juce::var> a; for (auto& x : slots) a.add (x);
        for (auto& nv : colours) c->setProperty (nv.name, nv.value);
        o->setProperty ("slots", a); o->setProperty ("colours", juce::var (c));
        file().replaceWithText (juce::JSON::toString (juce::var (o)));
    }
    /** Every preset gets a slot: known ones keep theirs, new ones fill the first gap after the factory bank. */
    void sync (const std::vector<PresetManager::Entry>& entries)
    {
        juce::StringArray keys; for (auto& e : entries) keys.add (e.key());
        for (int i = 0; i < slots.size(); ++i) if (slots[i].isNotEmpty() && ! keys.contains (slots[i])) slots.set (i, {});
        for (auto& k : keys)
            if (! slots.contains (k))
            {
                int gap = -1;
                for (int i = 0; i < slots.size(); ++i) if (slots[i].isEmpty()) { gap = i; break; }
                if (gap >= 0) slots.set (gap, k); else slots.add (k);
            }
        while (slots.size() > 0 && slots[slots.size() - 1].isEmpty()) slots.remove (slots.size() - 1);
    }
};

/** Amp + which blocks are on, read without loading the preset. */
juce::var presetSummary (ApolloAudioProcessor& proc, const PresetManager::Entry& e)
{
    static const char* const blocks[] { "gate_on", "mv_on", "comp_on", "od1_on", "od2_on", "amp_on", "cab_on", "eq_on", "dbl_on", "cho_on", "dly_on", "rev_on" };
    std::map<juce::String, float> v;
    for (auto* b : blocks) if (auto* rp = proc.apvts.getParameter (b)) v[b] = rp->convertFrom0to1 (rp->getDefaultValue());
    if (auto* rp = proc.apvts.getParameter ("amp_type")) v["amp_type"] = rp->convertFrom0to1 (rp->getDefaultValue());
    if (e.factory)
    {
        const auto& fp = ApolloAudioProcessor::getFactoryPresets();
        if (juce::isPositiveAndBelow (e.index, (int) fp.size()))
            for (auto& kv : fp[(size_t) e.index].values) if (v.count (kv.first)) v[kv.first] = kv.second;
    }
    else if (auto xml = juce::XmlDocument::parse (e.file))
    {
        for (auto* c : xml->getChildIterator())
            if (c->hasTagName ("PARAM") && v.count (c->getStringAttribute ("id"))) v[c->getStringAttribute ("id")] = (float) c->getDoubleAttribute ("value");
    }
    juce::Array<juce::var> on; for (auto* b : blocks) if (v[b] > 0.5f) on.add (juce::String (b));
    auto* o = new juce::DynamicObject();
    o->setProperty ("amp", juce::roundToInt (v["amp_type"])); o->setProperty ("on", on);
    return juce::var (o);
}
}

juce::var ApolloAudioProcessor::remoteRequest (const juce::String& method, const juce::String& path, const juce::var& body, int& status)
{
    const auto route = path.upToFirstOccurrenceOf ("?", false, false);
    status = 200;
    auto ok = [] { return obj ({ { "ok", true } }); };

    if (route == "/api/state")
    {
        auto* params = new juce::DynamicObject();
        for (auto* prm : getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                params->setProperty (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()));
        const auto* song = currentSong();
        const double pos = posBeats.load();
        int bar = 0; double beatInBar = 0.0, secStart = 0.0, secLen = 0.0;
        if (song != nullptr && appliedSection >= 0)
        {
            apollo::SongTimeline t; t.build (*song);
            const int sec = juce::jlimit (0, t.count - 1, t.sectionAt (pos));
            const int meter = song->sectionMeter (sec);
            secStart = t.start[sec]; secLen = t.start[sec + 1] - t.start[sec];
            bar = (int) ((pos - secStart) / meter) + 1; beatInBar = std::fmod (pos - secStart, (double) meter);
        }
        return obj ({ { "rev", changeCount.load() },
                      { "preset", presetDisplayName() }, { "presetIndex", presets.current },
                      { "song", song != nullptr ? juce::var (song->name) : juce::var() }, { "songIndex", songIndex },
                      { "section", appliedSection }, { "queued", queuedSection.load() },
                      { "playing", playing.load() }, { "loop", loopOn.load() }, { "follow", followMidi.load() }, { "ext", extClockActive.load() },
                      { "pos", pos }, { "bar", bar }, { "beat", beatInBar }, { "sectionStart", secStart }, { "sectionLength", secLen },
                      { "meterIn", meterIn.load() }, { "meterOut", meterOut.load() },
                      { "params", juce::var (params) } });
    }
    if (route == "/api/info")
    {
        juce::Array<juce::var> list;
        for (auto* prm : getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            {
                const auto& r = rp->getNormalisableRange();
                juce::String type = "float"; juce::Array<juce::var> choices;
                if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (rp)) { type = "choice"; for (auto& x : c->choices) choices.add (x); }
                else if (dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr) type = "bool";
                list.add (obj ({ { "id", rp->getParameterID() }, { "name", rp->getName (40) }, { "type", type },
                                 { "min", r.start }, { "max", r.end }, { "step", r.interval }, { "skew", r.skew },
                                 { "def", rp->convertFrom0to1 (rp->getDefaultValue()) }, { "unit", rp->getLabel() }, { "choices", choices } }));
            }
        juce::Array<juce::var> addr; for (auto& x : RemoteServer::addresses (getRemotePort())) addr.add (x);
        return obj ({ { "params", list }, { "version", juce::String (JucePlugin_VersionString) }, { "addresses", addr } });
    }
    if (route == "/api/format")
    {
        if (auto* rp = apvts.getParameter (body.getProperty ("id", "").toString()))
            return obj ({ { "text", rp->getText (rp->convertTo0to1 ((float) body.getProperty ("value", 0.0f)), 32) } });
        status = 400; return {};
    }
    if (route == "/api/param" && method == "POST")
    {
        if (auto* rp = apvts.getParameter (body.getProperty ("id", "").toString()))
        {
            const float v = rp->convertTo0to1 ((float) body.getProperty ("value", 0.0f));
            rp->beginChangeGesture(); rp->setValueNotifyingHost (v); rp->endChangeGesture();
            return obj ({ { "ok", true }, { "text", rp->getCurrentValueAsText() } });
        }
        status = 400; return {};
    }
    if (route == "/api/presets")
    {
        presets.refresh();
        PresetLayout lay; lay.load(); lay.sync (presets.entries); lay.save();
        juce::Array<juce::var> list;
        for (int i = 0; i < (int) presets.entries.size(); ++i)
        {
            const auto& e = presets.entries[(size_t) i];
            list.add (obj ({ { "name", e.name }, { "factory", e.factory }, { "fav", presets.isFavourite (i) },
                             { "slot", lay.slots.indexOf (e.key()) }, { "colour", lay.colours.getWithDefault (e.key(), juce::var()) },
                             { "summary", presetSummary (*this, e) } }));
        }
        return obj ({ { "presets", list }, { "current", presets.current } });
    }
    if (route == "/api/preset" && method == "POST")
    {
        const auto action = body.getProperty ("action", "load").toString();
        const int index = body.hasProperty ("index") ? (int) body.getProperty ("index", -1) : presets.find (body.getProperty ("name", "").toString());
        bool done = false;
        const auto oldKey = juce::isPositiveAndBelow (index, (int) presets.entries.size()) ? presets.entries[(size_t) index].key() : juce::String();
        PresetLayout lay; lay.load(); lay.sync (presets.entries);
        if (action == "colour" && oldKey.isNotEmpty())
        {
            lay.colours.set (oldKey, body.getProperty ("colour", "").toString()); lay.save(); changeCount++;
            return obj ({ { "ok", true } });
        }
        if (action == "move" && oldKey.isNotEmpty())
        {
            // swap with whatever is in the target slot (or an empty slot)
            const int to = juce::jlimit (0, 999, (int) body.getProperty ("slot", 0));
            const int from = lay.slots.indexOf (oldKey);
            while (lay.slots.size() <= juce::jmax (to, from)) lay.slots.add ({});
            const auto other = lay.slots[to];
            lay.slots.set (to, oldKey); if (from >= 0) lay.slots.set (from, other);
            lay.save(); changeCount++;
            return obj ({ { "ok", true } });
        }
        if (action == "saveTo")
        {
            // save the current sound as a new preset straight into an empty grid slot
            const int slot = (int) body.getProperty ("slot", -1);
            const int i = presets.save (body.getProperty ("name", "").toString());
            if (i >= 0 && slot >= 0)
            {
                const auto key = presets.entries[(size_t) i].key();
                lay.sync (presets.entries);
                const int from = lay.slots.indexOf (key);
                while (lay.slots.size() <= slot) lay.slots.add ({});
                const auto other = lay.slots[slot];
                lay.slots.set (slot, key); if (from >= 0 && from != slot) lay.slots.set (from, other);
                lay.save();
            }
            changeCount++;
            return obj ({ { "ok", i >= 0 } });
        }
        if (action == "load")        done = presets.load (index);
        else if (action == "save")   done = presets.save (body.getProperty ("name", "").toString()) >= 0;
        else if (action == "delete") done = presets.remove (index);
        else if (action == "rename") done = presets.rename (index, body.getProperty ("name", "").toString());
        else if (action == "fav")    { presets.toggleFavourite (index); done = true; }
        if (done && (action == "rename" || action == "save"))
        {
            // keep the renamed preset in its slot and colour
            presets.refresh();
            const auto newName = juce::File::createLegalFileName (body.getProperty ("name", "").toString().trim());
            const auto newKey = "U:" + newName;
            if (action == "rename" && oldKey.isNotEmpty() && oldKey != newKey)
            {
                const int at = lay.slots.indexOf (oldKey); if (at >= 0) lay.slots.set (at, newKey);
                if (lay.colours.contains (oldKey)) { lay.colours.set (newKey, lay.colours[oldKey]); lay.colours.remove (oldKey); }
                lay.save();
            }
        }
        changeCount++;
        return obj ({ { "ok", done } });
    }
    if (route == "/api/songs")
    {
        juce::Array<juce::var> list; for (auto& s : songs.songs) list.add (songSummary (s, false));
        return obj ({ { "songs", list }, { "current", songIndex } });
    }
    if (route == "/api/song")
    {
        if (method == "GET")
        {
            const int i = songs.indexOf (queryParam (path, "name"));
            if (i < 0) { status = 404; return {}; }
            return songSummary (songs.songs[(size_t) i], true);
        }
        const auto action = body.getProperty ("action", "save").toString();
        if (action == "save")
        {
            auto song = apollo::Song::fromVar (body.getProperty ("song", {}));
            const auto prev = body.getProperty ("previousName", "").toString();
            if (prev != song.name && songs.indexOf (song.name) >= 0) { status = 400; return obj ({ { "error", "A song with that name already exists" } }); }
            // keep stored sounds for sections the page sent without one
            if (const int old = songs.indexOf (prev.isNotEmpty() ? prev : song.name); old >= 0)
                for (size_t k = 0; k < song.sections.size(); ++k)
                    if (! song.sections[k].sound.isObject())
                    {
                        const auto key = body.getProperty ("song", {}).getProperty ("sections", {})[(int) k].getProperty ("from", -1);
                        const int from = key.isVoid() ? -1 : (int) key;
                        const auto& os = songs.songs[(size_t) old].sections;
                        if (juce::isPositiveAndBelow (from, (int) os.size())) song.sections[k].sound = os[(size_t) from].sound;
                    }
            const bool wasCurrent = currentSong() != nullptr && currentSong()->name == (prev.isNotEmpty() ? prev : song.name);
            songs.save (song, prev);
            if (wasCurrent) { songIndex = songs.indexOf (song.name); songEdited(); }
            changeCount++;
            return obj ({ { "ok", true } });
        }
        if (action == "delete")
        {
            const auto name = body.getProperty ("name", "").toString();
            const bool wasCurrent = currentSong() != nullptr && currentSong()->name == name;
            songs.remove (name);
            if (wasCurrent) { songIndex = -1; appliedSection = -1; playing.store (false); }
            else if (currentSong() != nullptr) songIndex = songs.indexOf (currentSong()->name);
            changeCount++;
            return ok();
        }
        if (action == "load") { loadSong ((int) body.getProperty ("index", -1)); return ok(); }
        if (action == "order")
        {
            const auto cur = currentSong() != nullptr ? currentSong()->name : juce::String();
            juce::StringArray names; if (auto* arr = body.getProperty ("names", {}).getArray()) for (auto& x : *arr) names.add (x.toString());
            songs.setOrder (names);
            if (cur.isNotEmpty()) songIndex = songs.indexOf (cur);
            changeCount++;
            return ok();
        }
    }
    if (route == "/api/transport" && method == "POST")
    {
        const auto action = body.getProperty ("action", "").toString();
        auto* song = currentSong();
        if (action == "play") play();
        else if (action == "stop") stop();
        else if (action == "toggle") { if (playing.load()) stop(); else play(); }
        else if (action == "restart") { if (song != nullptr) { jumpToSection (0, false); play(); } }
        else if (action == "loop") setLoop ((bool) body.getProperty ("on", ! loopOn.load()));
        else if (action == "follow") { followMidi.store ((bool) body.getProperty ("on", ! followMidi.load())); changeCount++; }
        else if (action == "jump") jumpToSection ((int) body.getProperty ("section", 0), (bool) body.getProperty ("queued", false));
        else if (action == "cancelQueue") { queuedSection.store (-1); changeCount++; }
        else if (action == "next" || action == "prev")
        {
            if (song != nullptr)
            {
                const int n = (int) song->sections.size();
                const int to = juce::jlimit (0, n - 1, juce::jmax (0, appliedSection) + (action == "next" ? 1 : -1));
                jumpToSection (to, (bool) body.getProperty ("queued", false));
            }
        }
        else { status = 400; return {}; }
        return ok();
    }
    if (route == "/api/section" && method == "POST")
    {
        const auto action = body.getProperty ("action", "capture").toString();
        if (action == "capture") { captureSection ((int) body.getProperty ("section", -1)); return ok(); }
        if (action == "recall")
        {
            if (auto* song = currentSong())
                if (const int i = (int) body.getProperty ("section", -1); juce::isPositiveAndBelow (i, (int) song->sections.size()))
                    applySound (song->sections[(size_t) i].sound);
            changeCount++; return ok();
        }
    }
    status = 404;
    return obj ({ { "error", "unknown endpoint" } });
}
