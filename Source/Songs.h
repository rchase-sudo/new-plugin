#pragma once
#include "Product.h"
#include <juce_audio_processors/juce_audio_processors.h>

/*  Songs: a song is a list of sections (Intro, Verse, Pre, Chorus, Vamp ...), as many as you like.
    Each section has a length in bars and a full sound snapshot. While the song plays, the sound
    changes at every section boundary. Stored as one JSON file per song in Documents/Apollo Trinity Songs,
    with setlist.json holding the running order. Message thread only, except SongTimeline (copied to audio). */


namespace apollo
{
struct Section
{
    juce::String name { "Section" };
    int bars = 8;
    double bpm = 0.0;            // 0 = song tempo
    int beatsPerBar = 0;         // 0 = song meter
    juce::String colour { "#c9a24a" };
    juce::var sound;             // { paramId: value } snapshot; void = keep the current sound

    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", name); o->setProperty ("bars", bars); o->setProperty ("bpm", bpm);
        o->setProperty ("beatsPerBar", beatsPerBar); o->setProperty ("colour", colour); o->setProperty ("sound", sound);
        return juce::var (o);
    }
    static Section fromVar (const juce::var& v)
    {
        Section s;
        if (! v.isObject()) return s;
        s.name = v.getProperty ("name", "Section").toString();
        s.bars = juce::jlimit (1, 999, (int) v.getProperty ("bars", 8));
        s.bpm = juce::jlimit (0.0, 400.0, (double) v.getProperty ("bpm", 0.0));
        s.beatsPerBar = juce::jlimit (0, 16, (int) v.getProperty ("beatsPerBar", 0));
        s.colour = v.getProperty ("colour", "#c9a24a").toString();
        s.sound = v.getProperty ("sound", juce::var());
        return s;
    }
};

struct Song
{
    juce::String name { "New Song" };
    double bpm = 120.0;
    int beatsPerBar = 4;
    std::vector<Section> sections;

    double sectionBpm (int i) const { const auto& s = sections[(size_t) i]; return s.bpm > 0.0 ? s.bpm : bpm; }
    int sectionMeter (int i) const { const auto& s = sections[(size_t) i]; return s.beatsPerBar > 0 ? s.beatsPerBar : beatsPerBar; }

    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", name); o->setProperty ("bpm", bpm); o->setProperty ("beatsPerBar", beatsPerBar);
        juce::Array<juce::var> secs; for (auto& s : sections) secs.add (s.toVar());
        o->setProperty ("sections", secs);
        return juce::var (o);
    }
    static Song fromVar (const juce::var& v)
    {
        Song s;
        if (! v.isObject()) return s;
        s.name = v.getProperty ("name", "New Song").toString().trim();
        if (s.name.isEmpty()) s.name = "New Song";
        s.bpm = juce::jlimit (20.0, 400.0, (double) v.getProperty ("bpm", 120.0));
        s.beatsPerBar = juce::jlimit (1, 16, (int) v.getProperty ("beatsPerBar", 4));
        if (auto* arr = v.getProperty ("sections", juce::var()).getArray())
            for (auto& x : *arr) s.sections.push_back (Section::fromVar (x));
        return s;
    }
};

/** What the audio thread needs to run a song: section boundaries in beats and their tempos. */
struct SongTimeline
{
    static constexpr int kMax = 128;
    int count = 0;
    double start[kMax + 1] {};   // beat at which each section starts; start[count] = song end
    double bpm[kMax] {};

    void build (const Song& s)
    {
        count = juce::jmin (kMax, (int) s.sections.size());
        double b = 0.0;
        for (int i = 0; i < count; ++i)
        {
            start[i] = b; bpm[i] = s.sectionBpm (i);
            b += (double) s.sections[(size_t) i].bars * (double) s.sectionMeter (i);
        }
        start[count] = b;
    }
    int sectionAt (double beat) const noexcept
    {
        if (count == 0) return -1;
        if (beat < 0.0) return 0;
        for (int i = 0; i < count; ++i) if (beat < start[i + 1]) return i;
        return count - 1;
    }
    double length() const noexcept { return start[count]; }
};

class SongLibrary
{
public:
    SongLibrary() { refresh(); }

    static juce::File dir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (APOLLO_SONGS_FOLDER);
        d.createDirectory(); return d;
    }
    static juce::File fileFor (const juce::String& name) { return dir().getChildFile (juce::File::createLegalFileName (name) + ".json"); }

    /** Reloads every song; running order comes from setlist.json, then any songs not in it, alphabetically. */
    void refresh()
    {
        songs.clear();
        auto files = dir().findChildFiles (juce::File::findFiles, false, "*.json");
        files.sort();
        std::vector<Song> loaded;
        for (auto& f : files)
            if (f.getFileName() != "setlist.json")
            {
                auto v = juce::JSON::parse (f);
                if (v.isObject()) loaded.push_back (Song::fromVar (v));
            }
        juce::StringArray order;
        const auto orderVar = juce::JSON::parse (dir().getChildFile ("setlist.json"));
        if (auto* arr = orderVar.getArray())
            for (auto& x : *arr) order.add (x.toString());
        for (auto& n : order)
            for (auto it = loaded.begin(); it != loaded.end(); ++it)
                if (it->name == n) { songs.push_back (*it); loaded.erase (it); break; }
        for (auto& s : loaded) songs.push_back (s);
    }

    int indexOf (const juce::String& name) const { for (int i = 0; i < (int) songs.size(); ++i) if (songs[(size_t) i].name == name) return i; return -1; }

    /** Saves (creating or replacing). If the song was renamed, pass the old name so its file is removed. */
    bool save (const Song& s, const juce::String& previousName = {})
    {
        if (previousName.isNotEmpty() && previousName != s.name) fileFor (previousName).deleteFile();
        const bool ok = fileFor (s.name).replaceWithText (juce::JSON::toString (s.toVar()));
        const int existing = indexOf (previousName.isNotEmpty() ? previousName : s.name);
        if (existing >= 0) songs[(size_t) existing] = s; else songs.push_back (s);
        saveOrder();
        return ok;
    }
    bool remove (const juce::String& name)
    {
        const int i = indexOf (name); if (i < 0) return false;
        fileFor (name).deleteFile();
        songs.erase (songs.begin() + i); saveOrder();
        return true;
    }
    void setOrder (const juce::StringArray& names)
    {
        std::vector<Song> sorted;
        for (auto& n : names) { const int i = indexOf (n); if (i >= 0) sorted.push_back (songs[(size_t) i]); }
        for (auto& s : songs) if (! names.contains (s.name)) sorted.push_back (s);
        songs = sorted; saveOrder();
    }

    std::vector<Song> songs;

private:
    void saveOrder()
    {
        juce::Array<juce::var> names; for (auto& s : songs) names.add (s.name);
        dir().getChildFile ("setlist.json").replaceWithText (juce::JSON::toString (names));
    }
};
} // namespace apollo
