#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"

namespace penta
{
namespace ids
{
inline juce::String layerPrefix (int l)            { return l == 0 ? "a_" : "b_"; }
inline juce::String osc (int l, int o, int p)      { return layerPrefix (l) + "osc" + juce::String (o + 1) + "_" + osc::names[p]; }
inline juce::String filter (int l, int p)          { return layerPrefix (l) + "flt1_" + flt::names[p]; }
inline juce::String ampEnv (int l, int p)          { return layerPrefix (l) + "env1_" + env::names[p]; }
inline juce::String velocity (int l)               { return layerPrefix (l) + "env1_velocity"; }
inline juce::String modEnv (int l, int p)          { return layerPrefix (l) + "env2_" + env::names[p]; }
inline juce::String lfo (int l, int p)             { return layerPrefix (l) + "lfo1_" + lfo::names[p]; }
inline juce::String link (int l, int k, bool amount)
{
    return layerPrefix (l) + "link" + juce::String (kLinks[k].from + 1) + juce::String (kLinks[k].to + 1) + (amount ? "_amount" : "_mode");
}
enum class Slot { source, destination, amount };
inline juce::String mod (int l, int slot, Slot part)
{
    return layerPrefix (l) + "mod" + juce::String (slot + 1) + (part == Slot::source ? "_source" : part == Slot::destination ? "_dest" : "_amount");
}
inline juce::String layer (int l, int p)           { return layerPrefix (l) + "layer_" + layer::names[p]; }
inline juce::String global (int p)                 { return juce::String ("g_") + global::names[p]; }
}

/** Builds the automatable parameter set and gives the audio thread lock-free reads. */
class ParameterManager
{
public:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    explicit ParameterManager (juce::AudioProcessorValueTreeState&);
    void read (ParameterValues&) const noexcept;

private:
    struct Entry { const std::atomic<float>* source; size_t offset; }; // offset in floats
    std::vector<Entry> entries;
};
}
