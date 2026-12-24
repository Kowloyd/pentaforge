#pragma once
#include "LayerView.h"

namespace penta
{
/** The Resonator engine: what is struck, how, and where. */
class ResonatorPage final : public LayerView
{
public:
    ResonatorPage (State&, int layer, EditorContext&);
    void resized() override;
    void showOscillator (int);

private:
    /** The parameters of one oscillator; one set exists for each, and one is visible. */
    struct Controls final : juce::Component
    {
        Controls (State&, int layer, int oscillator);
        void resized() override;
        Panel exciterPanel { "EXCITER" }, bodyPanel { "RESONATING BODY" };
        ChoiceRow model, exciter;
        juce::OwnedArray<Knob> strike, body;
    };
    void refresh() override;
    int oscillator = 0;
    Panel display;
    ModesDisplay modes;
    juce::OwnedArray<Controls> controls;
    juce::TextButton oscButtons[kNumOscs];
    juce::Label hint;
};
}
