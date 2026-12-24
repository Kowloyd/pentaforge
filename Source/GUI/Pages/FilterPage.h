#pragma once
#include "LayerView.h"
#include "../MatrixControls.h"

namespace penta
{
/** Three filters, the way the sound takes through them, and what comes out in the end. */
class FilterPage final : public LayerView
{
public:
    FilterPage (State&, int layer);
    void resized() override;

private:
    struct Column final : Panel
    {
        Column (State&, int layer, int filter);
        void resized() override;
        void refresh (State&);
        const juce::String modelID;
        Choice model, envelope;
        juce::Label envelopeTitle;
        juce::OwnedArray<Knob> knobs;
    };
    void refresh() override { for (auto* c : columns) c->refresh (state); }
    Panel top;
    FilterDisplay response;
    ChoiceRow routing;
    juce::OwnedArray<Column> columns;
};
}
