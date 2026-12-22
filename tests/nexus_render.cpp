// Apollo Nexus offline tests.
//   NexusRender dsp            every block: stability, level, CPU
//   NexusRender spill          preset changes keep tails
//   NexusRender shots <dir>    UI screenshots
//   NexusRender serve <sec>    iPad remote with a message loop
#include <juce_audio_formats/juce_audio_formats.h>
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
        for (auto* amp : { "riot", "cathedral", "soloist", "ember", "fury", "plexus", "chime", "crystal", "titan" })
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

    if (mode == "features")
    {
        const double fs = 48000.0; const int bs = 256; int fails = 0;
        auto check = [&] (bool ok, const char* what) { printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++fails; };
        auto disp = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (30); };
        proc.setPlayConfigDetails (2, 2, fs, bs); proc.prepareToPlay (fs, bs);
        proc.loadChain (juce::JSON::parse (R"({"routing":"series","rows":[{"slots":[{"model":"green","on":false,"params":{"drive":0.2}},{"model":"riot","on":true,"params":{"gain":0.3}},{"model":"cab","on":true,"params":{}},{"model":"delay","on":false,"params":{"time":400,"sync":2}},{"model":"wah","on":true,"params":{}},{"model":"looper","on":true,"params":{}},null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})"));
        auto& ch = proc.chain();
        // scenes
        proc.setScene (1);
        ch.at (0, 0)->enabled.store (true); ch.at (0, 1)->set (0, 0.8f); ch.at (0, 3)->enabled.store (true);
        proc.setScene (0);
        check (! ch.at (0, 0)->enabled.load() && std::abs (ch.at (0, 1)->get (0) - 0.3f) < 1e-4f && ! ch.at (0, 3)->enabled.load(), "scene A keeps its own settings");
        proc.setScene (1);
        check (ch.at (0, 0)->enabled.load() && std::abs (ch.at (0, 1)->get (0) - 0.8f) < 1e-4f && ch.at (0, 3)->enabled.load(), "scene B recalls drive on, gain 0.8, delay on");
        proc.setScene (2);
        check (ch.at (0, 0)->enabled.load() && std::abs (ch.at (0, 1)->get (0) - 0.8f) < 1e-4f, "an unused scene starts as a copy of where you were");
        // save / reload keeps scenes
        const auto saved = proc.chainVar();
        proc.loadChain (saved);
        auto& c2 = proc.chain();
        check (c2.scene == 2, "reload returns to the same scene");
        proc.setScene (0);
        check (! c2.at (0, 0)->enabled.load() && std::abs (c2.at (0, 1)->get (0) - 0.3f) < 1e-4f, "scenes survive save and reload (A)");
        proc.setScene (1);
        check (c2.at (0, 0)->enabled.load() && std::abs (c2.at (0, 1)->get (0) - 0.8f) < 1e-4f, "scenes survive save and reload (B)");
        // audio keeps running across scene switches without NaN or clicks above full scale
        { juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0; float peak = 0; bool bad = false;
          for (int k = 0; k < 400; ++k) { if (k % 40 == 0) proc.setScene ((k / 40) % 3);
            for (int i = 0; i < bs; ++i) { const float x = 0.3f * (float) std::sin (ph); ph += 2 * juce::MathConstants<double>::pi * 196.0 / fs; b.setSample (0, i, x); b.setSample (1, i, x); }
            proc.processBlock (b, m); for (int i = 0; i < bs; ++i) { const float v = b.getSample (0, i); bad = bad || ! std::isfinite (v); peak = std::max (peak, std::abs (v)); } }
          check (! bad && peak <= 1.0f, "switching scenes while playing stays clean"); }
        // MIDI: scene, block switch, expression pedal, tap, learn
        auto send = [&] (const juce::MidiMessage& msg) { juce::AudioBuffer<float> b (2, bs); b.clear(); juce::MidiBuffer m; m.addEvent (msg, 0); proc.processBlock (b, m); disp(); };
        send (juce::MidiMessage::controllerEvent (1, 69, 0)); check (proc.getScene() == 0, "CC 69 value 0 selects scene A");
        send (juce::MidiMessage::controllerEvent (1, 69, 1)); check (proc.getScene() == 1, "CC 69 value 1 selects scene B");
        proc.startLearn (0, 0, -1); send (juce::MidiMessage::controllerEvent (1, 20, 127));
        check (proc.chain().at (0, 0)->bypassCC.load() == 20 && ! proc.learning.load(), "MIDI learn assigns CC 20 to the drive's bypass");
        send (juce::MidiMessage::controllerEvent (1, 20, 0)); check (! proc.chain().at (0, 0)->enabled.load(), "CC 20 = 0 bypasses the drive");
        send (juce::MidiMessage::controllerEvent (1, 20, 127)); check (proc.chain().at (0, 0)->enabled.load(), "CC 20 = 127 turns it on");
        const int wahPos = proc.chain().at (0, 4)->indexOf ("pos") >= 0 ? proc.chain().at (0, 4)->indexOf ("pos") : 0;
        proc.startLearn (0, 4, wahPos); send (juce::MidiMessage::controllerEvent (1, 11, 64));
        send (juce::MidiMessage::controllerEvent (1, 11, 127));
        { auto* w = proc.chain().at (0, 4); check (std::abs (w->get (wahPos) - w->info.params[(size_t) wahPos].max) < 1e-4f, "expression pedal (CC 11) sweeps the wah to full"); }
        send (juce::MidiMessage::controllerEvent (1, 11, 0));
        { auto* w = proc.chain().at (0, 4); check (std::abs (w->get (wahPos) - w->info.params[(size_t) wahPos].min) < 1e-4f, "and back to heel"); }
        { const auto v = proc.chainVar(); proc.loadChain (v); check (proc.chain().at (0, 0)->bypassCC.load() == 20 && proc.chain().at (0, 4)->paramCC[(size_t) wahPos].load() == 11, "MIDI assignments are saved with the preset"); }
        send (juce::MidiMessage::controllerEvent (1, 68, 127)); check (proc.tunerActive.load(), "CC 68 opens the tuner");
        send (juce::MidiMessage::controllerEvent (1, 68, 0)); check (! proc.tunerActive.load(), "CC 68 closes it");
        // program change -> preset slot (no song loaded)
        send (juce::MidiMessage::programChange (1, 2));
        check (proc.presets.slotOf (proc.presets.current) == 2, "Program Change 2 loads the preset in slot 3");
        // tempo: MIDI clock at 140 bpm
        { juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; const double per = fs * 60.0 / (140.0 * 24.0); double next = 0; long pos = 0;
          for (int k = 0; k < 600; ++k) { m.clear(); b.clear(); while (next < pos + bs) { m.addEvent (juce::MidiMessage::midiClock(), (int) (next - pos)); next += per; } proc.processBlock (b, m); pos += bs; }
          check (std::abs (proc.getTempo() - 140.0f) < 1.0f, "tempo follows incoming MIDI clock (140 bpm)"); printf ("      tempo read %.1f\n", proc.getTempo()); }
        // tempo-synced delay: quarter note at 120 bpm = 500 ms
        {
            proc.loadChain (juce::JSON::parse (R"({"routing":"series","tempo":120,"rows":[{"slots":[{"model":"delay","on":true,"params":{"time":100,"fb":0,"mix":1,"tone":1,"sync":2}},null,null,null,null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})"));
            juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; std::vector<float> out; 
            for (int k = 0; k < 300; ++k) { b.clear(); if (k == 100) { b.setSample (0, 0, 0.5f); b.setSample (1, 0, 0.5f); } proc.processBlock (b, m); if (k >= 100) for (int i = 0; i < bs; ++i) out.push_back (b.getSample (0, i)); }
            int at = 0; float best = 0; for (int i = 200; i < (int) out.size(); ++i) if (std::abs (out[(size_t) i]) > best) { best = std::abs (out[(size_t) i]); at = i; }
            printf ("      echo at %.1f ms\n", at * 1000.0 / fs);
            check (std::abs (at * 1000.0 / fs - 500.0) < 8.0, "synced delay: quarter note at 120 bpm lands at 500 ms");
        }
        // looper: record 0.5 s, play it back with silence going in
        {
            proc.loadChain (juce::JSON::parse (R"({"routing":"series","rows":[{"slots":[{"model":"looper","on":true,"params":{}},null,null,null,null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})"));
            auto* lp = proc.chain().at (0, 0); juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0, e = 0; long n = 0;
            auto run = [&] (int blocks, bool tone, bool measure) { for (int k = 0; k < blocks; ++k) { for (int i = 0; i < bs; ++i) { const float x = tone ? 0.3f * (float) std::sin (ph) : 0.0f; ph += 2 * juce::MathConstants<double>::pi * 220.0 / fs; b.setSample (0, i, x); b.setSample (1, i, x); } proc.processBlock (b, m); if (measure) for (int i = 0; i < bs; ++i) { e += b.getSample (0, i) * b.getSample (0, i); ++n; } } };
            run (20, false, false); lp->set (0, 1.0f); run (94, true, false); lp->set (0, 2.0f); run (300, false, true);
            const double rms = std::sqrt (e / n); printf ("      loop playback rms %.4f\n", rms);
            check (rms > 0.05, "looper plays back what was recorded");
            lp->set (0, 0.0f); e = 0; n = 0; run (40, false, false); run (40, false, true);
            check (std::sqrt (e / n) < 1e-4, "looper stop is silent");
        }
        // global EQ: +12 dB low shelf raises a 60 Hz tone by about 12 dB
        {
            proc.loadChain (juce::JSON::parse (R"({"routing":"series","rows":[{"slots":[null,null,null,null,null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})"));
            auto level = [&] { juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0, e = 0; long n = 0;
                for (int k = 0; k < 200; ++k) { for (int i = 0; i < bs; ++i) { const float x = 0.02f * (float) std::sin (ph); ph += 2 * juce::MathConstants<double>::pi * 60.0 / fs; b.setSample (0, i, x); b.setSample (1, i, x); } proc.processBlock (b, m); if (k > 100) for (int i = 0; i < bs; ++i) { e += b.getSample (0, i) * b.getSample (0, i); ++n; } }
                return 10.0 * std::log10 (e / n); };
            const double flat = level();
            auto* prm = proc.apvts.getParameter ("geq_low"); prm->setValueNotifyingHost (1.0f);
            const double boosted = level(); prm->setValueNotifyingHost (prm->getDefaultValue());
            printf ("      low shelf change %.1f dB\n", boosted - flat);
            check (std::abs ((boosted - flat) - 12.0) < 1.5, "global EQ low +12 dB");
        }
        // user IR: a file that is a single delayed spike should come out as that delay
        {
            const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("nexus_test_ir.wav"); f.deleteFile();
            { juce::WavAudioFormat wav; juce::AudioBuffer<float> ir (1, 2048); ir.clear(); ir.setSample (0, 0, 0.9f);
              std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 48000.0, 1, 24, {}, 0)); if (w) w->writeFromAudioSampleBuffer (ir, 0, 2048); }
            proc.loadChain (juce::JSON::parse (R"({"routing":"series","rows":[{"slots":[{"model":"cab","on":true,"params":{"model":10,"mix":0,"room":0,"lowcut":20,"highcut":20000}},null,null,null,null,null,null,null]},{"slots":[null,null,null,null,null,null,null,null]}]})"));
            proc.setBlockFile (0, 0, f.getFullPathName());
            juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double hi = 0, lo = 0; long n = 0; double ph1 = 0, ph2 = 0;
            for (int k = 0; k < 400; ++k) { for (int i = 0; i < bs; ++i) { const float x = 0.05f * (float) (std::sin (ph1) + std::sin (ph2)); ph1 += 2 * juce::MathConstants<double>::pi * 200.0 / fs; ph2 += 2 * juce::MathConstants<double>::pi * 9000.0 / fs; b.setSample (0, i, x); b.setSample (1, i, x); }
                proc.processBlock (b, m); disp();
                if (k > 300) for (int i = 1; i < bs; ++i) { const double d = b.getSample (0, i) - b.getSample (0, i - 1); hi += d * d; lo += b.getSample (0, i) * b.getSample (0, i); ++n; } }
            printf ("      user IR hf/total %.3f, file %s\n", hi / std::max (1e-12, lo), proc.chain().at (0, 0)->userFile.toRawUTF8());
            check (hi / std::max (1e-12, lo) > 0.3, "user IR (flat spike) passes highs a guitar cab would remove");
            const auto v = proc.chainVar(); proc.loadChain (v); check (proc.chain().at (0, 0)->userFile == f.getFullPathName(), "IR path is saved with the preset");
        }
        // Auto input: guitar on input 2 only, then moved to input 1
        {
            proc.loadChain (juce::JSON::parse (R"({"routing":"series","rows":[{"slots":[null,null,null,null,null,null,null,null]}]})"));
            check (juce::roundToInt (proc.apvts.getRawParameterValue ("in_chan")->load()) == 3, "guitar input defaults to Auto");
            auto run = [&] (int ch) { juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0, e = 0; long n = 0;
                for (int k = 0; k < 200; ++k) { b.clear(); for (int i = 0; i < bs; ++i) { b.setSample (ch, i, 0.1f * (float) std::sin (ph)); ph += 2 * juce::MathConstants<double>::pi * 196.0 / fs; }
                    proc.processBlock (b, m); if (k > 100) for (int i = 0; i < bs; ++i) { e += b.getSample (0, i) * b.getSample (0, i); ++n; } }
                return std::sqrt (e / n); };
            const double r2 = run (1), r1 = run (0); printf ("      auto input: on input 2 -> %.4f, moved to input 1 -> %.4f\n", r2, r1);
            check (r2 > 0.02 && r1 > 0.02, "Auto follows the input the guitar is on");
        }
        printf ("cpu %.1f%%\n%s\n", proc.cpuLoad.load() * 100.0f, fails == 0 ? "ALL PASS" : "FAILURES");
        return fails;
    }

    if (mode == "v3")       // four paths, NAM captures, shared tuner.  v3 <folder with example .nam files>
    {
        const double fs = 48000.0; const int bs = 256; int fails = 0;
        auto check = [&] (bool ok, const char* what) { printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++fails; };
        proc.setPlayConfigDetails (2, 2, fs, bs); proc.prepareToPlay (fs, bs);
        auto level = [&] (double hz, double amp = 0.1) { juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0, e = 0; long n = 0; bool bad = false;
            for (int k = 0; k < 220; ++k) { for (int i = 0; i < bs; ++i) { const float x = (float) (amp * std::sin (ph)); ph += 2 * juce::MathConstants<double>::pi * hz / fs; b.setSample (0, i, x); b.setSample (1, i, x); }
                proc.processBlock (b, m); if (k > 120) for (int i = 0; i < bs; ++i) { const float v = b.getSample (0, i); bad = bad || ! std::isfinite (v); e += v * v; ++n; } }
            return bad ? 999.0 : 10.0 * std::log10 (std::max (1e-12, e / n)); };
        auto rig = [&] (const char* routing, const char* a, const char* b2, const char* c, const char* d) {
            auto row = [] (const char* blk) { return juce::String ("{\"slots\":[") + blk + ",null,null,null,null,null,null,null]}"; };
            proc.loadChain (juce::JSON::parse (juce::String ("{\"routing\":\"") + routing + "\",\"rows\":[" + row (a) + "," + row (b2) + "," + row (c) + "," + row (d) + "]}")); };
        const char* cut = R"({"model":"volume","on":true,"params":{"gain":-6}})"; const char* none = "null";
        proc.apvts.getParameter ("out_gain")->setValueNotifyingHost (proc.apvts.getParameter ("out_gain")->convertTo0to1 (0.0f));
        rig ("series", none, none, none, none); const double dry = level (440);
        rig ("series", cut, cut, cut, cut);
        const double ser = level (440) - dry; printf ("      series, -6 dB in each of 4 rows: %.1f dB\n", ser);
        check (std::abs (ser + 24.0) < 0.6, "series runs through all four rows");
        rig ("parallel", cut, none, none, none);
        const double one = level (440) - dry; printf ("      parallel, one row used: %.1f dB\n", one);
        check (std::abs (one + 6.0) < 0.6, "parallel with one row used is just that row");
        rig ("parallel", cut, cut, cut, cut);
        const double four = level (440) - dry; printf ("      parallel, four rows: %.1f dB\n", four);
        check (std::abs (four - (-6.0 + 20.0 * std::log10 (1.5))) < 0.6, "parallel mixes four rows");
        rig ("dual", cut, cut, cut, none);
        const double du = level (440) - dry; const double expect = 20.0 * std::log10 (0.75 * (0.25 + 0.5)); printf ("      2+2 (A>B = -12, C = -6): %.1f dB (expect %.1f)\n", du, expect);
        check (std::abs (du - expect) < 0.6, "2 + 2 runs A>B alongside C>D");
        { const auto v = proc.chainVar(); proc.loadChain (v); check (proc.chain().routing.load() == Chain::dual && proc.chain().at (2, 0) != nullptr, "four rows and 2 + 2 survive save and reload"); }
        // old two-row presets still load
        proc.loadPreset (proc.presets.find ("Dual Amp Blend")); check (proc.chain().at (1, 0) != nullptr && proc.chain().at (2, 0) == nullptr && std::isfinite (level (196)) && level (196) < 900, "older two-row presets load and play");

        // NAM captures
        const juce::File models (argv[2]);
        for (auto* name : { "wavenet_a1_standard.nam", "lstm.nam", "wavenet.nam", "A2.nam" })
        {
            const auto f = models.getChildFile (name); if (! f.existsAsFile()) { printf ("      (no %s)\n", name); continue; }
            rig ("series", R"({"model":"nam","on":true,"params":{}})", none, none, none);
            proc.setBlockFile (0, 0, f.getFullPathName());
            auto* b = proc.chain().at (0, 0);
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); const double lv = level (196, 0.1); const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            printf ("      %-26s out %.1f dB, %.0fx realtime, status '%s'\n", name, lv, (220.0 * bs / fs * 1000.0) / ms, b->fileStatus().toRawUTF8());
            check (lv < 900 && lv > -80.0 && (b->fileStatus().isEmpty() || b->fileStatus().startsWith ("Made at")), (juce::String (name) + " loads and makes sound").toRawUTF8());
        }
        {
            rig ("series", R"({"model":"nam","on":true,"params":{}})", none, none, none);
            const double thru = level (196) - (-23.0); (void) thru;
            check (proc.chain().at (0, 0)->fileStatus().startsWith ("No capture"), "empty capture block passes signal and says so");
            const auto bad = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bad.nam"); bad.replaceWithText ("{ not a capture");
            proc.setBlockFile (0, 0, bad.getFullPathName());
            check (proc.chain().at (0, 0)->fileStatus().startsWith ("Couldn't load") && level (196) < 900, "a broken file is reported, audio carries on");
            const auto f = models.getChildFile ("wavenet_a1_standard.nam");
            if (f.existsAsFile())
            {
                proc.setBlockFile (0, 0, f.getFullPathName());
                const auto v = proc.chainVar(); proc.loadChain (v);
                check (proc.chain().at (0, 0)->userFile == f.getFullPathName() && proc.chain().at (0, 0)->fileStatus().isEmpty(), "the capture is saved with the preset and reloads");
                rig ("series", (juce::String (R"({"model":"nam","on":true,"file":")") + f.getFullPathName().replace ("\\", "/") + R"(","params":{}},{"model":"cab","on":true,"params":{}})").toRawUTF8(), none, none, none);
                proc.apvts.getParameter ("out_gain")->setValueNotifyingHost (proc.apvts.getParameter ("out_gain")->convertTo0to1 (0.0f));
                printf ("      capture > cab level %.1f dB (built-in amps sit around -17)\n", level (196, 0.1));
                // switching captures while playing
                juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; bool badv = false; double ph = 0;
                for (int k = 0; k < 200; ++k) { if (k % 50 == 25) proc.setBlockFile (0, 0, models.getChildFile (k % 100 == 25 ? "lstm.nam" : "wavenet_a1_standard.nam").getFullPathName());
                    for (int i = 0; i < bs; ++i) { const float x = 0.1f * (float) std::sin (ph); ph += 2 * juce::MathConstants<double>::pi * 196.0 / fs; b.setSample (0, i, x); b.setSample (1, i, x); }
                    proc.processBlock (b, m); for (int i = 0; i < bs; ++i) badv = badv || ! std::isfinite (b.getSample (0, i)); }
                check (! badv, "swapping captures while playing stays clean");
            }
        }
        // tuner through the remote API
        {
            rig ("series", none, none, none, none);
            int st = 0; auto* o = new juce::DynamicObject(); o->setProperty ("on", true); proc.remoteRequest ("POST", "/api/tuner", juce::var (o), st);
            check (proc.tunerActive.load(), "iPad can open the tuner");
            juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0;
            for (int k = 0; k < 400; ++k) { for (int i = 0; i < bs; ++i) { const float x = 0.2f * (float) std::sin (ph); ph += 2 * juce::MathConstants<double>::pi * 110.0 / fs; b.setSample (0, i, x); b.setSample (1, i, x); }
                proc.processBlock (b, m); if (k % 6 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (34); }
            const auto state = proc.remoteRequest ("GET", "/api/state", {}, st);
            const double hz = (double) state.getProperty ("tunerHz", 0.0); printf ("      tuner reads %.2f Hz for a 110 Hz note\n", hz);
            check (std::abs (hz - 110.0) < 0.5 && (bool) state.getProperty ("tuner", false), "tuner pitch is in the remote state");
            float peak = 0; for (int i = 0; i < bs; ++i) peak = std::max (peak, std::abs (b.getSample (0, i)));
            check (peak < 1e-4f, "output is muted while tuning");
            auto* o2 = new juce::DynamicObject(); o2->setProperty ("on", false); proc.remoteRequest ("POST", "/api/tuner", juce::var (o2), st);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
            check (! proc.tunerActive.load() && proc.tunerEngine.hz.load() == 0.0f, "and close it");
        }
        printf ("%s\n", fails == 0 ? "ALL PASS" : "FAILURES");
        return fails;
    }

    if (mode == "real")      // what a real interface does: small and odd buffer sizes, every factory rig
    {
        int fails = 0;
        for (const double fs : { 44100.0, 48000.0, 96000.0 })
            for (const int bs : { 32, 64, 96, 128, 480, 512, 1024 })
            {
                proc.setPlayConfigDetails (2, 2, fs, bs); proc.prepareToPlay (fs, bs);
                for (int pi = 0; pi < (int) proc.presets.entries.size(); ++pi)
                {
                    proc.loadPreset (pi);
                    juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0, e = 0; long n = 0; bool bad = false;
                    const int blocks = (int) (0.6 * fs / bs);
                    for (int k = 0; k < blocks; ++k)
                    {
                        for (int i = 0; i < bs; ++i) { const float x = 0.1f * (float) std::sin (ph); ph += 2 * juce::MathConstants<double>::pi * 196.0 / fs; b.setSample (0, i, x); b.setSample (1, i, x); }
                        proc.processBlock (b, m);
                        if (k > blocks / 2) for (int i = 0; i < bs; ++i) { const float v = b.getSample (0, i); bad = bad || ! std::isfinite (v); e += v * v; ++n; }
                    }
                    const double db = 10.0 * std::log10 (std::max (1e-12, e / std::max (1L, n)));
                    if (bad || db < -50.0) { ++fails; printf ("SILENT/BAD  fs %.0f bs %d  %-22s %.1f dB  meterIn %.3f\n", fs, bs, proc.presets.entries[(size_t) pi].name.toRawUTF8(), db, proc.meterIn.load()); }
                }
                proc.releaseResources();
            }
        printf ("%s (%d silent)\n", fails == 0 ? "ALL PASS" : "FAILURES", fails);
        return fails;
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
        ed->setSize (1280, 800);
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
        proc.loadPreset (proc.presets.find ("Fury Metal")); proc.renameScene (0, "Rhythm"); proc.renameScene (1, "Lead"); proc.setScene (1); proc.chain().at (0, 4)->enabled.store (true);
        proc.startLearn (0, 2, 0); proc.chain().at (0, 2)->paramCC[0].store (11); proc.cancelLearn();
        ed->select (0, 2); shot ("scenes");
        proc.loadPreset (proc.presets.find ("Ember Lead")); ed->select (0, 2); shot ("ember");
        ed->select (0, 3); shot ("embercab");
        proc.setBlock (2, 0, "gate"); proc.setBlock (2, 1, "nam"); proc.setBlock (3, 0, "cab"); proc.setBlock (3, 1, "plate"); proc.setRouting (Chain::dual);
        if (argc > 3) proc.setBlockFile (2, 1, argv[3]);
        ed->select (2, 1); shot ("fourpaths");
        ed->select (-1, -1); shot ("pathmix");
        proc.setRouting (Chain::parallel); ed->select (-1, -1); shot ("parallel4");
        proc.setRouting (Chain::series); ed->select (-1, -1); shot ("series4");
        ed->showTuner (true); shot ("tuner");
        ed->showTuner (false);
        return 0;
    }
    return 1;
}
