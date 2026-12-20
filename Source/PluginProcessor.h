#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/Amp.h"
#include "dsp/Pedals.h"
#include "dsp/Effects.h"
#include "dsp/MultiVoicer.h"
#include "dsp/Transposer.h"

struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;   // real-world values, everything else = default
};

class ApolloAudioProcessor final : public juce::AudioProcessor, private juce::AsyncUpdater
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
    bool acceptsMidi() const override { return false; }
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
    std::atomic<float> meterIn { 0.0f }, meterOut { 0.0f }, gateGainMeter { 1.0f }, compGrMeter { 0.0f };

    // tuner: decimated raw input (before transpose) for the editor's pitch detector
    static constexpr int tunerDecimation = 4;
    std::atomic<bool> tunerActive { false }, tunerMute { true };
    juce::AbstractFifo tunerFifo { 16384 };
    std::vector<float> tunerData = std::vector<float> (16384, 0.0f);
    double getTunerRate() const noexcept { return fs / tunerDecimation; }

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

    // DSP
    apollo::NoiseGate gate;
    apollo::MultiVoicer voicer;
    apollo::Compressor comp;
    apollo::GreenDrive od1;
    apollo::GoldDrive od2;
    apollo::Amp amp;
    apollo::GraphicEQ eq;
    apollo::Chorus chorus;
    apollo::Delay delay;
    apollo::Reverb reverb;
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
