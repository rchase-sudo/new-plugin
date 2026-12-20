#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

class ApolloAudioProcessor;

/** Factory + user presets (Documents/Apollo Trinity Presets/*.apollo) and favourites.
    Owned by the processor so the editor and the iPad remote share one list. Message thread only. */
class PresetManager
{
public:
    struct Entry { juce::String name; bool factory = false; int index = -1; juce::File file; juce::String key() const { return (factory ? "F:" : "U:") + name; } };

    explicit PresetManager (ApolloAudioProcessor& p) : proc (p) { loadFavourites(); refresh(); }
    /** Index of an entry by display name or plain name, -1 if none. */
    int find (const juce::String& n) const { for (int i = 0; i < (int) entries.size(); ++i) if (entries[(size_t) i].name == n) return i; return -1; }

    static juce::File dir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Apollo Trinity Presets");
        d.createDirectory(); return d;
    }
    void refresh();
    bool load (int i);
    int save (const juce::String& rawName);
    bool remove (int i)
    {
        if (! juce::isPositiveAndBelow (i, (int) entries.size()) || entries[(size_t) i].factory) return false;
        favourites.removeString (entries[(size_t) i].key()); saveFavourites();
        const bool ok = entries[(size_t) i].file.moveToTrash() || entries[(size_t) i].file.deleteFile();
        if (current == i) current = -1;
        refresh(); return ok;
    }
    bool rename (int i, const juce::String& rawName)
    {
        const auto name = juce::File::createLegalFileName (rawName.trim());
        if (name.isEmpty() || ! juce::isPositiveAndBelow (i, (int) entries.size()) || entries[(size_t) i].factory) return false;
        const auto target = dir().getChildFile (name + ".apollo");
        if (target.exists()) return false;
        const bool wasFav = isFavourite (i);
        if (! entries[(size_t) i].file.moveFileTo (target)) return false;
        if (wasFav) { favourites.removeString (entries[(size_t) i].key()); favourites.add ("U:" + name); saveFavourites(); }
        const bool wasCurrent = current == i;
        refresh();
        if (wasCurrent) for (int k = 0; k < (int) entries.size(); ++k) if (! entries[(size_t) k].factory && entries[(size_t) k].name == name) current = k;
        return true;
    }
    bool isFavourite (int i) const { return juce::isPositiveAndBelow (i, (int) entries.size()) && favourites.contains (entries[(size_t) i].key()); }
    void toggleFavourite (int i)
    {
        if (! juce::isPositiveAndBelow (i, (int) entries.size())) return;
        const auto k = entries[(size_t) i].key();
        if (favourites.contains (k)) favourites.removeString (k); else favourites.add (k);
        saveFavourites();
    }
    juce::String displayName() const
    {
        if (! juce::isPositiveAndBelow (current, (int) entries.size())) return "Untitled";
        const auto& e = entries[(size_t) current];
        return e.factory ? juce::String (e.index + 1).paddedLeft ('0', 2) + " - " + e.name : e.name;
    }
    std::vector<Entry> entries; int current = -1;
private:
    juce::File favFile() const { return dir().getChildFile ("favourites.txt"); }
    void loadFavourites() { favourites.clear(); favourites.addLines (favFile().loadFileAsString()); favourites.removeEmptyStrings(); }
    void saveFavourites() { favFile().replaceWithText (favourites.joinIntoString ("\n")); }
    ApolloAudioProcessor& proc; juce::StringArray favourites;
};

