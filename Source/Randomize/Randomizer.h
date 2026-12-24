#pragma once
#include "../Core/ParameterManager.h"
#include "../Engines/FmMatrix/FmPatch.h"
#include "../Engines/Wavetable/WavetableStore.h"
#include "../Envelopes/ModShapes.h"
#include "../SampleManager/SampleStore.h"
#include "../Sequencer/SeqPattern.h"
#include "../Utilities/SharedStore.h"

namespace penta
{
/** Everything that makes up a sound, wherever it is kept. */
struct SoundAccess
{
    juce::AudioProcessorValueTreeState& state;
    WavetableStore& tables;
    SampleStore& samples;
    FmPatchStore& patches;
    ModShapeStore& shapes;
    SharedStore<SeqPattern>& sequences;
};

/** Makes new sounds inside limits that keep them playable: notes stay in tune with each other,
    something is always heard, and feedback stays moderate. Experimental lifts most limits. */
class Randomizer
{
public:
    enum Section { oscillators, granular, resonator, fmMatrix, filters, modulation, sequencer, effects, layer, numSections };
    static const juce::StringArray& sectionNames();

    struct Options
    {
        float amount = 1.0f;      // how far from the present sound
        float complexity = 0.5f;  // how much is switched on
        float harmonicity = 0.8f; // how closely pitches keep to simple ratios
        bool experimental = false;
        bool section[numSections] { true, true, true, true, true, true, false, true, false };
    };

    Randomizer (SoundAccess a, juce::Random& r) : sound (a), random (r) {}
    /** Changes one layer. Locked parameters keep their values. Undo is up to the caller. */
    void run (int layer, const Options&);

private:
    void changeOscillators();
    void changeGranular (int oscillator);
    void changeResonator (int oscillator);
    void changeFm (int oscillator);
    void changeFilters();
    void changeModulation();
    void changeSequencer();
    void changeEffects();
    void changeLayer();

    float unit() { return random.nextFloat(); }
    float between (float low, float high) { return low + (high - low) * unit(); }
    float between (float low, float high, float wildLow, float wildHigh) { return options.experimental ? between (wildLow, wildHigh) : between (low, high); }
    bool chance (float probability) { return unit() < probability; }
    template <size_t N> int pick (const int (&list)[N]) { return list[static_cast<size_t> (random.nextInt (static_cast<int> (N)))]; }
    /** Moves a continuous parameter towards a value in real units, as far as AMOUNT says. */
    void move (const juce::String& id, float value);
    /** Sets a choice, more likely with a higher AMOUNT. */
    void choose (const juce::String& id, int value);
    int now (const juce::String& id) const;
    float ratio(); // for operators

    SoundAccess sound;
    juce::Random& random;
    Options options;
    juce::StringArray locks;
    int l = 0;
};
}
