#include "NumberField.h"

namespace penta
{
using namespace juce;

NumberField::NumberField (const String& title, Format f) : format (std::move (f)), value (format.standard)
{
    setTitle (title);
    setEditable (false, true, false);
    setJustificationType (Justification::centred);
    setFont (penta::font (15.0f));
    setMinimumHorizontalScale (0.7f);
    setBorderSize ({ 1, 2, 1, 2 });
    setMouseCursor (MouseCursor::UpDownResizeCursor);
    setText (format.text (value), dontSendNotification);
}

double NumberField::placeOf (double v) const
{
    if (format.logarithmic) return std::log (v / format.low) / std::log (format.high / format.low);
    return (v - format.low) / (format.high - format.low);
}
double NumberField::valueAt (double p) const
{
    p = jlimit (0.0, 1.0, p);
    return format.logarithmic ? format.low * std::pow (format.high / format.low, p) : format.low + p * (format.high - format.low);
}

void NumberField::show (double v)
{
    if (dragging || isBeingEdited()) return;
    if (approximatelyEqual (v, value)) return;
    value = v;
    setText (format.text (value), dontSendNotification);
    repaint();
}

void NumberField::mouseDown (const MouseEvent& e)
{
    if (! isEnabled() || isBeingEdited()) return;
    lastY = e.position.y;
    place = placeOf (value);
}
void NumberField::mouseDrag (const MouseEvent& e)
{
    if (! isEnabled() || isBeingEdited()) return;
    if (! dragging)
    {
        if (std::abs (e.position.y - lastY) < 2.0f) return;
        dragging = true;
        if (onStart) onStart();
    }
    const bool fine = e.mods.isShiftDown();
    place = jlimit (0.0, 1.0, place + static_cast<double> (lastY - e.position.y) * (fine ? 0.0005 : 0.005));
    lastY = e.position.y;
    const double step = fine ? format.fineStep : format.step;
    double next = valueAt (place);
    if (step > 0.0) next = jlimit (format.low, format.high, std::round (next / step) * step);
    if (approximatelyEqual (next, value)) return;
    value = next;
    setText (format.text (value), dontSendNotification);
    repaint();
    if (onChange) onChange (value);
}
void NumberField::mouseUp (const MouseEvent& e)
{
    if (! dragging) { Label::mouseUp (e); return; }
    dragging = false;
    if (onEnd) onEnd();
}

void NumberField::textWasEdited()
{
    const auto typed = getText();
    const double v = format.number ? format.number (typed) : typed.getDoubleValue();
    value = jlimit (format.low, format.high, std::isfinite (v) ? v : format.standard);
    setText (format.text (value), dontSendNotification);
    if (onStart) onStart();
    if (onChange) onChange (value);
    if (onEnd) onEnd();
    repaint();
}

void NumberField::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float alpha = isEnabled() ? 1.0f : 0.35f;
    g.setColour (colours::well);
    g.fillRoundedRectangle (r, 2.0f);
    const double zero = format.low < 0.0 ? placeOf (0.0) : format.zero, now = placeOf (value);
    g.setColour (findColour (accentDarkId, true).withMultipliedAlpha (alpha));
    g.fillRect (Rectangle<float>::leftTopRightBottom (r.getX() + r.getWidth() * static_cast<float> (jmin (zero, now)), r.getY() + 1.0f,
                                                      r.getX() + r.getWidth() * static_cast<float> (jmax (zero, now)), r.getBottom() - 1.0f));
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
    if (isBeingEdited()) return;
    g.setColour (colours::text.withMultipliedAlpha (alpha));
    g.setFont (getFont());
    g.drawFittedText (getText(), getLocalBounds().reduced (3, 0), Justification::centred, 1, 0.7f);
}
}
