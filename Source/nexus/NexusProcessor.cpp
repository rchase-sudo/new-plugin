#include "NexusProcessor.h"
#include "NexusEditor.h"

#if JUCE_MAC
namespace apollo { void preventAppNap(); }
#endif

namespace nexus
{
//==============================================================================
// Factory rigs
namespace
{
struct Factory { const char* name; const char* json; };
const std::vector<Factory>& factoryRigs()
{
    static const std::vector<Factory> f {
        { "Riot Rhythm", R"({"routing":"series","rows":[{"slots":[{"model":"gate","on":true,"params":{"thresh":-56}},{"model":"green","on":true,"params":{"drive":0.08,"level":0.8}},
            {"model":"riot","on":true,"params":{"gain":0.55,"bass":0.55,"mid":0.45,"treble":0.6,"presence":0.55,"master":0.5}},{"model":"cab","on":true,"params":{"model":0,"mix":0.3}},
            {"model":"hall","on":true,"params":{"mix":0.08,"decay":1.4}},null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Ember Crunch", R"({"routing":"series","rows":[{"slots":[{"model":"gate","on":true,"params":{"thresh":-62}},{"model":"ember","on":true,"params":{"gain":0.42,"bass":0.55,"mid":0.6,"treble":0.5}},
            {"model":"cab","on":true,"params":{"model":3,"micB":2,"mix":0.35}},{"model":"room","on":true,"params":{"mix":0.18}},null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Ember Lead", R"({"routing":"series","rows":[{"slots":[{"model":"gate","on":true,"params":{"thresh":-58}},{"model":"gold","on":true,"params":{"gain":0.25,"level":0.7}},
            {"model":"ember","on":true,"params":{"gain":0.72,"bass":0.5,"mid":0.65,"treble":0.55}},{"model":"cab","on":true,"params":{"model":3}},
            {"model":"tape","on":true,"params":{"time":440,"mix":0.25}},{"model":"hall","on":true,"params":{"mix":0.18}},null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Cathedral Lead", R"({"routing":"series","rows":[{"slots":[{"model":"green","on":true,"params":{"drive":0.2,"level":0.75}},{"model":"cathedral","on":true,"params":{"gain":0.65,"mid":0.6,"treble":0.6}},
            {"model":"cab","on":true,"params":{"model":1}},{"model":"delay","on":true,"params":{"time":420,"mix":0.2}},{"model":"hall","on":true,"params":{"mix":0.2}},null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Soloist Clean", R"({"routing":"series","rows":[{"slots":[{"model":"comp","on":true,"params":{"thresh":-28,"blend":0.7}},{"model":"soloist","on":true,"params":{"gain":0.28,"treble":0.62}},
            {"model":"cab","on":true,"params":{"model":2,"micB":3,"mix":0.4}},{"model":"chorus","on":false,"params":{}},{"model":"spring","on":true,"params":{"mix":0.22}},null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Shimmer Swell", R"({"routing":"series","rows":[{"slots":[{"model":"comp","on":true,"params":{"thresh":-30}},{"model":"soloist","on":true,"params":{"gain":0.34}},
            {"model":"cab","on":true,"params":{"model":4,"micB":3,"mix":0.5}},{"model":"tape","on":true,"params":{"time":520,"fb":0.45,"mix":0.32}},
            {"model":"hall","on":true,"params":{"decay":6.5,"mix":0.45,"shimmer":1}},null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Fuzz Phase", R"({"routing":"series","rows":[{"slots":[{"model":"fuzz","on":true,"params":{"sustain":0.65,"tone":0.45}},{"model":"phaser","on":true,"params":{"rate":0.35}},
            {"model":"cathedral","on":true,"params":{"gain":0.38}},{"model":"cab","on":true,"params":{"model":1}},{"model":"analog","on":true,"params":{"mix":0.28}},
            {"model":"plate","on":true,"params":{"mix":0.18}},null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Surf Trem", R"({"routing":"series","rows":[{"slots":[{"model":"soloist","on":true,"params":{"gain":0.36,"treble":0.65}},{"model":"cab","on":true,"params":{"model":4}},
            {"model":"tremolo","on":true,"params":{"rate":5.5,"depth":0.55}},{"model":"spring","on":true,"params":{"decay":0.65,"mix":0.42}},null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Dual Amp Blend", R"({"routing":"parallel","rows":[{"slots":[{"model":"gate","on":true,"params":{}},{"model":"riot","on":true,"params":{"gain":0.55}},{"model":"cab","on":true,"params":{"model":0}},null,null,null,null,null],"level":0.9,"pan":-0.6},
            {"slots":[{"model":"ember","on":true,"params":{"gain":0.5}},{"model":"cab","on":true,"params":{"model":3,"micA":2}},{"model":"room","on":true,"params":{"mix":0.15}},null,null,null,null,null],"level":0.9,"pan":0.6}]})" },
        { "Doubled Wall", R"({"routing":"series","rows":[{"slots":[{"model":"gate","on":true,"params":{}},{"model":"riot","on":true,"params":{"gain":0.62}},{"model":"cab","on":true,"params":{"model":0}},
            {"model":"doubler","on":true,"params":{"mix":0.7,"spread":0.5}},{"model":"hall","on":true,"params":{"mix":0.12}},null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Fury Metal", R"({"routing":"series","rows":[{"slots":[{"model":"gate","on":true,"params":{"thresh":-52}},{"model":"green","on":true,"params":{"drive":0.05,"level":0.85}},{"model":"fury","on":true,"params":{"gain":0.62,"bass":0.5,"mid":0.4,"treble":0.62,"presence":0.6}},{"model":"cab","on":true,"params":{"model":8,"mix":0.3}},{"model":"delay","on":false,"params":{"time":380,"mix":0.2,"sync":3}},{"model":"hall","on":true,"params":{"mix":0.08,"decay":1.2}},null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Plexus Classic", R"({"routing":"series","rows":[{"slots":[{"model":"treble","on":false,"params":{"boost":0.5}},{"model":"plexus","on":true,"params":{"gain":0.7,"bass":0.45,"mid":0.65,"treble":0.6}},{"model":"cab","on":true,"params":{"model":1,"micB":2,"mix":0.35}},{"model":"univibe","on":false,"params":{"rate":1.8}},{"model":"analog","on":false,"params":{"mix":0.25}},{"model":"plate","on":true,"params":{"mix":0.14}},null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Chime Jangle", R"({"routing":"series","rows":[{"slots":[{"model":"opto","on":true,"params":{"reduction":0.4}},{"model":"chime","on":true,"params":{"gain":0.42,"bass":0.45,"mid":0.3,"treble":0.62}},{"model":"cab","on":true,"params":{"model":5,"micB":3,"mix":0.4}},{"model":"tremolo","on":false,"params":{"rate":4.5}},{"model":"dual","on":true,"params":{"left":375,"right":500,"mix":0.22}},{"model":"spring","on":true,"params":{"mix":0.2}},null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Crystal Clean", R"({"routing":"series","rows":[{"slots":[{"model":"comp","on":true,"params":{"thresh":-26,"blend":0.6}},{"model":"crystal","on":true,"params":{"gain":0.3,"bass":0.5,"mid":0.45,"treble":0.6}},{"model":"cab","on":true,"params":{"model":6,"mix":0.4}},{"model":"chorus","on":true,"params":{}},{"model":"tape","on":false,"params":{"time":420,"mix":0.25}},{"model":"spring","on":true,"params":{"mix":0.26}},null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Titan Bass", R"({"routing":"series","rows":[{"slots":[{"model":"opto","on":true,"params":{"reduction":0.5}},{"model":"titan","on":true,"params":{"gain":0.4,"bass":0.6,"mid":0.55,"treble":0.5}},{"model":"cab","on":true,"params":{"model":9,"mix":0.5}},{"model":"octaver","on":false,"params":{}},null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Rotary Blues", R"({"routing":"series","rows":[{"slots":[{"model":"soloist","on":true,"params":{"gain":0.5}},{"model":"cab","on":true,"params":{"model":2}},{"model":"rotary","on":true,"params":{"speed":0,"depth":0.7,"mix":0.85}},{"model":"spring","on":true,"params":{"mix":0.2}},null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Ambient Reverse", R"({"routing":"series","rows":[{"slots":[{"model":"swell","on":true,"params":{"attack":320}},{"model":"crystal","on":true,"params":{"gain":0.3}},{"model":"cab","on":true,"params":{"model":6,"micB":3,"mix":0.5}},{"model":"reverse","on":true,"params":{"time":700,"fb":0.3,"mix":0.6}},{"model":"hall","on":true,"params":{"decay":7,"mix":0.5,"shimmer":1}},null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
        { "Octave Fuzz Lead", R"({"routing":"series","rows":[{"slots":[{"model":"octfuzz","on":true,"params":{"fuzz":0.6}},{"model":"plexus","on":true,"params":{"gain":0.45}},{"model":"cab","on":true,"params":{"model":1}},{"model":"analog","on":true,"params":{"mix":0.22}},{"model":"plate","on":true,"params":{"mix":0.15}},null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})" },
    };
    return f;
}

juce::var obj (std::initializer_list<std::pair<const char*, juce::var>> kv)
{
    auto* o = new juce::DynamicObject();
    for (auto& [k, v] : kv) o->setProperty (k, v);
    return juce::var (o);
}
} // namespace

//==============================================================================
// Presets
void PresetStore::refresh()
{
    entries.clear();
    for (auto& f : factoryRigs()) entries.push_back ({ f.name, true, {}, juce::JSON::parse (juce::String (f.json)) });
    auto files = dir().findChildFiles (juce::File::findFiles, false, "*.json");
    files.sort();
    for (auto& f : files)
    {
        if (f.getFileName() == "layout.json") continue;
        auto v = juce::JSON::parse (f);
        if (v.isObject() && v.hasProperty ("chain")) entries.push_back ({ f.getFileNameWithoutExtension(), false, f, v.getProperty ("chain", {}) });
    }
    loadLayout(); syncLayout(); saveLayout();
}

int PresetStore::save (const juce::String& rawName, const juce::var& chain)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return -1;
    auto* o = new juce::DynamicObject(); o->setProperty ("name", name); o->setProperty ("chain", chain);
    if (! dir().getChildFile (name + ".json").replaceWithText (juce::JSON::toString (juce::var (o)))) return -1;
    refresh();
    for (int i = 0; i < (int) entries.size(); ++i) if (! entries[(size_t) i].factory && entries[(size_t) i].name == name) { current = i; return i; }
    return -1;
}

bool PresetStore::remove (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) entries.size()) || entries[(size_t) i].factory) return false;
    entries[(size_t) i].file.moveToTrash();
    if (current == i) current = -1;
    refresh();
    return true;
}

bool PresetStore::rename (int i, const juce::String& rawName)
{
    if (! juce::isPositiveAndBelow (i, (int) entries.size()) || entries[(size_t) i].factory) return false;
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty() || find (name) >= 0) return false;
    const auto oldKey = entries[(size_t) i].key();
    auto v = juce::JSON::parse (entries[(size_t) i].file);
    if (auto* o = v.getDynamicObject()) o->setProperty ("name", name);
    if (! dir().getChildFile (name + ".json").replaceWithText (juce::JSON::toString (v))) return false;
    entries[(size_t) i].file.deleteFile();
    const auto newKey = "U:" + name;
    if (const int at = slots.indexOf (oldKey); at >= 0) slots.set (at, newKey);
    if (colours.contains (oldKey)) { colours.set (newKey, colours[oldKey]); colours.remove (oldKey); }
    if (favourites.contains (oldKey)) { favourites.removeString (oldKey); favourites.add (newKey); }
    saveLayout();
    const bool wasCurrent = current == i;
    refresh();
    if (wasCurrent) current = find (name);
    return true;
}

void PresetStore::loadLayout()
{
    const auto v = juce::JSON::parse (dir().getChildFile ("layout.json"));
    slots.clear(); colours.clear(); favourites.clear();
    if (auto* a = v.getProperty ("slots", {}).getArray()) for (auto& x : *a) slots.add (x.toString());
    if (auto* a = v.getProperty ("favourites", {}).getArray()) for (auto& x : *a) favourites.add (x.toString());
    if (auto* o = v.getProperty ("colours", {}).getDynamicObject()) colours = o->getProperties();
}

void PresetStore::saveLayout()
{
    auto* o = new juce::DynamicObject(); auto* c = new juce::DynamicObject();
    juce::Array<juce::var> a, fv; for (auto& x : slots) a.add (x); for (auto& x : favourites) fv.add (x);
    for (auto& nv : colours) c->setProperty (nv.name, nv.value);
    o->setProperty ("slots", a); o->setProperty ("favourites", fv); o->setProperty ("colours", juce::var (c));
    dir().getChildFile ("layout.json").replaceWithText (juce::JSON::toString (juce::var (o)));
}

void PresetStore::syncLayout()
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

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout NexusProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool;
    l.add (std::make_unique<F> (juce::ParameterID { "in_gain", 1 }, "Input", juce::NormalisableRange<float> (-24, 24), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<F> (juce::ParameterID { "out_gain", 1 }, "Output", juce::NormalisableRange<float> (-36, 12), -6.0f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<F> (juce::ParameterID { "transpose", 1 }, "Transpose", juce::NormalisableRange<float> (-12, 12, 1), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("st")));
    l.add (std::make_unique<B> (juce::ParameterID { "transpose_hq", 1 }, "Smooth Transpose", true));
    auto db12 = juce::NormalisableRange<float> (-12, 12, 0.1f);
    l.add (std::make_unique<F> (juce::ParameterID { "geq_low", 1 }, "Global Low", db12, 0.0f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<F> (juce::ParameterID { "geq_mid", 1 }, "Global Mid", db12, 0.0f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<F> (juce::ParameterID { "geq_high", 1 }, "Global High", db12, 0.0f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<F> (juce::ParameterID { "geq_lowcut", 1 }, "Global Low Cut", juce::NormalisableRange<float> (20, 300, 1, 0.5f), 20.0f, juce::AudioParameterFloatAttributes().withLabel ("Hz")));
    l.add (std::make_unique<F> (juce::ParameterID { "geq_highcut", 1 }, "Global High Cut", juce::NormalisableRange<float> (3000, 20000, 10, 0.5f), 20000.0f, juce::AudioParameterFloatAttributes().withLabel ("Hz")));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "in_chan", 1 }, "Input Channel", juce::StringArray { "Input 1", "Input 2", "Both", "Auto" }, 3));
    return l;
}

NexusProcessor::NexusProcessor()
    : juce::AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "NEXUS", createLayout()),
      live (Chain::fromVar (Chain::defaultRig()))
{
    if (presets.entries.size() > 0) { live = Chain::fromVar (presets.entries[0].chain); presets.current = 0; }
    if (juce::SystemStats::getEnvironmentVariable ("APOLLO_NO_REMOTE", {}).isEmpty())
    {
        remote = std::make_unique<RemoteServer> (*this);
        remote->start();
       #if JUCE_MAC
        apollo::preventAppNap();
       #endif
    }
    startTimerHz (10);
}

NexusProcessor::~NexusProcessor() { stopTimer(); remote.reset(); cancelPendingUpdate(); }

bool NexusProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    const auto in = l.getMainInputChannelSet();
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono() || in.isDisabled();
}

void NexusProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate; maxBlock = juce::jmax (32, samplesPerBlock);
    auto fresh = Chain::fromVar (live->toVar());
    fresh->routing.store (live->routing.load());
    fresh->prepare (fs, maxBlock);
    std::unique_ptr<Chain> oldLive, oldTrail;
    {
        const juce::SpinLock::ScopedLockType sl (graphLock);
        oldLive = std::move (live); live = std::move (fresh); oldTrail = std::move (trail);
    }
    tl.assign ((size_t) maxBlock, 0.0f); tr.assign ((size_t) maxBlock, 0.0f); mono.assign ((size_t) maxBlock, 0.0f);
    transposer[0].prepare (fs, false); transposer[1].prepare (fs, true); transposeState = 0;
    inGain.prepare (fs); outGain.prepare (fs); muteGain.prepare (fs, 15.0f); muteGain.snap (1.0f);
    inGain.snap (juce::Decibels::decibelsToGain (p ("in_gain"))); outGain.snap (juce::Decibels::decibelsToGain (p ("out_gain")));
    tunerLp.setCutoff (2500.0, fs); tunerLp.reset();
    for (auto& ch : gEq) for (auto& b : ch) b.reset();
    for (auto& v : gEqState) v = -999.0f;
    updateGlobalEq();
    isPrepared = true;
    setLatencySamples (live->latency());
}

void NexusProcessor::updateGlobalEq()
{
    const float v[5] { p ("geq_low"), p ("geq_mid"), p ("geq_high"), p ("geq_lowcut"), p ("geq_highcut") };
    bool same = true; for (int i = 0; i < 5; ++i) same = same && v[i] == gEqState[i];
    if (same) return;
    for (int i = 0; i < 5; ++i) gEqState[i] = v[i];
    for (auto& ch : gEq)
    {
        ch[0].setLowShelf (120.0, v[0], fs); ch[1].setPeak (800.0, 0.7, v[1], fs); ch[2].setHighShelf (5000.0, v[2], fs);
        ch[3].setHighpass (v[3], 0.7071, fs); ch[4].setLowpass (v[4], 0.7071, fs);
    }
}

/** MIDI controllers assigned to blocks (audio thread, graph lock held). */
void NexusProcessor::applyCCs() noexcept
{
    for (int e = 0; e < numCC; ++e)
    {
        const int num = ccEvents[e].num, val = ccEvents[e].val;
        for (auto& row : live->grid)
            for (auto& b : row)
            {
                if (b == nullptr) continue;
                if (b->bypassCC.load (std::memory_order_relaxed) == num) { b->enabled.store (val >= 64); ++changeCount; }
                for (int i = 0; i < b->numParams(); ++i)
                    if (b->paramCC[(size_t) i].load (std::memory_order_relaxed) == num)
                    {
                        const auto& sp = b->info.params[(size_t) i];
                        float v = sp.min + (sp.max - sp.min) * (float) val / 127.0f;
                        if (sp.isBool) v = val >= 64 ? 1.0f : 0.0f; else if (! sp.choices.isEmpty() || sp.step >= 1.0f) v = std::round (v);
                        b->set (i, v); ++paramRev;
                    }
            }
    }
    numCC = 0;
}

void NexusProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto startTicks = juce::Time::getHighResolutionTicks();
    const int total = buffer.getNumSamples(), numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    runTransport (midi, total);
    midi.clear();
    if (total == 0 || numOut == 0) return;
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    const int chan = (int) p ("in_chan");

    // transpose state
    const float st = std::round (p ("transpose"));
    const int want = std::abs (st) < 0.5f ? 0 : (p ("transpose_hq") > 0.5f ? 2 : 1);
    if (want != transposeState) { transposeState = want; if (want > 0) transposer[want - 1].reset(); }
    if (transposeState > 0) transposer[transposeState - 1].setSemitones (st);
    inGain.set (juce::Decibels::decibelsToGain (p ("in_gain"))); outGain.set (juce::Decibels::decibelsToGain (p ("out_gain")));
    const bool tunerOn = tunerActive.load();
    muteGain.set (tunerOn && tunerMute.load() ? 0.0f : 1.0f);

    updateGlobalEq();
    const bool eqOn = gEqState[0] != 0.0f || gEqState[1] != 0.0f || gEqState[2] != 0.0f || gEqState[3] > 20.5f || gEqState[4] < 19990.0f;
    const juce::SpinLock::ScopedLockType sl (graphLock);
    applyCCs();
    float inPeak = 0.0f, outPeak = 0.0f;
    for (int pos = 0; pos < total; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - pos);
        float* l = L + pos; float* r = R != nullptr ? R + pos : nullptr;
        int tunerCount = 0;
        for (int i = 0; i < n; ++i)
        {
            float x = numIn >= 1 ? l[i] : 0.0f;
            if (numIn >= 2 && r != nullptr)
            {
                if (chan == 3)      // Auto: follow whichever input the guitar is actually plugged into
                {
                    const float a = std::abs (l[i]), b = std::abs (r[i]);
                    autoEnv[0] = std::max (a, autoEnv[0] * 0.9999f); autoEnv[1] = std::max (b, autoEnv[1] * 0.9999f);
                    const int other = 1 - autoChan;
                    if (autoEnv[other] > 0.003f && autoEnv[other] > 4.0f * autoEnv[autoChan]) autoChan = other;
                    x = autoChan == 0 ? l[i] : r[i];
                }
                else x = chan == 0 ? l[i] : chan == 1 ? r[i] : 0.5f * (l[i] + r[i]);
            }
            x *= inGain.next();
            inPeak = std::max (inPeak, std::abs (x));
            if (tunerOn && ++tunerPhase >= tunerDecimation) { tunerPhase = 0; if (tunerCount < (int) tunerScratch.size()) tunerScratch[(size_t) tunerCount++] = (float) tunerLp.lp (x); }
            else if (tunerOn) tunerLp.lp (x);
            if (transposeState > 0) x = transposer[transposeState - 1].process (x);
            mono[(size_t) i] = x;
        }
        if (tunerCount > 0)
        {
            int s1, n1, s2, n2;
            tunerFifo.prepareToWrite (tunerCount, s1, n1, s2, n2);
            if (n1 > 0) std::copy (tunerScratch.begin(), tunerScratch.begin() + n1, tunerData.begin() + s1);
            if (n2 > 0) std::copy (tunerScratch.begin() + n1, tunerScratch.begin() + n1 + n2, tunerData.begin() + s2);
            tunerFifo.finishedWrite (n1 + n2);
        }
        float* outR = r != nullptr && numOut > 1 ? r : tr.data();
        std::copy (mono.begin(), mono.begin() + n, l); std::copy (mono.begin(), mono.begin() + n, outR);
        if (live->isPrepared()) live->process (l, outR, n);

        // spillover: the previous rig keeps ringing with silence going in
        if (trail != nullptr && ! trailDone.load())
        {
            std::fill (tl.begin(), tl.begin() + n, 0.0f); std::fill (tr.begin(), tr.begin() + n, 0.0f);
            trail->process (tl.data(), tr.data(), n);
            float e = 0.0f;
            for (int i = 0; i < n; ++i) { l[i] += tl[(size_t) i]; outR[i] += tr[(size_t) i]; e = std::max (e, std::abs (tl[(size_t) i]) + std::abs (tr[(size_t) i])); }
            trailSamples -= n;
            if (trailSamples <= 0 || (e < 1.0e-5f && trailSamples < (int) (9.0 * fs))) trailDone.store (true);
        }

        auto lim = [] (float v) noexcept { const float t = 0.84f, av = std::abs (v); if (av <= t) return v; const float o = (av - t) / (1.0f - t); return std::copysign (t + (1.0f - t) * std::tanh (o), v); };
        if (eqOn)
            for (int i = 0; i < n; ++i)
            {
                double a = l[i], b = outR[i];
                for (int k = 0; k < 5; ++k) { a = gEq[0][k].process (a); b = gEq[1][k].process (b); }
                l[i] = (float) a; outR[i] = (float) b;
            }
        for (int i = 0; i < n; ++i)
        {
            const float g = outGain.next() * muteGain.next();
            l[i] = lim (l[i] * g); outR[i] = lim (outR[i] * g);
            outPeak = std::max (outPeak, std::max (std::abs (l[i]), std::abs (outR[i])));
            if (r == nullptr || numOut < 2) l[i] = 0.5f * (l[i] + outR[i]);
        }
    }
    meterIn.store (inPeak); meterOut.store (outPeak);
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, total);
    pendingLatency.store (live->latency());
    const double took = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks);
    const float load = (float) (took / ((double) total / fs));
    cpuLoad.store (cpuLoad.load() + 0.08f * (load - cpuLoad.load()));
}

void NexusProcessor::timerCallback()
{
    if (trail != nullptr && trailDone.load())
    {
        std::unique_ptr<Chain> dead;
        { const juce::SpinLock::ScopedLockType sl (graphLock); dead = std::move (trail); }
        trailDone.store (false);
    }
    if (pendingLatency.load() != getLatencySamples()) setLatencySamples (pendingLatency.load());
}

//==============================================================================
// Rig editing
void NexusProcessor::loadChain (const juce::var& v)
{
    auto fresh = Chain::fromVar (v);
    if (! v.hasProperty ("tempo")) fresh->tempo.store (live->tempo.load());      // older rigs keep the tempo you are at
    if (isPrepared) fresh->prepare (fs, maxBlock);
    std::unique_ptr<Chain> dead;
    {
        const juce::SpinLock::ScopedLockType sl (graphLock);
        dead = std::move (trail);
        trail = std::move (live);
        live = std::move (fresh);
        trailSamples = (int) (10.0 * fs); trailDone.store (false);
    }
    ++changeCount;
}

void NexusProcessor::setBlock (int row, int col, const juce::String& model)
{
    if (! juce::isPositiveAndBelow (row, Chain::rows) || ! juce::isPositiveAndBelow (col, Chain::cols)) return;
    std::unique_ptr<Block> b;
    if (model.isNotEmpty()) { b = createBlock (model); if (b == nullptr) return; live->adopt (b.get()); if (isPrepared) b->prepareBlock (fs, maxBlock); }
    { const juce::SpinLock::ScopedLockType sl (graphLock); std::swap (live->grid[row][col], b); }
    edited();
}

void NexusProcessor::moveBlock (int fr, int fc, int tr_, int tc)
{
    if (! juce::isPositiveAndBelow (fr, Chain::rows) || ! juce::isPositiveAndBelow (fc, Chain::cols)
        || ! juce::isPositiveAndBelow (tr_, Chain::rows) || ! juce::isPositiveAndBelow (tc, Chain::cols) || (fr == tr_ && fc == tc)) return;
    { const juce::SpinLock::ScopedLockType sl (graphLock); std::swap (live->grid[fr][fc], live->grid[tr_][tc]); }
    edited();
}

void NexusProcessor::setParam (int row, int col, int param, float value)
{
    if (auto* b = live->at (row, col)) { b->set (param, value); modified = true; }
}

void NexusProcessor::toggleBlock (int row, int col)
{
    if (auto* b = live->at (row, col)) { b->enabled.store (! b->enabled.load()); edited(); }
}

void NexusProcessor::setScene (int s)
{
    if (s == live->scene || ! juce::isPositiveAndBelow (s, Block::numScenes)) return;
    live->setScene (s);
    ++changeCount;
}

void NexusProcessor::renameScene (int s, const juce::String& name)
{
    if (! juce::isPositiveAndBelow (s, Block::numScenes)) return;
    while (live->sceneNames.size() <= s) live->sceneNames.add ({});
    live->sceneNames.set (s, name.trim().substring (0, 16));
    edited();
}

void NexusProcessor::setBlockFile (int row, int col, const juce::String& path)
{
    if (auto* b = live->at (row, col))
    {
        b->userFile = path; b->fileChanged();
        { const juce::SpinLock::ScopedLockType sl (graphLock); b->commitFile(); }
        edited();
    }
}

void NexusProcessor::clearCC (int row, int col, int param)
{
    if (auto* b = live->at (row, col))
    {
        if (param < 0) b->bypassCC.store (-1); else if (param < b->numParams()) b->paramCC[(size_t) param].store (-1);
        edited();
    }
}

void NexusProcessor::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001, gap = now - lastTap;
    lastTap = now;
    if (gap > 2.0 || gap < 0.15) { tapCount = 1; tapAvg = 0.0; return; }
    tapAvg = tapCount <= 1 ? gap : tapAvg + (gap - tapAvg) / juce::jmin (tapCount, 4);
    ++tapCount;
    setTempo ((float) (std::round (600.0 / tapAvg) / 10.0));
}

bool NexusProcessor::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets.entries.size())) return false;
    loadChain (presets.entries[(size_t) index].chain);
    presets.current = index; soundLabel = {}; modified = false;
    ++changeCount;
    return true;
}

int NexusProcessor::savePreset (const juce::String& name)
{
    const int i = presets.save (name, live->toVar());
    if (i >= 0) { soundLabel = {}; modified = false; ++changeCount; }
    return i;
}

juce::String NexusProcessor::presetName() const
{
    if (soundLabel.isNotEmpty()) return soundLabel;
    if (juce::isPositiveAndBelow (presets.current, (int) presets.entries.size())) return presets.entries[(size_t) presets.current].name;
    return "New Rig";
}

//==============================================================================
void NexusProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("chain", live->toVar());
    o->setProperty ("preset", presetName());
    if (auto xml = apvts.copyState().createXml()) o->setProperty ("params", xml->toString());
    const auto s = juce::JSON::toString (juce::var (o), true);
    dest.append (s.toRawUTF8(), s.getNumBytesAsUTF8());
}

void NexusProcessor::setStateInformation (const void* data, int size)
{
    const auto v = juce::JSON::parse (juce::String::fromUTF8 (static_cast<const char*> (data), size));
    if (! v.isObject()) return;
    if (auto xml = juce::parseXML (v.getProperty ("params", "").toString()))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
    loadChain (v.getProperty ("chain", Chain::defaultRig()));
    presets.current = presets.find (v.getProperty ("preset", "").toString());
}

//==============================================================================
// Songs and transport (sections store whole rigs)
void NexusProcessor::loadSong (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) songs.songs.size())) return;
    songIndex = index;
    { const juce::SpinLock::ScopedLockType sl (timelineLock); pendingTimeline.build (songs.songs[(size_t) index]); timelineDirty.store (true); }
    playing.store (false); queuedSection.store (-1); seekTo.store (0.0); posBeats.store (0.0);
    appliedSection = -1;
    applySection (0);
}

void NexusProcessor::songEdited()
{
    if (currentSong() == nullptr) return;
    const juce::SpinLock::ScopedLockType sl (timelineLock);
    pendingTimeline.build (*currentSong()); timelineDirty.store (true);
    ++changeCount;
}

void NexusProcessor::play()
{
    if (currentSong() == nullptr) { if (songs.songs.empty()) return; loadSong (0); }
    const double pending = seekTo.load(), pos = pending >= 0.0 ? pending : posBeats.load();
    if (pos >= pendingTimeline.length() - 1.0e-6) { seekTo.store (0.0); applySection (0); }
    playing.store (true); ++changeCount;
}

void NexusProcessor::stop() { playing.store (false); ++changeCount; }

void NexusProcessor::jumpToSection (int index, bool queued)
{
    auto* s = currentSong();
    if (s == nullptr || ! juce::isPositiveAndBelow (index, (int) s->sections.size())) return;
    if (queued && playing.load()) { queuedSection.store (index); ++changeCount; return; }
    queuedSection.store (-1);
    apollo::SongTimeline t; t.build (*s);
    seekTo.store (t.start[index]);
    applySection (index);
}

void NexusProcessor::applySection (int index)
{
    auto* s = currentSong();
    if (s == nullptr || ! juce::isPositiveAndBelow (index, (int) s->sections.size())) return;
    if (index != appliedSection)
    {
        appliedSection = index;
        const auto& snd = s->sections[(size_t) index].sound;
        if (snd.isObject()) { loadChain (snd); live->tempo.store ((float) juce::jlimit (30.0, 300.0, s->sectionBpm (index))); soundLabel = s->name + " - " + s->sections[(size_t) index].name; presets.current = -1; modified = false; }
    }
    ++changeCount;
}

void NexusProcessor::captureSection (int index)
{
    if (! juce::isPositiveAndBelow (songIndex, (int) songs.songs.size())) return;
    auto song = songs.songs[(size_t) songIndex];
    if (! juce::isPositiveAndBelow (index, (int) song.sections.size())) return;
    song.sections[(size_t) index].sound = live->toVar();
    songs.save (song);
    ++changeCount;
}

void NexusProcessor::handleAsyncUpdate()
{
    if (const int ms = midiSong.exchange (-1); ms >= 0) loadSong (ms);
    if (const int pc = midiProgram.exchange (-1); pc >= 0)
    {
        if (currentSong() != nullptr) jumpToSection (pc, false);
        else if (pc < presets.slots.size())                       // no song loaded: program change picks the preset in that slot
            for (int i = 0; i < (int) presets.entries.size(); ++i) if (presets.entries[(size_t) i].key() == presets.slots[pc]) { loadPreset (i); break; }
    }
    if (const int sc = midiScene.exchange (-1); sc >= 0) setScene (juce::jmin (sc, Block::numScenes - 1));
    if (const int tu = midiTuner.exchange (-1); tu >= 0) { tunerActive.store (tu >= 64); ++changeCount; }
    if (midiTap.exchange (false)) tapTempo();
    if (const int cc = learnedCC.exchange (-1); cc >= 0 && learning.load())
    {
        const int t = learnTarget.load(), row = t >> 16, col = (t >> 8) & 0xff, param = (t & 0xff) - 1;
        if (auto* b = live->at (row, col))
        {
            if (param < 0) b->bypassCC.store (cc); else if (param < b->numParams()) b->paramCC[(size_t) param].store (cc);
        }
        learning.store (false); edited();
    }
    if (const int w = sectionRequest.load(); w >= 0 && w != appliedSection) applySection (w);
}

void NexusProcessor::runTransport (juce::MidiBuffer& midi, int n)
{
    if (timelineDirty.load())
    {
        const juce::SpinLock::ScopedTryLockType t (timelineLock);
        if (t.isLocked()) { timeline = pendingTimeline; timelineDirty.store (false); }
    }
    double pos = posBeats.load();
    if (const double s = seekTo.exchange (-1.0); s >= 0.0) { pos = s; audioSection = timeline.sectionAt (pos); }
    const bool follow = followMidi.load();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isMidiClock())
        {
            const juce::int64 at = sampleCounter + meta.samplePosition;
            const double gap = (double) (at - lastClockSample);
            if (gap > 0.0 && gap < 0.1 * fs)                         // follow the incoming tempo (for tempo-synced delays)
            {
                clockInterval = clockInterval <= 0.0 ? gap : clockInterval + 0.05 * (gap - clockInterval);
                const float bpm = (float) (60.0 * fs / (24.0 * clockInterval));
                if (bpm >= 30.0f && bpm <= 300.0f && follow) { const juce::SpinLock::ScopedTryLockType g (graphLock); if (g.isLocked()) live->tempo.store (std::round (bpm * 2.0f) * 0.5f); }
            }
            else clockInterval = 0.0;
            lastClockSample = at; if (follow && extRunning) pos += 1.0 / 24.0;
        }
        else if (m.isMidiStart())  { if (follow) { extRunning = true; pos = 0.0; playing.store (true); } }
        else if (m.isMidiContinue()) { if (follow) { extRunning = true; playing.store (true); } }
        else if (m.isMidiStop())   { if (follow) { extRunning = false; playing.store (false); } }
        else if (m.isSongPositionPointer()) { if (follow) pos = m.getSongPositionPointerMidiBeat() / 4.0; }
        else if (m.isProgramChange()) { midiProgram.store (m.getProgramChangeNumber()); triggerAsyncUpdate(); }
        else if (m.isController())
        {
            const int num = m.getControllerNumber(), val = m.getControllerValue();
            if (learning.load())  { learnedCC.store (num); triggerAsyncUpdate(); }
            else if (num == 16)   { midiSong.store (val); triggerAsyncUpdate(); }
            else if (num == 64)   { if (val >= 64) { midiTap.store (true); triggerAsyncUpdate(); } }
            else if (num == 68)   { midiTuner.store (val); triggerAsyncUpdate(); }
            else if (num == 69)   { midiScene.store (val); triggerAsyncUpdate(); }
            else if (numCC < 64)  ccEvents[numCC++] = { num, val };
        }
    }
    const bool ext = follow && (sampleCounter - lastClockSample) < (juce::int64) (0.5 * fs);
    extClockActive.store (ext);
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
        const bool driven = ext || hostDriven;
        if (pos >= end)
        {
            const int q = queuedSection.exchange (-1);
            if (q >= 0 && q < timeline.count && ! driven) { pos = timeline.start[q] + (pos - end); audioSection = q; }
            else if (loopOn.load() && ! driven)       { pos -= end - timeline.start[cur]; audioSection = cur; }
            else if (cur + 1 >= timeline.count)        { pos = timeline.length(); playing.store (false); audioSection = cur; }
            else                                       audioSection = timeline.sectionAt (pos);
        }
        else if (driven || pos < timeline.start[cur]) audioSection = timeline.sectionAt (pos);
        int target = audioSection;
        const double look = 0.025 * timeline.bpm[juce::jlimit (0, timeline.count - 1, audioSection)] / 60.0;
        if (playing.load() && pos + look >= timeline.start[audioSection + 1])
        {
            const int q = queuedSection.load();
            if (q >= 0 && ! driven) target = q;
            else if (loopOn.load() && ! driven) target = audioSection;
            else if (audioSection + 1 < timeline.count) target = audioSection + 1;
        }
        if (target != sectionRequest.load()) { sectionRequest.store (target); triggerAsyncUpdate(); }
    }
    posBeats.store (pos);
    sampleCounter += n;
}

//==============================================================================
// iPad remote API
namespace
{
juce::var paramsVar (const Block& b)
{
    juce::Array<juce::var> ps;
    for (int i = 0; i < b.numParams(); ++i)
    {
        const auto& s = b.info.params[(size_t) i];
        juce::Array<juce::var> ch; for (auto& c : s.choices) ch.add (c);
        ps.add (obj ({ { "id", s.id }, { "name", s.name }, { "value", b.get (i) }, { "min", s.min }, { "max", s.max }, { "def", s.def },
                       { "skew", s.skew }, { "step", s.step }, { "unit", s.unit }, { "choices", ch }, { "bool", s.isBool }, { "text", s.text (b.get (i)) }, { "cc", b.paramCC[(size_t) i].load() } }));
    }
    return ps;
}
juce::var chainSummary (const juce::var& chain)
{
    juce::Array<juce::var> blocks;
    if (auto* rows = chain.getProperty ("rows", {}).getArray())
        for (auto& r : *rows)
            if (auto* sl = r.getProperty ("slots", {}).getArray())
                for (auto& b : *sl)
                    if (b.isObject())
                        if (auto* m = findModel (b.getProperty ("model", "").toString()))
                            blocks.add (obj ({ { "model", m->id }, { "name", m->name }, { "colour", m->getColour().toDisplayString (false).toLowerCase().paddedLeft ('#', 7) }, { "on", b.getProperty ("on", true) },
                                               { "cat", juce::String (categoryName (m->category)) } }));
    return blocks;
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

juce::var NexusProcessor::remoteRequest (const juce::String& method, const juce::String& path, const juce::var& body, int& status)
{
    const auto route = path.upToFirstOccurrenceOf ("?", false, false);
    status = 200;
    auto ok = [] { return obj ({ { "ok", true } }); };

    if (route == "/api/state")
    {
        juce::Array<juce::var> rows;
        for (int r = 0; r < Chain::rows; ++r)
        {
            juce::Array<juce::var> slots;
            for (int c = 0; c < Chain::cols; ++c)
            {
                auto* b = live->at (r, c);
                if (b == nullptr) { slots.add ({}); continue; }
                slots.add (obj ({ { "model", b->info.id }, { "name", b->info.name }, { "cat", juce::String (categoryName (b->info.category)) },
                                  { "colour", b->info.getColour().toDisplayString (false).toLowerCase().paddedLeft ('#', 7) }, { "on", b->enabled.load() }, { "params", paramsVar (*b) },
                                  { "cc", b->bypassCC.load() }, { "file", juce::File (b->userFile).getFileName() }, { "fileKind", b->fileKind() }, { "fileStatus", b->fileStatus() } }));
            }
            rows.add (obj ({ { "slots", slots }, { "level", live->rowLevel[r].load() }, { "pan", live->rowPan[r].load() } }));
        }
        const auto* song = currentSong();
        const double pos = posBeats.load();
        int bar = 0; double beat = 0, secStart = 0, secLen = 0;
        if (song != nullptr && appliedSection >= 0)
        {
            apollo::SongTimeline t; t.build (*song);
            const int sec = juce::jlimit (0, t.count - 1, t.sectionAt (pos));
            const int meter = song->sectionMeter (sec);
            secStart = t.start[sec]; secLen = t.start[sec + 1] - t.start[sec];
            bar = (int) ((pos - secStart) / meter) + 1; beat = std::fmod (pos - secStart, (double) meter);
        }
        auto* params = new juce::DynamicObject();
        for (auto* prm : getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm)) params->setProperty (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()));
        juce::Array<juce::var> sceneList; for (int sc = 0; sc < Block::numScenes; ++sc) sceneList.add (live->sceneName (sc));
        return obj ({ { "rev", changeCount.load() }, { "prev", paramRev.load() }, { "scene", live->scene }, { "scenes", sceneList }, { "tempo", live->tempo.load() },
                      { "cpu", cpuLoad.load() }, { "learning", learning.load() }, { "tuner", tunerActive.load() }, { "tunerHz", tunerEngine.hz.load() }, { "tunerMute", tunerMute.load() }, { "preset", presetName() }, { "presetIndex", presets.current }, { "modified", modified },
                      { "routing", juce::String (Chain::routingName (live->routing.load())) }, { "rows", rows },
                      { "song", song != nullptr ? juce::var (song->name) : juce::var() }, { "songIndex", songIndex },
                      { "section", appliedSection }, { "queued", queuedSection.load() }, { "playing", playing.load() }, { "loop", loopOn.load() },
                      { "follow", followMidi.load() }, { "ext", extClockActive.load() }, { "pos", pos }, { "bar", bar }, { "beat", beat },
                      { "sectionStart", secStart }, { "sectionLength", secLen }, { "meterIn", meterIn.load() }, { "meterOut", meterOut.load() },
                      { "params", juce::var (params) } });
    }
    if (route == "/api/info")
    {
        juce::Array<juce::var> models, addr;
        for (auto& m : catalog()) models.add (obj ({ { "id", m.id }, { "name", m.name }, { "cat", juce::String (categoryName (m.category)) },
                                                     { "colour", m.getColour().toDisplayString (false).toLowerCase().paddedLeft ('#', 7) }, { "blurb", m.blurb } }));
        for (auto& a : RemoteServer::addresses (getRemotePort())) addr.add (a);
        return obj ({ { "models", models }, { "version", juce::String (JucePlugin_VersionString) }, { "addresses", addr }, { "product", "nexus" } });
    }
    if (route == "/api/block" && method == "POST")
    {
        const auto action = body.getProperty ("action", "").toString();
        const int r = (int) body.getProperty ("row", -1), c = (int) body.getProperty ("col", -1);
        if (action == "set")
        {
            auto* b = live->at (r, c); if (b == nullptr) { status = 400; return {}; }
            const int idx = body.hasProperty ("param") ? (int) body.getProperty ("param", -1) : b->indexOf (body.getProperty ("id", "").toString());
            setParam (r, c, idx, (float) body.getProperty ("value", 0.0f));
            return obj ({ { "ok", true }, { "text", juce::isPositiveAndBelow (idx, b->numParams()) ? b->info.params[(size_t) idx].text (b->get (idx)) : juce::String() } });
        }
        if (action == "toggle") { toggleBlock (r, c); return ok(); }
        if (action == "file")
        {
            auto* b = live->at (r, c); if (b == nullptr || b->fileKind().isEmpty()) { status = 400; return {}; }
            const auto name = juce::File::createLegalFileName (body.getProperty ("name", "").toString());
            const auto f = Block::userFolder (b->fileKind()).getChildFile (name);
            if (name.isEmpty()) setBlockFile (r, c, {});
            else if (f.existsAsFile()) { setBlockFile (r, c, f.getFullPathName()); if (b->info.id == "cab") b->set (0, (float) CabBlock::userCab); }
            else { status = 404; return {}; }
            return ok();
        }
        if (action == "add" || action == "replace") { setBlock (r, c, body.getProperty ("model", "").toString()); return ok(); }
        if (action == "remove") { setBlock (r, c, {}); return ok(); }
        if (action == "move") { moveBlock (r, c, (int) body.getProperty ("toRow", 0), (int) body.getProperty ("toCol", 0)); return ok(); }
        status = 400; return {};
    }
    if (route == "/api/files")
    {
        const auto kind = queryParam (path, "kind") == "nam" ? juce::String ("nam") : juce::String ("ir");
        const auto dir = Block::userFolder (kind);
        auto files = dir.findChildFiles (juce::File::findFiles, false, kind == "nam" ? "*.nam" : "*.wav;*.aif;*.aiff");
        files.sort();
        juce::Array<juce::var> names; for (auto& f : files) names.add (f.getFileName());
        return obj ({ { "files", names }, { "folder", dir.getFullPathName() } });
    }
    if (route == "/api/scene" && method == "POST")
    {
        if (body.hasProperty ("name")) renameScene ((int) body.getProperty ("scene", live->scene), body.getProperty ("name", "").toString());
        else setScene ((int) body.getProperty ("scene", 0));
        return ok();
    }
    if (route == "/api/tuner" && method == "POST")
    {
        if (body.hasProperty ("mute")) tunerMute.store ((bool) body.getProperty ("mute", true));
        if (body.hasProperty ("on")) setTuner ((bool) body.getProperty ("on", false));
        return ok();
    }
    if (route == "/api/tempo" && method == "POST")
    {
        if (body.hasProperty ("bpm")) setTempo ((float) body.getProperty ("bpm", 120.0f)); else tapTempo();
        return obj ({ { "ok", true }, { "tempo", live->tempo.load() } });
    }
    if (route == "/api/learn" && method == "POST")
    {
        const auto action = body.getProperty ("action", "start").toString();
        const int r = (int) body.getProperty ("row", -1), c = (int) body.getProperty ("col", -1), prm = (int) body.getProperty ("param", -1);
        if (action == "start") startLearn (r, c, prm); else if (action == "cancel") cancelLearn(); else if (action == "clear") clearCC (r, c, prm);
        return ok();
    }
    if (route == "/api/routing" && method == "POST")
    {
        if (body.hasProperty ("mode")) setRouting (Chain::routingFromName (body.getProperty ("mode", "series").toString()));
        for (int r = 0; r < Chain::rows; ++r)
        {
            if (body.hasProperty ("level" + juce::String (r))) live->rowLevel[r].store ((float) body.getProperty ("level" + juce::String (r), 1.0f));
            if (body.hasProperty ("pan" + juce::String (r))) live->rowPan[r].store ((float) body.getProperty ("pan" + juce::String (r), 0.0f));
        }
        ++changeCount; return ok();
    }
    if (route == "/api/param" && method == "POST")
    {
        if (auto* rp = apvts.getParameter (body.getProperty ("id", "").toString()))
        { rp->setValueNotifyingHost (rp->convertTo0to1 ((float) body.getProperty ("value", 0.0f))); return ok(); }
        status = 400; return {};
    }
    if (route == "/api/presets")
    {
        juce::Array<juce::var> list;
        for (int i = 0; i < (int) presets.entries.size(); ++i)
        {
            const auto& e = presets.entries[(size_t) i];
            list.add (obj ({ { "name", e.name }, { "factory", e.factory }, { "fav", presets.favourites.contains (e.key()) }, { "slot", presets.slotOf (i) },
                             { "colour", presets.colours.getWithDefault (e.key(), juce::var()) }, { "blocks", chainSummary (e.chain) } }));
        }
        return obj ({ { "presets", list }, { "current", presets.current } });
    }
    if (route == "/api/preset" && method == "POST")
    {
        const auto action = body.getProperty ("action", "load").toString();
        const int index = body.hasProperty ("index") ? (int) body.getProperty ("index", -1) : presets.find (body.getProperty ("name", "").toString());
        const auto key = juce::isPositiveAndBelow (index, (int) presets.entries.size()) ? presets.entries[(size_t) index].key() : juce::String();
        bool done = false;
        if (action == "load") done = loadPreset (index);
        else if (action == "save") done = savePreset (body.getProperty ("name", "").toString()) >= 0;
        else if (action == "delete") done = presets.remove (index);
        else if (action == "rename") done = presets.rename (index, body.getProperty ("name", "").toString());
        else if (action == "fav" && key.isNotEmpty()) { if (presets.favourites.contains (key)) presets.favourites.removeString (key); else presets.favourites.add (key); presets.saveLayout(); done = true; }
        else if (action == "colour" && key.isNotEmpty()) { presets.colours.set (key, body.getProperty ("colour", "").toString()); presets.saveLayout(); done = true; }
        else if (action == "move" && key.isNotEmpty())
        {
            const int to = juce::jlimit (0, 999, (int) body.getProperty ("slot", 0)), from = presets.slots.indexOf (key);
            while (presets.slots.size() <= juce::jmax (to, from)) presets.slots.add ({});
            const auto other = presets.slots[to];
            presets.slots.set (to, key); if (from >= 0) presets.slots.set (from, other);
            presets.saveLayout(); done = true;
        }
        else if (action == "saveTo")
        {
            const int slot = (int) body.getProperty ("slot", -1);
            const int i = savePreset (body.getProperty ("name", "").toString());
            if (i >= 0 && slot >= 0)
            {
                const auto k = presets.entries[(size_t) i].key();
                const int from = presets.slots.indexOf (k);
                while (presets.slots.size() <= slot) presets.slots.add ({});
                const auto other = presets.slots[slot];
                presets.slots.set (slot, k); if (from >= 0 && from != slot) presets.slots.set (from, other);
                presets.saveLayout();
            }
            done = i >= 0;
        }
        ++changeCount;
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
            const bool wasCurrent = currentSong() != nullptr && currentSong()->name == (prev.isNotEmpty() ? prev : song.name);
            songs.save (song, prev);
            if (wasCurrent) { songIndex = songs.indexOf (song.name); songEdited(); }
            ++changeCount; return ok();
        }
        if (action == "delete")
        {
            const auto name = body.getProperty ("name", "").toString();
            const bool wasCurrent = currentSong() != nullptr && currentSong()->name == name;
            const auto cur = currentSong() != nullptr ? currentSong()->name : juce::String();
            songs.remove (name);
            if (wasCurrent) { songIndex = -1; appliedSection = -1; playing.store (false); } else if (cur.isNotEmpty()) songIndex = songs.indexOf (cur);
            ++changeCount; return ok();
        }
        if (action == "load") { loadSong ((int) body.getProperty ("index", -1)); return ok(); }
        if (action == "order")
        {
            const auto cur = currentSong() != nullptr ? currentSong()->name : juce::String();
            juce::StringArray names; if (auto* arr = body.getProperty ("names", {}).getArray()) for (auto& x : *arr) names.add (x.toString());
            songs.setOrder (names);
            if (cur.isNotEmpty()) songIndex = songs.indexOf (cur);
            ++changeCount; return ok();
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
        else if (action == "follow") { followMidi.store ((bool) body.getProperty ("on", ! followMidi.load())); ++changeCount; }
        else if (action == "jump") jumpToSection ((int) body.getProperty ("section", 0), (bool) body.getProperty ("queued", false));
        else if (action == "next" || action == "prev")
        {
            if (song != nullptr)
            {
                const int n = (int) song->sections.size();
                jumpToSection (juce::jlimit (0, n - 1, juce::jmax (0, appliedSection) + (action == "next" ? 1 : -1)), (bool) body.getProperty ("queued", false));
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
                if (const int i = (int) body.getProperty ("section", -1); juce::isPositiveAndBelow (i, (int) song->sections.size()) && song->sections[(size_t) i].sound.isObject())
                    loadChain (song->sections[(size_t) i].sound);
            ++changeCount; return ok();
        }
    }
    status = 404;
    return obj ({ { "error", "unknown endpoint" } });
}

juce::AudioProcessorEditor* NexusProcessor::createEditor() { return new NexusEditor (*this); }
} // namespace nexus

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new nexus::NexusProcessor(); }
