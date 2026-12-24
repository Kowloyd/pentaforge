#pragma once
#include "PentaLookAndFeel.h"

namespace penta
{
/** A compact number: drag up or down to change it, hold Shift for small steps, double-click to
    type. A bar behind the text shows where it lies in its range. */
class NumberField final : public juce::Label
{
public:
    struct Format
    {
        double low, high, standard;
        double step, fineStep;
        bool logarithmic;                                       // equal distances for equal ratios
        std::function<juce::String (double)> text;
        std::function<double (const juce::String&)> number;     // optional
        double zero = 0.0;                                      // where the bar begins, if low is not below 0
    };
    NumberField (const juce::String& title, Format);

    std::function<void()> onStart, onEnd;      // around a drag, or one typed value
    std::function<void (double)> onChange;
    void show (double newValue);               // without calling onChange
    double get() const noexcept { return value; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void textWasEdited() override;
    double placeOf (double v) const;
    double valueAt (double place) const;
    Format format;
    double value, place = 0.0;
    float lastY = 0.0f;
    bool dragging = false;
};
}
