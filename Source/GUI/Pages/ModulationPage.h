#pragma once
#include "LayerView.h"

namespace penta
{
/** The modulation envelope, the LFO, and the slots that send them somewhere. */
class ModulationPage final : public LayerView
{
public:
    ModulationPage (State&, int layer);
    void resized() override;

private:
    struct Slot
    {
        Slot (State&, int layer, int index);
        Choice source, destination;
        Fader amount;
        juce::Label number;
    };
    void refresh() override;
    Panel envPanel, lfoPanel, matrix;
    EnvelopeDisplay curve;
    LfoDisplay wave;
    Knob attack, decay, sustain, release, rate;
    ChoiceRow shape, start;
    juce::Label startTitle, headings[3];
    juce::OwnedArray<Slot> slots;
};
}
