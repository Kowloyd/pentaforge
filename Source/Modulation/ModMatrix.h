#pragma once
#include <juce_core/juce_core.h>
#include "../Core/Frame.h"
#include "../Core/Parameters.h"

namespace penta::mod
{
enum Source { none, envelope2, lfo1, velocity, key, modWheel, aftertouch, pitchBend, random, sourceCount };
using Sources = std::array<float, sourceCount>;

const juce::StringArray& sourceNames();
const juce::StringArray& destinationNames();
int numDestinations();

/** Adds every active slot to the frame, then keeps all values inside their legal range. */
void apply (const LayerValues&, const Sources&, Frame&) noexcept;
}
