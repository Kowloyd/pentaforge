#pragma once
#include "Displays.h"

namespace penta
{
/** Drop-down with the factory tables and the user's own files, for one oscillator. */
class TableChoice final : public juce::Component, private juce::Timer
{
public:
    TableChoice (EditorContext&, int layer, int oscillator);
    void setOscillator (int o) { oscillator = o; fill(); }
    void fill(); // call after the user folder has changed
    void resized() override { box.setBounds (getLocalBounds()); }

private:
    void timerCallback() override;
    void choose();
    EditorContext& context;
    const int layer;
    int oscillator, revision = -1;
    juce::ComboBox box;
    juce::Array<juce::File> files;
};
}
