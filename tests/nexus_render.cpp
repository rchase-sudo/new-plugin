// Apollo Nexus offline tests.
//   NexusRender dsp            every block: stability, level, CPU
//   NexusRender spill          preset changes keep tails
//   NexusRender shots <dir>    UI screenshots
//   NexusRender serve <sec>    iPad remote with a message loop
#include "../Source/nexus/NexusProcessor.h"
#include "../Source/nexus/NexusEditor.h"

using namespace nexus;

static void pump (NexusProcessor& p, int bs, int blocks)
{
    juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m;
    for (int i = 0; i < blocks; ++i) { b.clear(); p.processBlock (b, m); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) return 1;
    const juce::String mode (argv[1]);

    if (mode == "dsp")
    {
        const double fs = 48000.0; const int bs = 256;
        printf ("%-14s %8s %8s %8s %s\n", "model", "peak", "rms", "x RT", "");
        for (auto& m : catalog())
        {
            auto b = createBlock (m.id);
            b->prepareBlock (fs, bs);
            std::vector<float> L (bs), R (bs);
            double ph = 0, peak = 0, rms = 0; long cnt = 0; bool bad = false;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const int blocks = (int) (4.0 * fs / bs);
            for (int k = 0; k < blocks; ++k)
            {
                for (int i = 0; i < bs; ++i)
                {
                    const double t = (k * bs + i) / fs;
                    const float x = t < 2.5 ? 0.3f * (float) std::sin (ph) * (float) std::exp (-1.5 * std::fmod (t, 0.5)) : 0.0f;
                    ph += 2 * juce::MathConstants<double>::pi * 110.0 / fs; L[(size_t) i] = R[(size_t) i] = x;
                }
                b->run (L.data(), R.data(), bs);
                for (int i = 0; i < bs; ++i)
                {
                    if (! std::isfinite (L[(size_t) i]) || ! std::isfinite (R[(size_t) i])) bad = true;
                    peak = std::max (peak, (double) std::abs (L[(size_t) i]));
                    if (k * bs < 2.5 * fs) { rms += L[(size_t) i] * L[(size_t) i]; ++cnt; }
                }
            }
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            printf ("%-14s %8.3f %8.4f %8.0f %s\n", m.id.toRawUTF8(), peak, std::sqrt (rms / cnt), 4000.0 / ms, bad ? "NaN!" : (peak > 4.0 ? "HOT" : ""));
        }
        // amp + cab level match
        printf ("\namp -> cab output level (dBFS rms), same input:\n");
        for (auto* amp : { "riot", "cathedral", "soloist", "ember" })
        {
            Chain c; c.grid[0][0] = createBlock (amp); c.grid[0][1] = createBlock ("cab"); c.prepare (fs, bs);
            std::vector<float> L (bs), R (bs); double ph = 0, rms = 0; long n = 0;
            for (int k = 0; k < (int) (2.0 * fs / bs); ++k)
            {
                for (int i = 0; i < bs; ++i) { L[(size_t) i] = R[(size_t) i] = 0.25f * (float) std::sin (ph); ph += 2 * juce::MathConstants<double>::pi * 110.0 / fs; }
                c.process (L.data(), R.data(), bs);
                if (k > 40) for (int i = 0; i < bs; ++i) { rms += L[(size_t) i] * L[(size_t) i]; ++n; }
            }
            printf ("  %-10s %6.1f dB\n", amp, juce::Decibels::gainToDecibels (std::sqrt (rms / n)));
        }
        return 0;
    }

    NexusProcessor proc;
    if (mode == "spill")
    {
        const double fs = 48000.0; const int bs = 256;
        proc.setPlayConfigDetails (2, 2, fs, bs); proc.prepareToPlay (fs, bs);
        proc.loadChain (juce::JSON::parse (R"({"routing":"series","rows":[{"slots":[{"model":"delay","on":true,"params":{"time":300,"fb":0.7,"mix":0.8}},{"model":"hall","on":true,"params":{"mix":0.5,"decay":3}},null,null,null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})"));
        juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0, tail = 0; long n = 0;
        for (int k = 0; k < (int) (3.0 * fs / bs); ++k)
        {
            const double t = k * bs / fs;
            if (k == (int) (1.0 * fs / bs)) proc.loadChain (juce::JSON::parse (R"({"routing":"series","rows":[{"slots":[{"model":"volume","on":true,"params":{}},null,null,null,null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})"));
            for (int i = 0; i < bs; ++i) { const float x = t < 0.5 ? 0.3f * (float) std::sin (ph) : 0.0f; ph += 2 * juce::MathConstants<double>::pi * 196.0 / fs; b.setSample (0, i, x); b.setSample (1, i, x); }
            proc.processBlock (b, m);
            if (t > 1.2 && t < 2.0) for (int i = 0; i < bs; ++i) { tail += b.getSample (0, i) * b.getSample (0, i); ++n; }
        }
        printf ("tail rms after switching to a dry rig: %.5f (should be well above 0)\n", std::sqrt (tail / n));
        return 0;
    }

    if (mode == "serve")
    {
        proc.setPlayConfigDetails (2, 2, 48000.0, 256); proc.prepareToPlay (48000.0, 256);
        printf ("remote on port %d\n", proc.getRemotePort()); fflush (stdout);
        const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) (juce::String (argv[2]).getIntValue() * 1000);
        while (juce::Time::getMillisecondCounter() < until) { pump (proc, 256, 1); juce::MessageManager::getInstance()->runDispatchLoopUntil (5); }
        return 0;
    }

    if (mode == "shots")
    {
        const juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
        dir.createDirectory();
        proc.setPlayConfigDetails (2, 2, 48000.0, 256); proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<NexusEditor> ed (dynamic_cast<NexusEditor*> (proc.createEditor()));
        ed->setSize (1280, 760);
        auto shot = [&] (const char* name)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png; auto f = dir.getChildFile (juce::String (name) + ".png"); f.deleteFile();
            juce::FileOutputStream os (f); png.writeImageToStream (img, os);
        };
        shot ("rig");
        ed->select (0, 2); shot ("amp");
        ed->select (0, 3); shot ("cab");
        ed->select (-1, -1); ed->showPicker (0, 6); shot ("picker");
        ed->showPresets (false);
        ed->showPresets (true); shot ("presets");
        ed->showPresets (false);
        proc.loadPreset (proc.presets.find ("Dual Amp Blend")); pump (proc, 256, 4); shot ("parallel");
        proc.loadPreset (proc.presets.find ("Shimmer Swell")); ed->select (0, 4); shot ("reverb");
        ed->showTuner (true); shot ("tuner");
        ed->showTuner (false);
        return 0;
    }
    return 1;
}
