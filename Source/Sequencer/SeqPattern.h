#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include "../Core/Constants.h"

namespace penta
{
/** The 32 steps of one layer's sequencer and its four automation lanes, as plain numbers.
    Saved in this order: append new fields at the end, never move one. */
struct SeqPattern
{
    struct Step
    {
        float on = 0.0f;           // 0 or 1
        float note = 0.0f;         // semitones above the played key, or above C4
        float velocity = 0.75f, gate = 0.5f, probability = 1.0f;
        float ratchet = 1.0f;      // repeats inside the step
        float accent = 0.0f;       // 0 or 1
        float glide = 0.0f;        // share of the step it takes to arrive from the last note
        float pitch = 0.0f;        // cents
    };
    static constexpr int kStepFields = 9;
    Step step[kNumSteps];
    float lane[kNumLanes][kNumSteps] {}; // -1..1

    static constexpr int kNumValues = kNumSteps * kStepFields + kNumLanes * kNumSteps;
    static constexpr const char* kTreeType = "Sequences";
    float* data() noexcept             { return reinterpret_cast<float*> (this); }
    const float* data() const noexcept { return reinterpret_cast<const float*> (this); }

    static SeqPattern initial();
    static SeqPattern empty();
    void repair() noexcept;
    bool operator== (const SeqPattern&) const noexcept;

    /** New notes from a scale, with rhythm and lanes. density and wildness: 0..1. */
    void randomise (juce::Random&, float density, float wildness);

    // Files. Both return an error text, empty on success.
    juce::String writeTo (const juce::File&) const;
    static juce::String readFrom (const juce::File&, SeqPattern&);
    static juce::File folder();
    static constexpr const char* kExtension = ".pentapattern";
};

/** Everything the editor needs to know about one row of values. */
struct SeqField
{
    const char* name;
    float low, high, standard, step; // step 0: any value
    bool bipolar;
};
/** Fields 0..8 are the members of Step, 9..12 the lanes. */
constexpr int kNumSeqFields = SeqPattern::kStepFields + kNumLanes;
const SeqField& seqField (int index) noexcept;
float& seqValue (SeqPattern&, int field, int step) noexcept;
}
