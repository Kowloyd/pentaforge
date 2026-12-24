#pragma once
#include "LayerView.h"
#include "../../Effects/FxInfo.h"

namespace penta
{
/** A knob whose name, range and text depend on the effect in its slot. */
class FxKnob final : public juce::Component
{
public:
    FxKnob (State&, const juce::String& parameterID, int index);
    void show (FxType);
    void resized() override;

private:
    const int index;
    FxType type = FxType::off;
    juce::Label label;
    juce::Slider slider;
    State::SliderAttachment attachment;
};

/** Five effects in a row, in the order in which the sound passes them. rack: a layer, or 2 for the master. */
class FxRack final : public Panel
{
public:
    FxRack (State&, EditorContext&, int rack);
    void resized() override;
    void refresh();

private:
    struct Slot
    {
        Slot (State&, int rack, int index);
        juce::TextButton type, earlier { "<" }, later { ">" };
        juce::OwnedArray<FxKnob> knobs;
        Fader mix;
        Choice stereo;
        int shown = -1;
        juce::Rectangle<int> area;
    };
    void paint (juce::Graphics&) override;
    void choose (int slot);
    void swap (int slot, int other);
    void put (int slot, int parameter, float position); // as one gesture

    State& state;
    EditorContext& context;
    const int rack;
    juce::OwnedArray<Slot> slots;
};

class FxPage final : public LayerView
{
public:
    FxPage (State&, int layer, EditorContext&);
    void resized() override;

private:
    void refresh() override { own.refresh(); master.refresh(); }
    FxRack own;
    FxRack master; // the same one on both layers' pages
};
juce::String fxGroup (int type);
}
