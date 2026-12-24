#pragma once
#include <functional>
#include <juce_data_structures/juce_data_structures.h>

namespace penta
{
struct PresetInfo
{
    juce::String name, category;
    juce::StringArray tags;
    juce::File file;     // of the user's own presets
    int factory = -1;    // number of a factory preset, or -1
    bool favourite = false;

    bool isFactory() const noexcept { return factory >= 0; }
    /** Tells presets apart, also after a restart. */
    juce::String key() const { return isFactory() ? "factory:" + name : file.getFileName(); }
};

/** Factory presets and the user's own, which are files in one folder. Never call from the audio
    thread. Functions that can fail return a text about it, empty on success. */
class PresetManager
{
public:
    explicit PresetManager (juce::String stateType);
    static juce::File folder();
    static constexpr const char* kExtension = ".pentapreset";

    /** Reads the user's folder again. */
    void scan();
    const std::vector<PresetInfo>& all() const noexcept { return presets; }
    /** Changes whenever the list does. */
    int getRevision() const noexcept { return revision; }

    juce::ValueTree read (const PresetInfo&, juce::StringArray& problems) const;
    juce::String save (const juce::String& name, const juce::String& category, const juce::StringArray& tags, const juce::ValueTree& sound, bool replace);
    juce::String rename (const PresetInfo&, const juce::String& newName);
    juce::String remove (const PresetInfo&); // into the system's bin
    juce::String import (const juce::File&);
    juce::String exportTo (const PresetInfo&, const juce::File&) const;
    bool exists (const juce::String& name) const { return fileFor (name).existsAsFile(); }
    void setFavourite (const PresetInfo&, bool);

    /** Every word has to occur in the name, the category or a tag. Empty category: all; "*": favourites; "+": the user's own. */
    std::vector<int> find (const juce::String& words, const juce::String& category) const;
    int indexOf (const juce::String& key) const;

private:
    static juce::File fileFor (const juce::String& name);
    static juce::File favouritesFile();
    static bool readHeader (const juce::File&, PresetInfo&);
    juce::String write (const juce::File&, const PresetInfo&, const juce::ValueTree& sound) const;
    const juce::String type;
    std::vector<PresetInfo> presets;
    juce::StringArray favourites;
    int revision = 0;
};
}
