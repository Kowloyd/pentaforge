#pragma once
#include <atomic>
#include <juce_data_structures/juce_data_structures.h>
#include "../../Core/Constants.h"
#include "WavetableBank.h"

namespace penta
{
/** Owns the wavetable of every oscillator and hands it to the audio thread without locks.
    The audio thread marks what it is using; replaced banks are deleted elsewhere, and only
    once they are unmarked. */
class WavetableStore
{
public:
    WavetableStore();

    // Any thread except the audio thread
    WavetablePtr get (int layer, int oscillator) const;
    BankPtr getBank (int layer, int oscillator) const;
    void set (int layer, int oscillator, WavetablePtr);
    int getRevision() const noexcept { return revision.load(); } // changes with every set()
    juce::ValueTree save() const;
    /** Slots without an entry return to the first factory table. Returns a message for each damaged entry. */
    juce::StringArray load (const juce::ValueTree&);

    // Audio thread: once per block, before and after rendering
    struct InUse { const WavetableBank* now[kNumLayers][kNumOscs] {}; const WavetableBank* previous[kNumLayers][kNumOscs] {}; };
    const InUse& acquire() noexcept;
    void release() noexcept;

    static constexpr const char* kTreeType = "Wavetables";

private:
    struct Slot
    {
        WavetablePtr table;
        BankPtr bank;
        std::atomic<const WavetableBank*> published { nullptr }, marked { nullptr }, markedPrevious { nullptr };
    };
    void deleteUnused();

    mutable juce::CriticalSection lock; // never taken by the audio thread
    Slot slots[kNumLayers][kNumOscs];
    std::vector<BankPtr> retired;
    std::atomic<int> revision { 0 };
    InUse inUse;
};
}
