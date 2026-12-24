#pragma once
#include <juce_core/juce_core.h>
#include "../Core/Frame.h"
#include "../Core/Parameters.h"

namespace penta::mod
{
// Saved projects store positions in this list: only ever append.
enum Source { none, envelope2, lfo1, velocity, key, modWheel, aftertouch, pitchBend, random,
              envelope1, envelope3, envelope4, envelope5, envelope6, lfo2, lfo3, lfo4, lfo5, lfo6, follower,
              mpePressure, mpeSlide, mpePitch, expression, lane1, lane2, lane3, lane4, sourceCount };
using Sources = std::array<float, sourceCount>;
constexpr int kEnvelopeSource[kNumEnvelopes] { envelope1, envelope2, envelope3, envelope4, envelope5, envelope6 };
constexpr int kLfoSource[kNumLfos] { lfo1, lfo2, lfo3, lfo4, lfo5, lfo6 };
constexpr bool isBipolar (int source) noexcept { return source == key || source == pitchBend || source == random || source == lfo1 || (source >= lfo2 && source <= lfo6)
                                                                 || source == mpeSlide || source == mpePitch || (source >= lane1 && source <= lane4); }

const juce::StringArray& sourceNames();
const juce::StringArray& destinationNames();
int numDestinations();
bool isDrive (int destination, int filter) noexcept;
/** The same lists as nested menus: a heading for every entry, empty at the top level. */
juce::String sourceGroup (int);
juce::String destinationGroup (int);

/** The slots that do something, found once per block so that voices need not look at all 40. */
struct ActiveSlots
{
    int index[kNumModSlots] {}, count = 0;
    bool envelope[kNumEnvelopes] {}, lfo[kNumLfos] {}; // sources that something listens to
    void find (const LayerValues&) noexcept;
};

/** What a slot makes of its source before lag and amount. */
float shape (float value, int source, Polarity, float curve) noexcept;

/** Adds every active slot to the frame, then keeps all values inside their legal range.
    lag: one remembered value per slot and note. seconds: time since the last call, below 0 at the start of a note. */
void apply (const LayerValues&, const ActiveSlots&, const Sources&, float* lag, float seconds, Frame&) noexcept;
}
