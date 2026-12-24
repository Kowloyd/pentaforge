#pragma once
#include "LayerView.h"

namespace penta
{
/** Every setting of all three oscillators, side by side. */
class OscillatorPage final : public LayerView
{
public:
    OscillatorPage (State&, int layer);
    void resized() override;

private:
    struct Strip final : Panel
    {
        Strip (State&, int layer, int oscillator);
        void resized() override;
        void refresh (State&, int layer, int oscillator);
        WaveformDisplay display;
        ChoiceRow wave, shaper, output;
        juce::OwnedArray<Knob> knobs;
        juce::Label shaperTitle, outputTitle;
    };
    void refresh() override;
    juce::OwnedArray<Strip> strips;
};
}
