#include "ModMatrix.h"

namespace penta::mod
{
using juce::String;
namespace
{
struct Destination { const char* name; int item; float scale; bool curved; };

constexpr int kAllPitch = -1, kNone = -2;

// Saved projects store positions in this list: only ever append.
constexpr Destination kPerOsc[] {
    { "Pitch", fr::pitch, 24.0f, true }, { "Width", fr::width, 0.5f, false }, { "Level", fr::level, 1.0f, false },
    { "Pan", fr::pan, 1.0f, false }, { "Sub", fr::sub, 1.0f, false }, { "Noise", fr::noise, 1.0f, false },
    { "Detune", fr::detune, 1.0f, false }, { "Spread", fr::spread, 1.0f, false },
    { "Drift", fr::drift, 1.0f, false }, { "Drive", fr::drive, 1.0f, false } };
constexpr Destination kPerOscPhase3[] {
    { "Table position", fr::position, 1.0f, false }, { "Spectrum", fr::spectrum, 1.0f, false }, { "Warp", fr::warp, 1.0f, false } };
constexpr Destination kPerOscPhase4[] {
    { "Grain position", fr::grPosition, 1.0f, false }, { "Stretch speed", fr::grSpeed, 2.0f, false }, { "Grain size", fr::grSize, 4.0f, false },
    { "Grain density", fr::grDensity, 4.0f, false }, { "Position random", fr::grPosRandom, 1.0f, false }, { "Grain pitch", fr::grPitch, 24.0f, true },
    { "Pitch random", fr::grPitchRandom, 1.0f, false }, { "Scatter", fr::grScatter, 1.0f, false }, { "Grain spread", fr::grSpread, 1.0f, false },
    { "Grain shape", fr::grShape, 1.0f, false } };
constexpr Destination kPerOscPhase5[] {
    { "Excitation", fr::rsExcitation, 1.0f, false }, { "Hardness", fr::rsHardness, 1.0f, false }, { "Strike position", fr::rsPosition, 1.0f, false },
    { "Resonance", fr::rsResonance, 1.0f, false }, { "Decay", fr::rsDecay, 5.0f, false }, { "Damping", fr::rsDamping, 1.0f, false },
    { "Material", fr::rsMaterial, 1.0f, false }, { "Inharmonicity", fr::rsInharmonicity, 1.0f, false }, { "Modal density", fr::rsDensity, 1.0f, false },
    { "Resonance spread", fr::rsSpread, 1.0f, false }, { "Resonator feedback", fr::rsFeedback, 1.0f, false } };
constexpr Destination kPerOscPhase6[] {
    { "FM depth", fr::fmDepth, 2.0f, false }, { "FM feedback", fr::fmFeedback, 2.0f, false }, { "FM envelope time", fr::fmTime, 3.3f, false }, { "FM spread", fr::fmSpread, 1.0f, false },
    { "Operator 1 level", fr::fmLevel1, 1.0f, false }, { "Operator 2 level", fr::fmLevel2, 1.0f, false }, { "Operator 3 level", fr::fmLevel3, 1.0f, false },
    { "Operator 4 level", fr::fmLevel4, 1.0f, false }, { "Operator 5 level", fr::fmLevel5, 1.0f, false }, { "Operator 6 level", fr::fmLevel6, 1.0f, false } };
static_assert (std::size (kPerOsc) + std::size (kPerOscPhase3) + std::size (kPerOscPhase4) + std::size (kPerOscPhase5) + std::size (kPerOscPhase6) == fr::oscItems);

struct Table
{
    juce::StringArray names;
    std::vector<Destination> items;

    void add (const String& name, Destination d) { names.add (name); items.push_back (d); }

    Table()
    {
        add ("None", { "", kNone, 0.0f, false });
        add ("Pitch, all oscillators", { "", kAllPitch, 24.0f, true });
        add ("Filter 1 cutoff", { "", fr::filter (0, fr::cutoff), 6.0f, false });
        add ("Filter 1 resonance", { "", fr::filter (0, fr::resonance), 1.0f, false });
        add ("Layer volume", { "", fr::volume, 1.0f, false });
        add ("Layer pan", { "", fr::layerPan, 1.0f, false });
        for (int k = 0; k < kNumLinks; ++k)
            add ("Link " + String (kLinks[k].from + 1) + " > " + String (kLinks[k].to + 1), { "", fr::link + k, 1.0f, false });
        const auto addPerOsc = [this] (const auto& list)
        {
            for (int o = 0; o < kNumOscs; ++o)
                for (auto d : list)
                {
                    const auto name = "Osc " + String (o + 1) + " " + String (d.name).toLowerCase();
                    d.item = fr::oscItem (o, d.item);
                    add (name, d);
                }
        };
        addPerOsc (kPerOsc);
        addPerOsc (kPerOscPhase3);
        addPerOsc (kPerOscPhase4);
        addPerOsc (kPerOscPhase5);
        addPerOsc (kPerOscPhase6);
        const auto addFilter = [this] (int f, const char* name, int item, float scale) { add ("Filter " + String (f + 1) + " " + name, { "", fr::filter (f, item), scale, false }); };
        for (int f = 0; f < kNumFilters; ++f)
        {
            if (f > 0) { addFilter (f, "cutoff", fr::cutoff, 6.0f); addFilter (f, "resonance", fr::resonance, 1.0f); }
            addFilter (f, "drive", fr::filterDrive, 1.0f);
            addFilter (f, "morph", fr::morph, 1.0f);
            addFilter (f, "envelope amount", fr::envAmount, 1.0f);
            addFilter (f, "input gain", fr::input, 24.0f);
            addFilter (f, "output gain", fr::output, 24.0f);
        }
        for (int i = 0; i < kNumLfos; ++i) add ("LFO " + String (i + 1) + " rate", { "", fr::lfoRate + i, 4.0f, false });
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            add ("FX " + String (s + 1) + " mix", { "", fr::fx (s, fr::fxMix), 1.0f, false });
            for (int k = 0; k < kNumFxControls; ++k) add ("FX " + String (s + 1) + " control " + String (k + 1), { "", fr::fx (s, fr::fxControl1 + k), 1.0f, false });
        }
    }
};
const Table& table() { static const Table t; return t; }

void clampFrame (Frame& f) noexcept
{
    const auto unit = [&f] (int i) { f[(size_t) i] = juce::jlimit (0.0f, 1.0f, f[(size_t) i]); };
    const auto side = [&f] (int i) { f[(size_t) i] = juce::jlimit (-1.0f, 1.0f, f[(size_t) i]); };
    for (int o = 0; o < kNumOscs; ++o)
    {
        auto& width = f[(size_t) fr::oscItem (o, fr::width)];
        width = juce::jlimit (0.05f, 0.95f, width);
        side (fr::oscItem (o, fr::pan));
        for (int i : { fr::level, fr::sub, fr::noise, fr::detune, fr::spread, fr::drift, fr::drive, fr::position, fr::spectrum, fr::warp,
                       fr::grPosition, fr::grPosRandom, fr::grPitchRandom, fr::grScatter, fr::grSpread, fr::grShape,
                       fr::rsExcitation, fr::rsHardness, fr::rsPosition, fr::rsResonance, fr::rsDamping, fr::rsMaterial, fr::rsInharmonicity,
                       fr::rsDensity, fr::rsSpread, fr::rsFeedback, fr::fmSpread,
                       fr::fmLevel1, fr::fmLevel2, fr::fmLevel3, fr::fmLevel4, fr::fmLevel5, fr::fmLevel6 }) unit (fr::oscItem (o, i));
        const auto limit = [&f, o] (int i, float low, float high) { auto& x = f[(size_t) fr::oscItem (o, i)]; x = juce::jlimit (low, high, x); };
        limit (fr::grSpeed, 0.0f, 4.0f);
        limit (fr::grSize, -7.7f, -1.0f);   // 5 ms to 0.5 s
        limit (fr::grDensity, 0.0f, 6.65f); // 1 to 100 per second
        limit (fr::grPitch, -48.0f, 48.0f);
        limit (fr::rsDecay, -4.4f, 5.0f);   // 0.05 to 32 s
        limit (fr::fmDepth, 0.0f, 2.0f);
        limit (fr::fmFeedback, 0.0f, 2.0f);
        limit (fr::fmTime, -3.4f, 3.4f);    // a tenth to ten times
    }
    for (int k = 0; k < kNumLinks; ++k) unit (fr::link + k);
    for (int k = 0; k < kNumFxSlots * fr::fxItems; ++k) unit (fr::effects + k);
    side (fr::layerPan);
    for (int k = 0; k < kNumFilters; ++k)
    {
        auto& c = f[(size_t) fr::filter (k, fr::cutoff)];
        c = juce::jlimit (4.0f, 14.4f, c);
        for (int i : { fr::resonance, fr::filterDrive, fr::morph }) unit (fr::filter (k, i));
        side (fr::filter (k, fr::envAmount));
        for (int i : { fr::input, fr::output }) { auto& x = f[(size_t) fr::filter (k, i)]; x = juce::jlimit (-48.0f, 24.0f, x); }
    }
    for (int i = 0; i < kNumLfos; ++i) { auto& x = f[(size_t) (fr::lfoRate + i)]; x = juce::jlimit (-6.0f, 6.0f, x); }
    f[fr::volume] = juce::jlimit (0.0f, 2.0f, f[fr::volume]);
}
}

const juce::StringArray& sourceNames()
{
    static const juce::StringArray names { "None", "Envelope 2", "LFO 1", "Velocity", "Key", "Mod wheel", "Aftertouch", "Pitch bend", "Random per note",
                                           "Envelope 1", "Envelope 3", "Envelope 4", "Envelope 5", "Envelope 6", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "Audio level",
                                           "MPE pressure", "MPE slide", "MPE pitch", "Expression", "Sequencer 1", "Sequencer 2", "Sequencer 3", "Sequencer 4" };
    jassert (names.size() == sourceCount);
    return names;
}
const juce::StringArray& destinationNames() { return table().names; }
int numDestinations() { return table().names.size(); }

bool isDrive (int d, int f) noexcept { return table().items[static_cast<size_t> (d)].item == fr::filter (f, fr::filterDrive); }

String sourceGroup (int i)
{
    const auto& n = sourceNames()[i];
    return n.startsWith ("Envelope") ? "Envelopes" : n.startsWith ("LFO") ? "LFOs" : n.startsWith ("MPE") ? "MPE" : n.startsWith ("Sequencer") ? "Sequencer lanes" : String();
}
String destinationGroup (int i)
{
    const auto& n = destinationNames()[i];
    if (n.startsWith ("Osc ")) // the engines have many, so they get a menu of their own
    {
        const int item = table().items[static_cast<size_t> (i)].item % fr::oscItems;
        return n.substring (0, 5) + (item < fr::position ? "" : item < fr::grPosition ? " wavetable" : item < fr::rsExcitation ? " granular" : item < fr::fmDepth ? " resonator" : " FM matrix");
    }
    return n.startsWith ("Filter ") ? n.substring (0, 8) : n.startsWith ("LFO") ? "LFO rates" : n.startsWith ("FX ") ? n.substring (0, 4) : n.startsWith ("Link") ? "Routing" : String();
}

void ActiveSlots::find (const LayerValues& v) noexcept
{
    count = 0;
    for (auto& x : envelope) x = false;
    for (auto& x : lfo) x = false;
    for (int s = 0; s < kNumModSlots; ++s)
    {
        const auto* m = v.mod[s];
        if (! (m[slot::source] > 0.5f && m[slot::destination] > 0.5f && m[slot::on] > 0.5f && ! juce::exactlyEqual (m[slot::amount], 0.0f))) continue;
        index[count++] = s;
        const int source = static_cast<int> (m[slot::source]);
        for (int e = 0; e < kNumEnvelopes; ++e) envelope[e] = envelope[e] || source == kEnvelopeSource[e];
        for (int i = 0; i < kNumLfos; ++i) lfo[i] = lfo[i] || source == kLfoSource[i];
    }
    bool amounts = false; // slots may also raise a filter's envelope amount from zero
    for (int k = 0; k < count; ++k)
        for (int f = 0; f < kNumFilters; ++f) amounts = amounts || table().items[static_cast<size_t> (v.mod[index[k]][slot::destination])].item == fr::filter (f, fr::envAmount);
    for (int f = 0; f < kNumFilters; ++f)
        if (amounts || ! juce::exactlyEqual (v.filter[f][flt::envAmount], 0.0f)) envelope[static_cast<int> (v.filter[f][flt::envSource])] = true;
}

float shape (float x, int source, Polarity polarity, float curve) noexcept
{
    if (polarity == Polarity::unipolar && isBipolar (source)) x = 0.5f * (x + 1.0f);
    if (polarity == Polarity::bipolar && ! isBipolar (source)) x = 2.0f * x - 1.0f;
    if (! juce::exactlyEqual (curve, 0.0f)) x = std::copysign (std::pow (std::abs (x), std::exp2 (2.0f * curve)), x);
    return x;
}

void apply (const LayerValues& v, const ActiveSlots& active, const Sources& sources, float* lag, float elapsed, Frame& f) noexcept
{
    const auto& items = table().items;
    for (int k = 0; k < active.count; ++k)
    {
        const int s = active.index[k];
        const auto* m = v.mod[s];
        const int source = static_cast<int> (m[slot::source]);
        const auto& d = items[static_cast<size_t> (m[slot::destination])];
        const float amount = m[slot::amount];
        const float wanted = shape (sources[static_cast<size_t> (source)], source, static_cast<Polarity> (static_cast<int> (m[slot::polarity])), m[slot::curve]);
        lag[s] = elapsed < 0.0f || m[slot::lag] <= 0.0f ? wanted : lag[s] + (wanted - lag[s]) * (1.0f - std::exp (-elapsed / m[slot::lag]));

        // Pitch amounts are curved: fine control near the centre, two octaves at the end.
        float value = lag[s] * d.scale * (d.curved ? amount * std::abs (amount) : amount);
        for (int i = 0; i < kNumFilters; ++i)
            if (d.item == fr::filter (i, fr::cutoff)) value *= f[(size_t) fr::filter (i, fr::modAmount)];
        if (d.item == kAllPitch)
            for (int o = 0; o < kNumOscs; ++o) f[(size_t) fr::oscItem (o, fr::pitch)] += value;
        else
            f[(size_t) d.item] += value;
    }
    if (active.count > 0) clampFrame (f);
}
}
