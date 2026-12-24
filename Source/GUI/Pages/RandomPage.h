#pragma once
#include "GranularPage.h"
#include "../../Plugin/PluginProcessor.h"

namespace penta
{
/** What RANDOM may change, and how far it goes. */
class RandomPage final : public LayerView
{
public:
    RandomPage (State&, int layer, PentaforgeProcessor&);
    void resized() override;

private:
    void refresh() override;
    PentaforgeProcessor& processor;
    Panel actionPanel, sectionPanel { "WHAT MAY CHANGE" }, lockPanel { "LOCKED PARAMETERS" };
    juce::Slider sliders[3];
    juce::Label titles[3], hint, lockHint;
    juce::TextButton musical { "MUSICAL" }, experimental { "EXPERIMENTAL" }, run { "RANDOMIZE THIS LAYER" }, everything { "RANDOMIZE BOTH LAYERS" }, all { "ALL" }, none { "NONE" }, unlockAll { "UNLOCK ALL" };
    juce::OwnedArray<juce::TextButton> sections;
    TextList locks { "Locked parameters", "Nothing is locked" };
    juce::StringArray lockedIDs;
};
}
