#pragma once
#include "LayerView.h"
#include "../MatrixControls.h"

namespace penta
{
/** The 40 modulation slots, ten at a time. */
class MatrixPage final : public LayerView
{
public:
    MatrixPage (State&, int layer);
    void resized() override;
    void showBank (int);

private:
    static constexpr int kRows = 10, kBanks = kNumModSlots / kRows, kColumns = 8;
    struct Row
    {
        Row (State&, int layer, int slot);
        std::array<juce::Component*, kColumns> parts() { return { &on, &number, &source, &destination, &amount, &polarity, &curve, &lag }; }
        Toggle on;
        juce::Label number;
        MenuChoice source, destination;
        Fader amount;
        Choice polarity;
        ParameterField curve, lag;
    };
    void refresh() override;
    int bank = 0;
    Panel panel;
    juce::TextButton banks[kBanks];
    juce::Label headings[kColumns];
    juce::OwnedArray<Row> rows;
};
}
