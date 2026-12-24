#pragma once
#include "../Controls.h"

namespace penta
{
/** Single or Dual mode, how voices are shared, and each layer's place on the keyboard. */
class LayersPage final : public juce::Component, private juce::Timer
{
public:
    explicit LayersPage (State&);
    void resized() override;

private:
    struct Column final : Panel
    {
        Column (State&, int layer);
        void resized() override;
        juce::OwnedArray<Knob> knobs;
    };
    void timerCallback() override;
    State& state;
    Panel top { "LAYER MODE" };
    ChoiceRow mode;
    Knob voices, balance;
    juce::Label summary;
    Column a, b;
};
}
