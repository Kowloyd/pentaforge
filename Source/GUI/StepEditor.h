#pragma once
#include "Displays.h"

namespace penta
{
/** The 32 steps: a row of lit buttons, and below it one row of values that the mouse paints.
    Right-click returns a value to its standard. */
class StepEditor final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    StepEditor (State&, EditorContext&, int layer);
    /** Which row of values is shown: see seqField(). */
    void setField (int);
    int getField() const { return field; }
    int cursor = -1; // the step that is recorded next, or -1

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    juce::Rectangle<float> button (int step) const;
    juce::Rectangle<float> bar (int step) const;
    int stepAt (float x) const;
    void paintTo (juce::Point<float>, bool standard);

    State& state;
    EditorContext& context;
    const int layer;
    int field = 1, shownRevision = -1, shownStep = -2, shownLength = 0, shownCursor = -2;
    enum class Drag { none, buttons, bars } drag = Drag::none;
    float paintedState = 1.0f;
    juce::Point<float> last;
    SeqPattern before;
};
}
