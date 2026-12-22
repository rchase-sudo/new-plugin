// Apollo Nexus - modular modeler: build your own signal path from amps, cabs and effects.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "NexusGraph.h"
#include "../dsp/Transposer.h"
#include "../Songs.h"
#include "../Remote.h"
#include "../TunerEngine.h"

namespace nexus
{
/** Factory + user presets (Documents/Apollo Nexus Presets/*.json) with a QC-style slot layout. Message thread only. */
class PresetStore
{
public:
    struct Entry { juce::String name; bool factory = false; juce::File file; juce::var chain; juce::String key() const { return (factory ? "F:" : "U:") + name; } };
    PresetStore() { refresh(); }

    static juce::File dir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Apollo Nexus Presets");
        d.createDirectory(); return d;
    }
    void refresh();
    int find (const juce::String& name) const { for (int i = 0; i < (int) entries.size(); ++i) if (entries[(size_t) i].name == name) return i; return -1; }
    /** Saves (or overwrites) a user preset; returns its index. */
    int save (const juce::String& rawName, const juce::var& chain);
    bool remove (int i);
    bool rename (int i, const juce::String& rawName);

    // slot layout + colours + favourites (layout.json)
    juce::StringArray slots; juce::NamedValueSet colours; juce::StringArray favourites;
    void loadLayout(); void saveLayout(); void syncLayout();
    int slotOf (int i) const { return juce::isPositiveAndBelow (i, (int) entries.size()) ? slots.indexOf (entries[(size_t) i].key()) : -1; }

    std::vector<Entry> entries;
    int current = -1;
};

class NexusProcessor final : public juce::AudioProcessor, public RemoteHost, private juce::AsyncUpdater, private juce::Timer
{
public:
    NexusProcessor();
    ~NexusProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Apollo Nexus"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- signal path (message thread) ----
    /** The live chain. Read it on the message thread only; edits go through the functions below. */
    Chain& chain() { return *live; }
    juce::var chainVar() const { return live->toVar(); }
    /** Loads a whole rig. Delay and reverb tails of the old rig keep ringing (spillover). */
    void loadChain (const juce::var& v);
    void setBlock (int row, int col, const juce::String& model);     // empty model removes
    void moveBlock (int fromRow, int fromCol, int toRow, int toCol); // swaps
    void setRouting (int r) { live->routing.store (r); edited(); }
    void setParam (int row, int col, int param, float value);
    void toggleBlock (int row, int col);
    /** Scenes: eight variations of one rig (which blocks are on + their settings), switched with no gap. */
    void setScene (int s);
    int getScene() const { return live->scene; }
    void renameScene (int s, const juce::String& name);
    /** Loads an impulse response file into a cab block's "User IR" slot. */
    void setBlockFile (int row, int col, const juce::String& path);
    // tempo
    float getTempo() const { return live->tempo.load(); }
    void setTempo (float bpm) { live->tempo.store (juce::jlimit (30.0f, 300.0f, bpm)); ++changeCount; modified = true; }
    void tapTempo();
    // MIDI learn: the next CC that arrives is assigned to this block's bypass (param -1) or parameter
    void startLearn (int row, int col, int param) { learnTarget.store ((row << 16) | (col << 8) | (param + 1)); learning.store (true); ++changeCount; }
    void cancelLearn() { learning.store (false); ++changeCount; }
    void clearCC (int row, int col, int param);
    std::atomic<bool> learning { false };
    std::atomic<float> cpuLoad { 0.0f };
    std::atomic<int> paramRev { 0 };
    float autoEnv[2] { 0.0f, 0.0f }; int autoChan = 0;      // Auto input (audio thread)               // bumped when MIDI moves a parameter
    /** Bumped whenever the rig, preset, song or section changes (editor + iPad refresh). */
    std::atomic<int> changeCount { 0 };
    void edited() { ++changeCount; modified = true; }
    bool modified = false;

    // ---- presets ----
    PresetStore presets;
    bool loadPreset (int index);
    int savePreset (const juce::String& name);
    juce::String presetName() const;

    // ---- songs + transport (same behaviour as Trinity) ----
    apollo::SongLibrary songs;
    void loadSong (int index); void play(); void stop(); void jumpToSection (int index, bool queued); void captureSection (int index);
    void setLoop (bool on) { loopOn.store (on); ++changeCount; }
    const apollo::Song* currentSong() const { return juce::isPositiveAndBelow (songIndex, (int) songs.songs.size()) ? &songs.songs[(size_t) songIndex] : nullptr; }
    int getSongIndex() const noexcept { return songIndex; }
    int getSection() const noexcept { return appliedSection; }
    void songEdited();
    std::atomic<bool> playing { false }, loopOn { false }, followMidi { true }, extClockActive { false };
    std::atomic<double> posBeats { 0.0 };
    std::atomic<int> queuedSection { -1 };
    juce::String soundLabel;

    // ---- meters, tuner ----
    std::atomic<float> meterIn { 0.0f }, meterOut { 0.0f };
    static constexpr int tunerDecimation = 4;
    std::atomic<bool> tunerActive { false }, tunerMute { true };
    juce::AbstractFifo tunerFifo { 16384 };
    std::vector<float> tunerData = std::vector<float> (16384, 0.0f);
    double getTunerRate() const noexcept { return fs / tunerDecimation; }
    apollo::TunerEngine tunerEngine { tunerActive, tunerFifo, tunerData, [this] { return getTunerRate(); } };
    void setTuner (bool on) { tunerActive.store (on); ++changeCount; }

    juce::var remoteRequest (const juce::String& method, const juce::String& path, const juce::var& body, int& status) override;
    int getRemotePort() const { return remote != nullptr ? remote->port() : 0; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float p (const char* id) const noexcept { return apvts.getRawParameterValue (id)->load(); }
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void runTransport (juce::MidiBuffer&, int n);
    void applySection (int index);

    double fs = 48000.0; int maxBlock = 512; bool isPrepared = false;
    std::unique_ptr<Chain> live, trail;
    juce::SpinLock graphLock;
    std::atomic<bool> trailDone { false }; int trailSamples = 0;
    std::vector<float> tl, tr, mono;

    apollo::Transposer transposer[2]; int transposeState = 0;
    apollo::Smooth inGain, outGain, muteGain;
    apollo::OnePole tunerLp; int tunerPhase = 0; std::array<float, 2048> tunerScratch {};
    std::atomic<int> pendingLatency { 0 };

    // transport
    juce::SpinLock timelineLock; apollo::SongTimeline timeline, pendingTimeline; std::atomic<bool> timelineDirty { false };
    int songIndex = -1, appliedSection = -1;
    std::atomic<int> sectionRequest { -1 }, midiProgram { -1 }, midiSong { -1 }, midiScene { -1 }, midiTuner { -1 }, learnedCC { -1 }, learnTarget { 0 };
    std::atomic<bool> midiTap { false };
    struct CC { int num, val; }; CC ccEvents[64]; int numCC = 0;
    void applyCCs() noexcept;
    double lastTap = 0.0; int tapCount = 0; double tapAvg = 0.0;
    double clockInterval = 0.0;
    apollo::Biquad gEq[2][5]; float gEqState[5] { -999, -999, -999, -999, -999 };
    void updateGlobalEq();
    std::atomic<double> seekTo { -1.0 };
    juce::int64 sampleCounter = 0, lastClockSample = -1000000000; bool extRunning = false; int audioSection = -1;

    std::unique_ptr<RemoteServer> remote;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NexusProcessor)
};
} // namespace nexus
