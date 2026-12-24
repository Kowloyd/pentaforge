#pragma once
#include "LayerView.h"
#include "../SampleButton.h"
#include "../TableChoice.h"

namespace penta
{
/** Every setting of all three oscillators, side by side. */
class OscillatorPage final : public LayerView
{
public:
    OscillatorPage (State&, int layer, EditorContext&);
    void resized() override;

private:
    struct Strip final : Panel
    {
        Strip (State&, int layer, int oscillator, EditorContext&);
        void resized() override;
        void refresh (State&, int layer, int oscillator);
        Knob& knob (int parameter);

        WaveformDisplay display;
        ChoiceRow engine, wave, shaper, output;
        TableChoice table;
        SampleButton sample;
        juce::TextButton edit { "EDIT" };
        Choice warp, frames, grainMode, grainSync, model, exciter;
        juce::TextButton openResonator { "ALL RESONATOR SETTINGS" }, openFm { "OPERATORS AND MATRIX" };
        juce::OwnedArray<Knob> knobs;
        juce::Label shaperTitle, outputTitle, warpTitle, framesTitle, grainModeTitle, grainSyncTitle, modelTitle, exciterTitle;
        EngineType shown = EngineType::virtualAnalog;
    };
    void refresh() override;
    juce::OwnedArray<Strip> strips;
};
}
