#pragma once
#include "LayerView.h"
#include "../MatrixControls.h"
#include "../ShapeEditors.h"

namespace penta
{
/** Six envelopes and six LFOs. */
class ModulationPage final : public LayerView
{
public:
    ModulationPage (State&, int layer, EditorContext&);
    void resized() override;
    void showEnvelope (int);
    void showLfo (int);

private:
    /** Controls of one envelope or LFO; a set exists for each, and one is visible. */
    struct EnvelopeControls final : juce::Component
    {
        EnvelopeControls (State&, int layer, int index);
        void resized() override;
        juce::OwnedArray<Knob> knobs;
        ChoiceRow type;
        Toggle loop;
    };
    struct LfoControls final : juce::Component
    {
        LfoControls (State&, int layer, int index);
        void resized() override;
        juce::OwnedArray<Knob> knobs;
        Choice shape, sync, start, run;
        juce::Label titles[4];
    };
    void refresh() override;
    int envelope = 0, lfo = 0;
    Panel envPanel, lfoPanel;
    EnvelopeEditor curve;
    LfoEditor wave;
    juce::Label hint;
    juce::TextButton envButtons[kNumEnvelopes], lfoButtons[kNumLfos];
    juce::OwnedArray<EnvelopeControls> envelopes;
    juce::OwnedArray<LfoControls> lfos;
};
}
