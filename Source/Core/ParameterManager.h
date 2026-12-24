#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"

namespace penta
{
namespace ids
{
inline juce::String layerPrefix (int l)            { return l == 0 ? "a_" : "b_"; }
inline juce::String osc (int l, int o, int p)      { return layerPrefix (l) + "osc" + juce::String (o + 1) + "_" + osc::names[p]; }
inline juce::String filter (int l, int f, int p)   { return layerPrefix (l) + "flt" + juce::String (f + 1) + "_" + flt::names[p]; }
inline juce::String filterRouting (int l)          { return layerPrefix (l) + "flt_routing"; }
inline juce::String env (int l, int e, int p)      { return layerPrefix (l) + "env" + juce::String (e + 1) + "_" + env::names[p]; }
inline juce::String lfo (int l, int i, int p)      { return layerPrefix (l) + "lfo" + juce::String (i + 1) + "_" + lfo::names[p]; }
inline juce::String link (int l, int k, bool amount)
{
    return layerPrefix (l) + "link" + juce::String (kLinks[k].from + 1) + juce::String (kLinks[k].to + 1) + (amount ? "_amount" : "_mode");
}
inline juce::String mod (int l, int s, int part)   { return layerPrefix (l) + "mod" + juce::String (s + 1) + "_" + slot::names[part]; }
inline juce::String arp (int l, int p)             { return layerPrefix (l) + "arp_" + arp::names[p]; }
inline juce::String seq (int l, int p)             { return layerPrefix (l) + "seq_" + seq::names[p]; }
inline juce::String clock (int l, int p)           { return layerPrefix (l) + "clock_" + clk::names[p]; }
inline juce::String layer (int l, int p)           { return layerPrefix (l) + "layer_" + layer::names[p]; }
/** rack: 0 and 1 are the layers, 2 is the master chain. */
inline juce::String fx (int rack, int slot, int p)  { return (rack == 2 ? juce::String ("m_") : layerPrefix (rack)) + "fx" + juce::String (slot + 1) + "_" + fxp::names[p]; }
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
