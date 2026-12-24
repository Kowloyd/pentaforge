#include "Randomizer.h"
#include "ParameterLocks.h"
#include "../Effects/FxInfo.h"
#include "../Engines/OscillatorEngine.h"
#include "../Engines/Wavetable/FactoryTables.h"
#include "../Modulation/ModMatrix.h"
#include "../SampleManager/FactorySamples.h"

namespace penta
{
using namespace juce;

const StringArray& Randomizer::sectionNames()
{
    static const StringArray n { "Oscillators", "Granular", "Resonator", "FM Matrix", "Filters", "Modulation", "Sequencer", "Effects", "Layer" };
    return n;
}

void Randomizer::move (const String& id, float value)
{
    if (locks.contains (id)) return;
    auto* p = sound.state.getParameter (id);
    const float target = p->convertTo0to1 (p->getNormalisableRange().getRange().clipValue (value)), old = p->getValue();
    p->setValueNotifyingHost (old + (target - old) * options.amount);
}
void Randomizer::choose (const String& id, int value)
{
    if (locks.contains (id) || ! chance (options.amount)) return;
    auto* p = sound.state.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (value)));
}
int Randomizer::now (const String& id) const { return roundToInt (sound.state.getRawParameterValue (id)->load()); }

float Randomizer::ratio()
{
    static constexpr float simple[] { 0.5f, 1.0f, 1.0f, 1.0f, 2.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f, 1.5f };
    if (chance (options.harmonicity)) return simple[random.nextInt (12)];
    return std::exp2 (between (-1.0f, 3.3f));
}

void Randomizer::run (int layerIndex, const Options& o)
{
    options = o;
    l = layerIndex;
    locks = ParameterLocks::all (sound.state);
    if (o.section[oscillators]) changeOscillators();
    for (int k = 0; k < kNumOscs; ++k)
    {
        if (o.section[granular]) changeGranular (k);
        if (o.section[resonator]) changeResonator (k);
        if (o.section[fmMatrix]) changeFm (k);
    }
    if (o.section[filters]) changeFilters();
    if (o.section[modulation]) changeModulation();
    if (o.section[sequencer]) changeSequencer();
    if (o.section[effects]) changeEffects();
    if (o.section[layer]) changeLayer();
}

void Randomizer::changeOscillators()
{
    static constexpr int intervals[] { 0, 0, 0, 0, 7, 7, 5, 12, -12, 0 };
    for (int o = 0; o < kNumOscs; ++o)
    {
        const auto id = [&] (int p) { return ids::osc (l, o, p); };
        const bool heard = o == 0 || chance (0.25f + 0.65f * options.complexity);
        const bool textures = options.section[granular];
        int type = random.nextInt (kNumEngines);
        if (type == static_cast<int> (EngineType::granular) && ! textures) type = static_cast<int> (EngineType::wavetable); // it would need a new sample
        choose (id (osc::engine), type);
        move (id (osc::level), heard ? between (o == 0 ? 0.6f : 0.25f, 0.85f) : 0.0f);
        choose (id (osc::wave), o == 0 && chance (0.8f) ? 1 + random.nextInt (3) : random.nextInt (4)); // a sine leaves the filter nothing to work on
        choose (id (osc::octave), o == 0 ? 0 : random.nextInt (3) - 1);
        choose (id (osc::semi), o == 0 ? 0 : chance (options.harmonicity) ? pick (intervals) : random.nextInt (25) - 12);
        move (id (osc::fine), o == 0 ? 0.0f : between (-9.0f, 9.0f, -40.0f, 40.0f));
        move (id (osc::width), between (0.15f, 0.5f));
        move (id (osc::pan), o == 0 ? 0.0f : between (-0.5f, 0.5f));
        move (id (osc::sub), chance (0.3f) ? between (0.1f, 0.6f) : 0.0f);
        move (id (osc::noise), chance (0.2f) ? between (0.02f, 0.15f, 0.05f, 0.5f) : 0.0f);
        choose (id (osc::unison), chance (0.45f) ? 2 + random.nextInt (options.complexity > 0.6f ? 6 : 3) : 1);
        move (id (osc::detune), between (0.05f, 0.35f, 0.05f, 0.9f));
        move (id (osc::spread), between (0.3f, 1.0f));
        move (id (osc::drift), between (0.0f, 0.3f));
        choose (id (osc::shaper), chance (0.25f * (0.5f + options.complexity)) ? 1 + random.nextInt (3) : 0);
        move (id (osc::drive), between (0.1f, 0.5f, 0.1f, 1.0f));
        move (id (osc::position), unit());
        move (id (osc::spectrum), between (0.5f, 1.0f, 0.1f, 1.0f));
        choose (id (osc::warpMode), chance (0.35f) ? 1 + random.nextInt (2) : 0);
        move (id (osc::warpAmount), between (0.05f, 0.5f, 0.0f, 1.0f));
        if (chance (options.amount) && now (id (osc::engine)) == static_cast<int> (EngineType::wavetable))
            sound.tables.set (l, o, FactoryTables::get (random.nextInt (FactoryTables::names().size())));
    }
    for (int k = 0; k < kNumLinks; ++k)
    {
        static constexpr int gentle[] { 1, 2, 3 }, wild[] { 1, 2, 3, 4, 5, 6 };
        choose (ids::link (l, k, false), chance (0.35f * options.complexity) ? (options.experimental ? pick (wild) : pick (gentle)) : 0);
        move (ids::link (l, k, true), between (0.05f, 0.35f, 0.05f, 0.9f));
    }
}

void Randomizer::changeGranular (int o)
{
    const auto id = [&] (int p) { return ids::osc (l, o, p); };
    if (now (id (osc::engine)) != static_cast<int> (EngineType::granular)) return;
    if (sound.samples.get (l, o) == nullptr) sound.samples.set (l, o, FactorySamples::map (random.nextInt (FactorySamples::names().size()))); // a sample of the user's own stays
    choose (id (osc::grMode), 0);
    move (id (osc::grPosition), unit());
    move (id (osc::grSpeed), between (0.1f, 1.0f, 0.0f, 3.0f));
    choose (id (osc::grFreeze), chance (0.25f) ? 1 : 0);
    choose (id (osc::grReverse), chance (0.2f) ? 1 : 0);
    move (id (osc::grSize), between (0.05f, 0.35f, 0.008f, 0.5f));
    move (id (osc::grDensity), between (12.0f, 60.0f, 3.0f, 100.0f));
    move (id (osc::grPosRandom), between (0.0f, 0.3f, 0.0f, 1.0f));
    static constexpr int steps[] { 0, 0, 0, 12, 7, -12 };
    move (id (osc::grPitch), chance (options.harmonicity) ? static_cast<float> (pick (steps)) : between (-12.0f, 12.0f));
    move (id (osc::grPitchRandom), between (0.0f, 0.05f, 0.0f, 0.8f) * (1.3f - options.harmonicity));
    choose (id (osc::grWindow), random.nextInt (3));
    move (id (osc::grScatter), between (0.1f, 0.8f));
    move (id (osc::grSpread), between (0.3f, 1.0f));
}

void Randomizer::changeResonator (int o)
{
    const auto id = [&] (int p) { return ids::osc (l, o, p); };
    if (now (id (osc::engine)) != static_cast<int> (EngineType::resonator)) return;
    choose (id (osc::rsModel), random.nextInt (6));
    choose (id (osc::rsExciter), random.nextInt (5)); // not "input only", which would be silent without a connection
    move (id (osc::rsExcitation), between (0.5f, 0.9f));
    move (id (osc::rsHardness), between (0.2f, 0.9f));
    move (id (osc::rsPosition), between (0.08f, 0.5f));
    move (id (osc::rsDecay), std::exp2 (between (-1.0f, 3.0f, -3.0f, 4.5f)));
    move (id (osc::rsDamping), between (0.05f, 0.6f));
    move (id (osc::rsMaterial), between (0.3f, 1.0f, 0.0f, 1.0f));
    move (id (osc::rsInharmonicity), (1.0f - options.harmonicity) * unit());
    move (id (osc::rsDensity), between (0.2f, 0.8f));
    move (id (osc::rsSpread), between (0.2f, 0.9f));
    move (id (osc::rsFeedback), chance (0.2f) ? between (0.1f, 0.5f) : 0.0f);
}

void Randomizer::changeFm (int o)
{
    const auto id = [&] (int p) { return ids::osc (l, o, p); };
    if (now (id (osc::engine)) != static_cast<int> (EngineType::fmMatrix) || ! chance (options.amount)) return;
    FmPatch p = sound.patches.get (l, o);
    p.useAlgorithm (options.experimental ? random.nextInt (FmPatch::algorithmNames().size()) : random.nextInt (8));
    for (int k = 0; k < kNumOperators; ++k)
    {
        auto& x = p.op[k];
        const bool carrier = x.output > 0.0f;
        x.ratio = carrier && k == 0 ? 1.0f : ratio();
        x.fine = between (-6.0f, 6.0f);
        x.wave = chance (0.75f) ? 0.0f : static_cast<float> (random.nextInt (6));
        x.attack = chance (0.7f) ? 0.001f : between (0.01f, 0.6f);
        x.decay = std::exp2 (between (-3.0f, 2.0f));
        x.sustain = carrier ? between (0.5f, 1.0f) : between (0.0f, 0.8f);
        x.release = between (0.1f, 1.2f);
        x.velocity = carrier ? 0.0f : between (0.0f, 0.7f);
    }
    for (auto& row : p.amount) for (auto& a : row) if (a > 0.0f) a = jlimit (0.0f, 1.0f, a * between (0.5f, 1.1f, 0.4f, 1.8f));
    if (chance (options.complexity)) p.amount[random.nextInt (kNumOperators - 1) + 1][0] = between (0.1f, 0.4f);
    sound.patches.set (l, o, p);
    move (id (osc::fmDepth), between (0.6f, 1.2f, 0.3f, 2.0f));
    move (id (osc::fmFeedback), between (0.3f, 1.0f, 0.0f, 2.0f));
    move (id (osc::fmSpread), between (0.0f, 0.6f));
}

void Randomizer::changeFilters()
{
    static constexpr int first[] { 0, 1, 1, 4, 9, 11, 12, 10, 3 }, more[] { 0, 2, 3, 6, 7, 8, 10, 11 };
    constexpr int off = static_cast<int> (FilterModel::off);
    for (int f = 0; f < kNumFilters; ++f)
    {
        const auto id = [&] (int p) { return ids::filter (l, f, p); };
        choose (id (flt::mode), f == 0 ? pick (first) : chance (0.45f * options.complexity) ? pick (more) : off);
        // About 400 Hz to 10 kHz. The filters after the first one stay in the middle, and those that take the lows away stay low: together they must leave something to hear.
        const int mode = now (id (flt::mode));
        const bool highPass = mode == static_cast<int> (FilterModel::highPass12) || mode == static_cast<int> (FilterModel::highPass24);
        const bool band = mode == static_cast<int> (FilterModel::bandPass12) || mode == static_cast<int> (FilterModel::stateVariable);
        move (id (flt::cutoff), std::exp2 (band ? between (8.5f, 10.7f, 8.0f, 11.2f) : highPass ? between (6.0f, 8.5f, 5.0f, 9.5f) : f == 0 ? between (8.6f, 13.3f, 7.9f, 14.0f) : between (9.0f, 11.5f, 8.5f, 12.0f)));
        move (id (flt::resonance), between (0.0f, 0.45f, 0.0f, 0.95f));
        move (id (flt::keyTrack), between (0.1f, 0.7f));
        move (id (flt::drive), chance (0.35f) ? between (0.1f, 0.5f, 0.1f, 1.0f) : 0.0f);
        move (id (flt::morph), unit());
        move (id (flt::envAmount), chance (0.6f) ? between (0.05f, 0.45f, -0.7f, 0.8f) : 0.0f);
        choose (id (flt::envSource), 1);
        move (id (flt::input), 0.0f);
        const auto engine = static_cast<EngineType> (now (ids::osc (l, 0, osc::engine)));
        move (id (flt::output), f > 0 ? 0.0f : engine == EngineType::granular ? 10.0f : engine == EngineType::resonator ? 5.0f : 0.0f); // these two are the quiet ones
    }
    choose (ids::filterRouting (l), chance (0.6f) ? 0 : random.nextInt (4));
}

void Randomizer::changeModulation()
{
    // The volume envelope decides what kind of sound it is, so its values belong together.
    static constexpr float kinds[4][4] { { 0.003f, 0.5f, 0.0f, 0.4f }, { 0.005f, 0.8f, 0.6f, 0.3f }, { 0.6f, 1.5f, 0.8f, 1.8f }, { 0.05f, 1.0f, 0.7f, 0.8f } };
    const auto first = static_cast<EngineType> (now (ids::osc (l, 0, osc::engine)));
    const auto& kind = kinds[random.nextInt (first == EngineType::resonator ? 2 : 4)]; // a slow attack would miss the strike
    for (int k = 0; k < 4; ++k) move (ids::env (l, 0, k), kind[k] * (k == 2 ? 1.0f : between (0.6f, 1.6f)));
    for (int e = 1; e < kNumEnvelopes; ++e)
    {
        move (ids::env (l, e, env::attack), std::exp2 (between (-9.0f, 0.5f)));
        move (ids::env (l, e, env::decay), std::exp2 (between (-3.0f, 2.0f)));
        move (ids::env (l, e, env::sustain), chance (0.5f) ? 0.0f : between (0.1f, 0.7f));
        move (ids::env (l, e, env::release), std::exp2 (between (-3.0f, 1.5f)));
    }
    for (int i = 0; i < kNumLfos; ++i)
    {
        choose (ids::lfo (l, i, lfo::shape), random.nextInt (options.experimental ? 8 : 3));
        move (ids::lfo (l, i, lfo::rate), std::exp2 (between (-3.5f, 2.5f, -5.0f, 5.0f)));
        choose (ids::lfo (l, i, lfo::retrigger), random.nextInt (2));
        choose (ids::lfo (l, i, lfo::sync), chance (0.3f) ? 3 + random.nextInt (12) : 0);
        move (ids::lfo (l, i, lfo::fade), chance (0.3f) ? between (0.2f, 2.0f) : 0.0f);
    }

    const auto find = [] (const String& name) { return mod::destinationNames().indexOf (name); };
    const int slots = 2 + roundToInt (options.complexity * (options.experimental ? 14.0f : 8.0f));
    static constexpr int sources[] { mod::envelope2, mod::envelope3, mod::lfo1, mod::lfo2, mod::lfo3, mod::velocity, mod::modWheel, mod::random, mod::aftertouch, mod::key };
    for (int s = 0; s < kNumModSlots; ++s)
    {
        const auto id = [&] (int p) { return ids::mod (l, s, p); };
        if (s >= slots) { choose (id (slot::source), 0); choose (id (slot::destination), 0); move (id (slot::amount), 0.0f); continue; }
        const int which = random.nextInt (kNumOscs);
        const String oscillator = "Osc " + String (1 + which) + " ";
        static const StringArray targets { "table position", "warp", "width", "pan", "grain position", "scatter", "strike position", "material", "fm depth", "operator 2 level", "level", "detune", "spectrum" };
        int destination = chance (0.35f) ? find ("Filter 1 cutoff") : find (oscillator + targets[random.nextInt (targets.size())]);
        float amount = between (-0.45f, 0.45f, -0.9f, 0.9f);
        int source = pick (sources);
        if (destination == find ("Osc 1 level")) amount = 0.4f * std::abs (amount); // the main sound stays
        if (s == 0) { source = mod::lfo3; destination = find ("Pitch, all oscillators"); amount = between (0.02f, 0.06f); } // a light vibrato
        if (destination < 0) destination = find ("Filter 1 cutoff");
        if (options.experimental && chance (0.3f)) destination = 1 + random.nextInt (mod::numDestinations() - 1);
        choose (id (slot::source), source);
        choose (id (slot::destination), destination);
        move (id (slot::amount), amount);
        choose (id (slot::on), 1);
    }
}

void Randomizer::changeSequencer()
{
    if (! chance (options.amount)) return;
    auto p = sound.sequences.get (l);
    p.randomise (random, 0.35f + 0.4f * options.complexity, options.experimental ? 0.8f : 0.25f * options.complexity);
    sound.sequences.set (l, p);
    static constexpr int rates[] { 5, 8, 8, 9 }, counts[] { 8, 12, 16, 16, 32 };
    choose (ids::seq (l, seq::rate), pick (rates));
    choose (ids::seq (l, seq::length), pick (counts));
    choose (ids::seq (l, seq::direction), chance (0.7f) ? 0 : random.nextInt (4));
    move (ids::seq (l, seq::swing), chance (0.3f) ? between (0.1f, 0.5f) : 0.0f);
}

void Randomizer::changeEffects()
{
    // One of each kind, in an order that usually works: colour, movement, echo, room
    static constexpr int colour[] { 15, 15, 14, 16, 23, 22 }, movement[] { 11, 11, 12, 13, 17, 20 }, echo[] { 7, 8, 9, 10 }, room[] { 1, 2, 3, 4, 5, 6 }, strange[] { 10, 17, 18, 19, 20, 6 };
    const float likely[kNumFxSlots] { 0.35f, 0.55f, 0.6f, options.experimental ? 0.6f : 0.0f, 0.85f };
    for (int s = 0; s < kNumFxSlots; ++s)
    {
        const auto id = [&] (int p) { return ids::fx (l, s, p); };
        const bool used = chance (likely[s] * (0.5f + 0.7f * options.complexity));
        const int type = ! used ? 0 : s == 0 ? pick (colour) : s == 1 ? pick (movement) : s == 2 ? pick (echo) : s == 3 ? pick (strange) : pick (room);
        if (locks.contains (id (fxp::type)) || ! chance (options.amount)) continue;
        choose (id (fxp::type), type);
        const auto& info = fxInfo (static_cast<FxType> (now (id (fxp::type))));
        choose (id (fxp::stereo), 0);
        move (id (fxp::mix), jlimit (0.0f, 1.0f, info.standardMix * between (0.6f, 1.2f)));
        for (int k = 0; k < kNumFxControls; ++k)
        {
            const auto& c = info.control[k];
            if (c.name == nullptr) continue;
            const float standard = c.positionOf (c.standard), reach = options.experimental ? 0.45f : 0.15f;
            const bool switches = c.unit == FxUnit::onOff || c.unit == FxUnit::decibels; // freezing or loud settings are left to the player
            move (id (fxp::c1 + k), switches ? standard : jlimit (0.0f, 1.0f, standard + between (-reach, reach)));
        }
    }
}

void Randomizer::changeLayer()
{
    move (ids::layer (l, layer::volume), between (-3.0f, 0.0f));
    move (ids::layer (l, layer::pan), between (-0.3f, 0.3f));
    choose (ids::layer (l, layer::octave), random.nextInt (3) - 1);
    move (ids::layer (l, layer::detune), between (-6.0f, 6.0f));
}
}
