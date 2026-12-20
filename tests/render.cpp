// Offline test: runs the real processor over a raw float32 mono file, or snapshots the UI.
//   ApolloRender render <in.f32> <out.f32> <sampleRate> <blockSize> <preset> [id=value ...]
//   ApolloRender shots <dir>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/dsp/PitchDetector.h"

static void settle (ApolloAudioProcessor& p, int block)
{
    juce::AudioBuffer<float> b (2, block); juce::MidiBuffer m;
    for (int i = 0; i < 40; ++i) { p.handleAsyncUpdate(); b.clear(); p.processBlock (b, m); juce::Thread::sleep (15); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) return 1;
    const juce::String mode (argv[1]);
    ApolloAudioProcessor proc;

    if (mode == "shots")
    {
        const juce::File dir (argv[2]); dir.createDirectory();
        proc.setCurrentProgram (0);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* e = dynamic_cast<ApolloAudioProcessorEditor*> (ed.get());
        auto shot = [&] (const juce::String& name)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (450);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (dir.getChildFile (name + ".png")); os.setPosition (0); os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
        };
        for (int page = 0; page < 5; ++page) { e->showPage (page); shot ("page" + juce::String (page)); }
        e->showPage (0); e->showTuner (true); proc.tunerActive.store (true); shot ("tuner"); e->showTuner (false);
        e->showPresets (true); shot ("presets"); e->showPresets (false);
        for (int a = 1; a < 3; ++a)
        {
            auto* prm = proc.apvts.getParameter ("amp_type"); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) a));
            e->showPage (0); shot ("rig" + juce::String (a));
        }
        return 0;
    }

    if (mode == "tuner")       // tuner <in.f32> <sampleRate>: feeds the processor with the tuner on, prints detections
    {
        juce::MemoryBlock in; juce::File (argv[2]).loadFileAsData (in);
        const int n = (int) (in.getSize() / sizeof (float)); const double fs = juce::String (argv[3]).getDoubleValue();
        proc.setPlayConfigDetails (2, 2, fs, 256); proc.prepareToPlay (fs, 256); proc.tunerActive.store (true);
        apollo::PitchDetector det; const float* src = static_cast<const float*> (in.getData());
        juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; int blocks = 0;
        for (int pos = 0; pos + 256 <= n; pos += 256)
        {
            b.copyFrom (0, 0, src + pos, 256); b.clear (1, 0, 256); proc.processBlock (b, m);
            int s1, n1, s2, n2; const int ready = proc.tunerFifo.getNumReady();
            proc.tunerFifo.prepareToRead (ready, s1, n1, s2, n2);
            if (n1 > 0) det.push (proc.tunerData.data() + s1, n1, proc.getTunerRate());
            if (n2 > 0) det.push (proc.tunerData.data() + s2, n2, proc.getTunerRate());
            proc.tunerFifo.finishedRead (n1 + n2);
            if (++blocks % 12 == 0) std::printf ("%.2f ", det.detect());
            if (blocks == 12 * 6) { float peak = b.getMagnitude (0, 0, 256); std::printf (" [out peak while tuning %.5f] ", peak); }
        }
        std::printf ("\n"); return 0;
    }
    if (argc < 7) return 1;
    juce::MemoryBlock in; juce::File (argv[2]).loadFileAsData (in);
    const int n = (int) (in.getSize() / sizeof (float));
    const double fs = juce::String (argv[4]).getDoubleValue();
    const int block = juce::String (argv[5]).getIntValue();
    proc.setCurrentProgram (juce::String (argv[6]).getIntValue());
    for (int i = 7; i < argc; ++i)
    {
        const auto kv = juce::StringArray::fromTokens (argv[i], "=", "");
        if (auto* prm = proc.apvts.getParameter (kv[0])) prm->setValueNotifyingHost (prm->convertTo0to1 (kv[1].getFloatValue()));
        else { std::fprintf (stderr, "unknown param %s\n", kv[0].toRawUTF8()); return 3; }
    }
    proc.setPlayConfigDetails (2, 2, fs, block);
    proc.prepareToPlay (fs, block);
    settle (proc, block);

    const float* src = static_cast<const float*> (in.getData());
    std::vector<float> out ((size_t) n * 2);
    juce::AudioBuffer<float> b (2, block); juce::MidiBuffer m;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int pos = 0; pos < n; pos += block)
    {
        const int len = juce::jmin (block, n - pos);
        b.setSize (2, len, false, false, true);
        b.copyFrom (0, 0, src + pos, len); b.clear (1, 0, len);
        proc.processBlock (b, m);
        for (int i = 0; i < len; ++i) { out[(size_t) (pos + i) * 2] = b.getSample (0, i); out[(size_t) (pos + i) * 2 + 1] = b.getSample (1, i); }
    }
    const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
    std::printf ("latency %d samples, cpu %.1f%% of realtime\n", proc.getLatencySamples(), 100.0 * ms / (1000.0 * n / fs));
    juce::File o (argv[3]); o.replaceWithData (out.data(), out.size() * sizeof (float));
    return 0;
}
