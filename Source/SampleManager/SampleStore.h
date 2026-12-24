#pragma once
#include <atomic>
#include <juce_data_structures/juce_data_structures.h>
#include "../Core/Constants.h"
#include "Sample.h"

namespace penta
{
/** Owns the samples of every oscillator and hands them to the audio thread without locks, in
    the same way as WavetableStore: the audio thread marks what it uses, and replaced maps are
    deleted elsewhere once unmarked. An empty slot is a null map. */
class SampleStore
{
public:
    // Any thread except the audio thread
    SampleMapPtr get (int layer, int oscillator) const;
    void set (int layer, int oscillator, SampleMapPtr);
    int getRevision() const noexcept { return revision.load(); }
    juce::int64 bytesInUse() const;   // audio shared by several zones counts once
    void deleteUnused();              // call now and then: samples are large

    /** Saves references to the files, not the audio itself. */
    juce::ValueTree save() const;
    /** Finds the files again. Missing ones stay in the map as placeholders, so saving once more
        does not lose them, and each gives a message. */
    juce::StringArray load (const juce::ValueTree&);

    // Audio thread: once per block, before and after rendering
    struct InUse { const SampleMap* now[kNumLayers][kNumOscs] {}; const SampleMap* previous[kNumLayers][kNumOscs] {}; };
    const InUse& acquire() noexcept;
    void release() noexcept;

    static constexpr const char* kTreeType = "Samples";
    static juce::ValueTree saveMap (const SampleMap&);
    static SampleMapPtr loadMap (const juce::ValueTree&, juce::StringArray& problems);

private:
    struct Slot
    {
        SampleMapPtr map;
        std::atomic<const SampleMap*> published { nullptr }, marked { nullptr }, markedPrevious { nullptr };
    };
    mutable juce::CriticalSection lock; // never taken by the audio thread
    Slot slots[kNumLayers][kNumOscs];
    std::vector<SampleMapPtr> retired;
    std::atomic<int> revision { 0 };
    InUse inUse;
};
}
