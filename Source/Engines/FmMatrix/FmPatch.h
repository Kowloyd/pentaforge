#pragma once
#include <array>
#include <atomic>
#include <juce_data_structures/juce_data_structures.h>
#include "../../Core/Constants.h"

namespace penta
{
/** Six operators and everything between them, as plain numbers. Saved in this order: append
    new fields at the end, never move one. */
struct FmPatch
{
    struct Operator
    {
        float ratio = 1.0f, fine = 0.0f, phase = 0.0f; // of the note, cents, cycles
        float wave = 0.0f;                             // FmWave
        float attack = 0.001f, decay = 1.0f, sustain = 1.0f, release = 0.3f, velocity = 0.0f;
        float output = 0.0f;                           // how much of it is heard
    };
    Operator op[kNumOperators];
    float amount[kNumOperators][kNumOperators] {};     // [from][to]; the diagonal is feedback
    float type[kNumOperators][kNumOperators] {};       // FmLink

    static constexpr int kNumValues = kNumOperators * 10 + 2 * kNumOperators * kNumOperators;
    float* data() noexcept             { return reinterpret_cast<float*> (this); }
    const float* data() const noexcept { return reinterpret_cast<const float*> (this); }

    static FmPatch initial();  // operator 2 modulates operator 1
    void repair() noexcept;    // brings every value into its legal range
    bool operator== (const FmPatch&) const noexcept;

    static const juce::StringArray& algorithmNames();
    /** Replaces the connections and outputs by a well-known arrangement; sounds stay. */
    void useAlgorithm (int index) noexcept;
    static const juce::StringArray& waveNames();
    static const juce::StringArray& linkNames();
};
static_assert (std::is_standard_layout_v<FmPatch> && sizeof (FmPatch) == FmPatch::kNumValues * sizeof (float));

/** The patches of all oscillators. Every number is an atomic of its own, so the audio thread
    can copy them at any time without locks; a half-finished change is corrected one block later. */
class FmPatchStore
{
public:
    FmPatchStore();
    FmPatch get (int layer, int oscillator) const;                 // not on the audio thread
    void set (int layer, int oscillator, const FmPatch&);          // not on the audio thread
    int getRevision() const noexcept { return revision.load (std::memory_order_acquire); }
    void read (int layer, int oscillator, FmPatch&) const noexcept; // any thread

    juce::ValueTree save() const;
    void load (const juce::ValueTree&);
    static constexpr const char* kTreeType = "FmPatches";

private:
    std::array<std::atomic<float>, static_cast<size_t> (FmPatch::kNumValues)> values[kNumLayers][kNumOscs];
    std::atomic<int> revision { 0 };
};
}
