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

    if (mode == "spill")       // spill: patch changes keep delay/reverb tails; amp switches are click-free
    {
        const double fs = 48000.0; const int bs = 128;
        proc.setPlayConfigDetails (2, 2, fs, bs); proc.prepareToPlay (fs, bs);
        auto set = [&] (const char* id, float v) { auto* rp = proc.apvts.getParameter (id); rp->setValueNotifyingHost (rp->convertTo0to1 (v)); };
        auto run = [&] (bool patchChange, bool ampSwitch) -> std::pair<double, double>
        {
            proc.setCurrentProgram (0);
            set ("dly_on", 1); set ("dly_fb", 0.7f); set ("dly_mix", 0.8f); set ("dly_time", 300); set ("rev_on", 1); set ("rev_mix", 0.5f); set ("rev_decay", 3.0f);
            settle (proc, bs);
            juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m;
            std::vector<float> out;
            double phase = 0.0;
            for (int blk = 0; blk < (int) (3.0 * fs / bs); ++blk)
            {
                const double t = blk * bs / fs;
                if (blk == (int) (1.0 * fs / bs))
                {
                    if (patchChange) { auto snd = proc.captureSound(); snd.getDynamicObject()->setProperty ("dly_on", 0.0f); snd.getDynamicObject()->setProperty ("rev_on", 0.0f); proc.applySound (snd); }
                    if (ampSwitch) set ("amp_type", 2);
                }
                for (int i = 0; i < bs; ++i)
                {
                    const float x = (t < 0.5 ? 0.3f : (ampSwitch ? 0.3f : 0.0f)) * (float) std::sin (phase); phase += 2.0 * juce::MathConstants<double>::pi * 110.0 / fs;
                    b.setSample (0, i, x); b.setSample (1, i, x);
                }
                proc.processBlock (b, m); proc.handleAsyncUpdate();
                for (int i = 0; i < bs; ++i) out.push_back (b.getSample (0, i));
            }
            double tail = 0.0; for (int i = (int) (1.2 * fs); i < (int) (2.0 * fs); ++i) tail += out[(size_t) i] * out[(size_t) i];
            double jump = 0.0; for (int i = (int) (0.98 * fs); i < (int) (1.1 * fs); ++i) jump = std::max (jump, (double) std::abs (out[(size_t) i] - out[(size_t) i - 1]));
            double ref = 0.0; for (int i = (int) (0.7 * fs); i < (int) (0.9 * fs); ++i) ref = std::max (ref, (double) std::abs (out[(size_t) i] - out[(size_t) i - 1]));
            return { std::sqrt (tail / (0.8 * fs)), ampSwitch ? jump / std::max (1e-9, ref) : 0.0 };
        };
        auto [noChange, j0] = run (false, false);
        auto [withChange, j1] = run (true, false);
        auto [ampTail, jumpRatio] = run (false, true);
        printf ("tail rms 1.2-2.0s: no patch change %.5f, patch change to dry sound %.5f (ratio %.2f)\n", noChange, withChange, withChange / noChange);
        printf ("amp switch: max sample step around switch / steady-state step = %.2f\n", jumpRatio);
        return 0;
    }

    if (mode == "fx")          // fx: shimmer stability, doubler, drive pedals
    {
        const double fs = 48000.0; const int bs = 256;
        proc.setPlayConfigDetails (2, 2, fs, bs); proc.prepareToPlay (fs, bs);
        auto set = [&] (const char* id, float v) { auto* rp = proc.apvts.getParameter (id); rp->setValueNotifyingHost (rp->convertTo0to1 (v)); };
        std::vector<double> tail;
        auto goertzel = [&] (double f) { double s1 = 0, s2 = 0, c = 2 * std::cos (2 * juce::MathConstants<double>::pi * f / fs); for (double x : tail) { const double s0 = x + c * s1 - s2; s2 = s1; s1 = s0; } return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2) / (double) tail.size(); };
        auto run = [&] (double secs, double noteSecs, float amp) -> std::tuple<double, double, double, bool>
        {
            settle (proc, bs);
            juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0, peak = 0, tailRms = 0, corr = 0, eL = 0, eR = 0; long tn = 0; bool bad = false; tail.clear();
            for (int blk = 0; blk < (int) (secs * fs / bs); ++blk)
            {
                for (int i = 0; i < bs; ++i) { const double t = (blk * bs + i) / fs; const float x = t < noteSecs ? amp * (float) std::sin (ph) : 0.0f; ph += 2 * juce::MathConstants<double>::pi * 196.0 / fs; b.setSample (0, i, x); b.setSample (1, i, x); }
                proc.processBlock (b, m);
                for (int i = 0; i < bs; ++i)
                {
                    const double l = b.getSample (0, i), r = b.getSample (1, i), t = (blk * bs + i) / fs;
                    if (! std::isfinite (l) || ! std::isfinite (r)) bad = true;
                    peak = std::max (peak, std::abs (l));
                    if (t > secs - 2.0) { tailRms += l * l; ++tn; tail.push_back (l); }
                    if (t > 0.5 && t < noteSecs) { corr += l * r; eL += l * l; eR += r * r; }
                }
            }
            return { peak, std::sqrt (tailRms / std::max (1L, tn)), corr / std::sqrt (std::max (1e-12, eL * eR)), bad };
        };
        proc.setCurrentProgram (0);
        set ("dly_on", 0); set ("cho_on", 0); set ("rev_on", 1); set ("rev_decay", 8.0f); set ("rev_mix", 1.0f);
        set ("rev_shimmer", 1);
        auto [p1, t1, c1, b1] = run (5.0, 2.0, 0.4f);
        printf ("shimmer, decay 8 s, mix 100%%: peak %.3f, tail rms (3-5 s) %.5f, nan %d, octave/fundamental %.2f, 2 oct/fund %.2f\n", p1, t1, (int) b1, goertzel (392) / goertzel (196), goertzel (784) / goertzel (196));
        auto [p2, t2, c2, b2] = run (40.0, 2.0, 0.4f);
        printf ("  after 40 s: tail rms (38-40 s) %.6f (must die away, not build up)\n", t2);
        set ("rev_shimmer", 0);
        auto [p0, t0, c0, b0] = run (5.0, 2.0, 0.4f);
        printf ("no shimmer, same settings:     peak %.3f, tail rms (3-5 s) %.5f, octave/fundamental %.2f, 2 oct/fund %.2f\n", p0, t0, goertzel (392) / goertzel (196), goertzel (784) / goertzel (196));
        proc.setCurrentProgram (0); set ("rev_on", 0); set ("dly_on", 0);
        auto [pa, ta, ca, ba] = run (3.0, 3.0, 0.3f);
        set ("dbl_on", 1);
        auto [pb2, tb, cb, bb] = run (3.0, 3.0, 0.3f);
        printf ("doubler: L/R correlation off %.3f -> on %.3f (lower = wider), nan %d\n", ca, cb, (int) bb);
        return 0;
    }

    if (mode == "song")        // song: internal clock, section timing, loop, queue, MIDI clock + SPP + program change
    {
        const double fs = 48000.0; const int bs = 64;
        proc.setPlayConfigDetails (2, 2, fs, bs); proc.prepareToPlay (fs, bs);
        for (auto& f : apollo::SongLibrary::dir().findChildFiles (juce::File::findFiles, false, "*.json")) f.deleteFile();
        proc.songs.refresh();
        auto set = [&] (const char* id, float v) { auto* rp = proc.apvts.getParameter (id); rp->setValueNotifyingHost (rp->convertTo0to1 (v)); };
        apollo::Song song; song.name = "Test Song"; song.bpm = 120.0; song.beatsPerBar = 4;
        const char* names[3] { "Verse", "Chorus", "Vamp" };
        const int bars[3] { 2, 1, 1 };
        for (int i = 0; i < 3; ++i)
        {
            proc.setCurrentProgram (0); set ("rect_gain", 0.1f + 0.3f * (float) i);
            apollo::Section s; s.name = names[i]; s.bars = bars[i]; s.sound = proc.captureSound(); song.sections.push_back (s);
        }
        proc.songs.save (song);
        proc.loadSong (0);
        juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer none;
        auto gainNow = [&] { return proc.apvts.getRawParameterValue ("rect_gain")->load(); };
        auto runFor = [&] (double sec, juce::MidiBuffer* midiFn (int)) -> void {};
        (void) runFor;
        double t = 0.0; int lastSec = proc.getSection();
        auto step = [&] (juce::MidiBuffer& m)
        {
            b.clear(); proc.processBlock (b, m); proc.handleAsyncUpdate(); t += bs / fs;
            if (proc.getSection() != lastSec) { printf ("  t=%.3fs  pos=%.3f beats  -> %s (gain %.2f)\n", t, proc.posBeats.load(), proc.currentSong()->sections[(size_t) proc.getSection()].name.toRawUTF8(), gainNow()); lastSec = proc.getSection(); }
        };
        printf ("internal clock 120 bpm, Verse 2 bars, Chorus 1, Vamp 1 (expect changes ~4.0s and ~6.0s, minus 25 ms):\n");
        proc.play();
        while (t < 9.0 && (proc.playing.load() || t < 0.1)) step (none);
        printf ("  stopped at end: playing=%d pos=%.2f\n", (int) proc.playing.load(), proc.posBeats.load());

        printf ("loop Chorus for 3 s:\n");
        proc.jumpToSection (1, false); proc.setLoop (true); proc.play(); t = 0.0;
        while (t < 3.0) step (none);
        printf ("  after 3 s: section=%s pos=%.2f\n", proc.currentSong()->sections[(size_t) proc.getSection()].name.toRawUTF8(), proc.posBeats.load());
        printf ("queue Verse while looping, release loop:\n");
        proc.jumpToSection (0, true); t = 0.0;
        while (t < 2.5) step (none);
        proc.setLoop (false); proc.stop();

        printf ("MIDI: Start + clock at 100 bpm, then SPP to beat 8, then Program Change 2:\n");
        t = 0.0; proc.jumpToSection (0, false);
        const double tickEvery = 60.0 / 100.0 / 24.0; double nextTick = 0.0; bool started = false;
        while (t < 6.0)
        {
            juce::MidiBuffer m;
            if (! started) { m.addEvent (juce::MidiMessage::midiStart(), 0); started = true; }
            for (int i = 0; i < bs; ++i) { const double ts = t + i / fs; if (ts >= nextTick) { m.addEvent (juce::MidiMessage::midiClock(), i); nextTick += tickEvery; } }
            if (std::abs (t - 3.0) < bs / fs * 0.5) m.addEvent (juce::MidiMessage::songPositionPointer (32), 0);
            step (m);
        }
        printf ("  ext clock active=%d pos=%.2f\n", (int) proc.extClockActive.load(), proc.posBeats.load());
        { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::midiStop(), 0); m.addEvent (juce::MidiMessage::programChange (1, 2), 1); step (m); }
        printf ("  after PC 2: section=%s playing=%d\n", proc.currentSong()->sections[(size_t) proc.getSection()].name.toRawUTF8(), (int) proc.playing.load());
        return 0;
    }

    if (mode == "tuner2")      // tuner through the remote API (what the iPad uses)
    {
        const double fs = 48000.0; const int bs = 256; int st = 0;
        proc.setPlayConfigDetails (2, 2, fs, bs); proc.prepareToPlay (fs, bs);
        auto* o = new juce::DynamicObject(); o->setProperty ("on", true); proc.remoteRequest ("POST", "/api/tuner", juce::var (o), st);
        juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; double ph = 0;
        for (int k = 0; k < 400; ++k) { for (int i = 0; i < bs; ++i) { const float x = 0.2f * (float) std::sin (ph); ph += 2 * juce::MathConstants<double>::pi * 82.41 / fs; b.setSample (0, i, x); b.setSample (1, i, x); }
            proc.processBlock (b, m); if (k % 6 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (34); }
        const auto state = proc.remoteRequest ("GET", "/api/state", {}, st);
        float peak = 0; for (int i = 0; i < bs; ++i) peak = std::max (peak, std::abs (b.getSample (0, i)));
        printf ("tuner on=%d reads %.2f Hz for low E (82.41), output peak while tuning %.5f\n", (int) (bool) state.getProperty ("tuner", false), (double) state.getProperty ("tunerHz", 0.0), peak);
        auto* o2 = new juce::DynamicObject(); o2->setProperty ("on", false); proc.remoteRequest ("POST", "/api/tuner", juce::var (o2), st);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
        printf ("after closing: on=%d hz=%.1f\n", (int) proc.tunerActive.load(), proc.tunerEngine.hz.load());
        return 0;
    }

    if (mode == "serve")       // serve <seconds>: runs the iPad remote with a message loop
    {
        proc.setPlayConfigDetails (2, 2, 48000.0, 256); proc.prepareToPlay (48000.0, 256);
        printf ("remote on port %d\n", proc.getRemotePort()); fflush (stdout);
        const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) (juce::String (argv[2]).getIntValue() * 1000);
        juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m;
        while (juce::Time::getMillisecondCounter() < until)
        { b.clear(); proc.processBlock (b, m); juce::MessageManager::getInstance()->runDispatchLoopUntil (5); }
        return 0;
    }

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
        if (! proc.songs.songs.empty()) { proc.setPlayConfigDetails (2, 2, 48000.0, 256); proc.prepareToPlay (48000.0, 256); proc.loadSong (0); proc.jumpToSection (3, false); proc.setLoop (true); proc.play(); juce::AudioBuffer<float> sb (2, 256); juce::MidiBuffer sm; for (int k = 0; k < 400; ++k) { sb.clear(); proc.processBlock (sb, sm); } proc.handleAsyncUpdate(); e->showPage (0); shot ("song"); }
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
