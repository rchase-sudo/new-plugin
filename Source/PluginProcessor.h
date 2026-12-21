#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/Amp.h"
#include "dsp/Pedals.h"
#include "dsp/Effects.h"
#include "dsp/MultiVoicer.h"
#include "dsp/Transposer.h"
#include "Presets.h"
#include "Songs.h"

#include "Remote.h"
#include "TunerEngine.h"

struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;   // real-world values, everything else = default
};

class ApolloAudioProcessor final : public juce::AudioProcessor, public RemoteHost, private juce::AsyncUpdater
{
public:
    ApolloAudioProcessor();
    ~ApolloAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Apollo Trinity"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- used by the editor ----
    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { *this };
    apollo::SongLibrary songs;

    // ---- sounds (message thread) ----
    /** Every sound parameter (not input/output level, input channel or quality) as { id: value }. */
    juce::var captureSound() const;
    /** Applies a captured sound with spillover: delay and reverb tails of the old sound keep ringing. */
    void applySound (const juce::var& sound);
    /** Called before any patch change so the audio thread hands the old effects over to the trails. */
    void beginPatchChange() noexcept { patchGen.fetch_add (1); }
    std::atomic<int> changeCount { 0 };         // bumped when the preset / song / section changes (editor + remote refresh)

    // ---- songs and transport (message thread unless noted) ----
    void loadSong (int index);
    void play(); void stop();
    void setLoop (bool on) { loopOn.store (on); changeCount++; }
    /** Jumps to a section now, or (queued) when the current section ends. */
    void jumpToSection (int index, bool queued);
    void captureSection (int index);
    int getSongIndex() const noexcept { return songIndex; }
    int getSection() const noexcept { return appliedSection; }
    const apollo::Song* currentSong() const { return juce::isPositiveAndBelow (songIndex, (int) songs.songs.size()) ? &songs.songs[(size_t) songIndex] : nullptr; }
    /** Re-reads the current song (after an edit) without moving the transport. */
    void songEdited();
    std::atomic<bool> playing { false }, loopOn { false }, followMidi { true }, extClockActive { false };
    std::atomic<double> posBeats { 0.0 };
    std::atomic<int> queuedSection { -1 };
    juce::String presetDisplayName() const;
    juce::String soundLabel;     // section name when the sound came from a song section (message thread)

    /** Remote control API (iPad). Runs on the message thread. */
    juce::var remoteRequest (const juce::String& method, const juce::String& path, const juce::var& body, int& status) override;
    int getRemotePort() const;
    std::atomic<float> meterIn { 0.0f }, meterOut { 0.0f }, gateGainMeter { 1.0f }, compGrMeter { 0.0f };

    // tuner: decimated raw input (before transpose) for the editor's pitch detector
    static constexpr int tunerDecimation = 4;
    std::atomic<bool> tunerActive { false }, tunerMute { true };
    juce::AbstractFifo tunerFifo { 16384 };
    std::vector<float> tunerData = std::vector<float> (16384, 0.0f);
    double getTunerRate() const noexcept { return fs / tunerDecimation; }
    apollo::TunerEngine tunerEngine { tunerActive, tunerFifo, tunerData, [this] { return getTunerRate(); } };

    void loadUserIR (const juce::File&);
    juce::String getUserIRName() const;
    static const std::vector<FactoryPreset>& getFactoryPresets();
    bool savePresetToFile (const juce::File&);
    bool loadPresetFromFile (const juce::File&);

    /** Applies pending cabinet / latency changes. Runs on the message thread (or directly in offline tests). */
    void handleAsyncUpdate() override;

    static constexpr int kUserCabIndex = 3;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float p (const char* id) const noexcept { return apvts.getRawParameterValue (id)->load(); }
    void processChunk (float* mono, float* outL, float* outR, int n);
    void prepareOversampledChain (int quality);
    void applyState (const juce::ValueTree&);

    double fs = 48000.0;
    int maxBlock = 512, currentProgram = 0;

    // patch spillover: two effect slots, the old one rings out with its input faded to silence
    struct FxSlot
    {
        apollo::Delay delay; apollo::Reverb reverb; apollo::Smooth input, dlyIn, revIn;
        bool dlyRun = false, revRun = false; int dlyQuiet = 0, revQuiet = 0;
    };
    std::array<FxSlot, 2> fx; int fxCur = 0;
    std::atomic<int> patchGen { 0 }; int seenPatchGen = 0;
    std::array<apollo::Amp, 2> amps; int ampCur = 0, ampXfade = 0, ampXfadeLen = 1;

    // transport
    void runTransport (juce::MidiBuffer&, int numSamples);
    void applySection (int index);
    juce::SpinLock timelineLock; apollo::SongTimeline timeline, pendingTimeline; std::atomic<bool> timelineDirty { false };
    int songIndex = -1, appliedSection = -1;
    std::atomic<int> sectionRequest { -1 }, midiProgram { -1 }, midiSong { -1 };
    std::atomic<double> seekTo { -1.0 };
    juce::int64 sampleCounter = 0, lastClockSample = -1000000000; bool extRunning = false; int audioSection = -1;
    std::unique_ptr<RemoteServer> remote;

    // DSP
    apollo::NoiseGate gate;
    apollo::MultiVoicer voicer;
    apollo::Compressor comp;
    apollo::GreenDrive od1;
    apollo::GoldDrive od2;
    apollo::GraphicEQ eq;
    apollo::Chorus chorus;
    apollo::Doubler doubler;
    apollo::Biquad cabLoCut, cabHiCut;
    std::array<std::array<apollo::Biquad, 4>, 2> micEq;     // mic A / mic B voicing
    std::array<int, 2> micType { -1, -1 };
    apollo::Smooth micMix, roomMix;
    apollo::Reverb room;
    apollo::Transposer transposer[2];        // [0] low latency, [1] high quality
    int transposeState = 0;                  // 0 off, 1 low latency, 2 high quality
    int osLatency = 0;
    apollo::OnePole tunerLp; int tunerPhase = 0; std::array<float, 2048> tunerScratch {}; apollo::Smooth muteGain;
    void setMic (int slot, int type);
    apollo::Smooth inGain, outGain, cabLevel;
    std::array<apollo::Smooth, 6> ampSmooth;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversamplers[2];
    juce::dsp::Convolution cab;
    juce::AudioBuffer<float> monoBuf;

    int activeQuality = -1, activeAmp = -1;
    std::atomic<int> requestedCab { -1 }, loadedCab { -2 }, pendingLatency { 0 };
    int fadeIn = 0;
    juce::File userIR;
    juce::CriticalSection irLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ApolloAudioProcessor)
};
