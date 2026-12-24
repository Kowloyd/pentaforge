#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace penta
{
/** Parameters that RANDOM must leave alone. The list is saved with the project. */
struct ParameterLocks
{
    using State = juce::AudioProcessorValueTreeState;
    static constexpr const char* kProperty = "randomLocks";

    static juce::StringArray all (State& s)
    {
        auto list = juce::StringArray::fromTokens (s.state.getProperty (kProperty).toString(), " ", "");
        list.removeEmptyStrings();
        return list;
    }
    static bool isLocked (State& s, const juce::String& id) { return all (s).contains (id); }
    static void set (State& s, const juce::String& id, bool locked)
    {
        auto list = all (s);
        list.removeString (id);
        if (locked) list.add (id);
        s.state.setProperty (kProperty, list.joinIntoString (" "), nullptr);
    }
    static void clear (State& s) { s.state.removeProperty (kProperty, nullptr); }
};
}
