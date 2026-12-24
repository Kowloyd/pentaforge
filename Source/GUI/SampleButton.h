#pragma once
#include "Displays.h"

namespace penta
{
/** Shows which sample an oscillator plays; a click opens the granular page. */
class SampleButton final : public juce::Component, private juce::Timer
{
public:
    SampleButton (EditorContext&, int layer, int oscillator);
    void resized() override { button.setBounds (getLocalBounds()); }

private:
    void timerCallback() override;
    EditorContext& context;
    const int layer, oscillator;
    int revision = -1;
    juce::TextButton button;
};

/** A name for a whole map: the file, or the file and how many zones there are. */
juce::String describe (const SampleMapPtr&);
}
