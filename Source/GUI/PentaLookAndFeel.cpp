#include "PentaLookAndFeel.h"

namespace penta
{
using namespace juce;

Font font (float height, bool bold)
{
    return Font (FontOptions (height, bold ? Font::bold : Font::plain));
}

void setLayerAccent (Component& c, int layer)
{
    c.setColour (accentId, layer == 0 ? colours::petrol : colours::amber);
    c.setColour (accentBrightId, layer == 0 ? colours::petrolBright : colours::amberBright);
    c.setColour (accentDarkId, layer == 0 ? colours::petrolDark : colours::amberDark);
}

PentaLookAndFeel::PentaLookAndFeel()
{
    setColour (accentId, colours::petrol);
    setColour (accentBrightId, colours::petrolBright);
    setColour (accentDarkId, colours::petrolDark);
    setColour (ResizableWindow::backgroundColourId, colours::background);
    setColour (Label::textColourId, colours::text);
    setColour (Slider::textBoxTextColourId, colours::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (TextEditor::backgroundColourId, colours::well);
    setColour (TextEditor::outlineColourId, colours::panelEdge);
    setColour (TextEditor::textColourId, colours::text);
    setColour (TextEditor::highlightColourId, colours::petrolDark);
    setColour (TextEditor::focusedOutlineColourId, colours::petrol);
    setColour (ComboBox::backgroundColourId, colours::well);
    setColour (ComboBox::outlineColourId, colours::panelEdge);
    setColour (ComboBox::textColourId, colours::text);
    setColour (ComboBox::arrowColourId, colours::petrolBright);
    setColour (PopupMenu::backgroundColourId, colours::panel);
    setColour (PopupMenu::textColourId, colours::text);
    setColour (PopupMenu::highlightedBackgroundColourId, colours::petrolDark);
    setColour (PopupMenu::highlightedTextColourId, colours::text);
}

void PentaLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto area = Rectangle<int> (x, y, w, h).toFloat();
    const float r = jmin (area.getWidth(), area.getHeight()) * 0.5f - 6.0f;
    const auto c = area.getCentre();
    const float angle = a0 + pos * (a1 - a0);
    const bool bipolar = s.getMinimum() < 0.0 && approximatelyEqual (s.getMinimum(), -s.getMaximum());
    const float from = bipolar ? 0.5f * (a0 + a1) : a0;
    const float alpha = s.isEnabled() ? 1.0f : 0.3f;
    const PathStrokeType stroke (5.0f, PathStrokeType::curved, PathStrokeType::butt);

    Path back, value;
    back.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
    g.setColour (colours::track.withMultipliedAlpha (alpha));
    g.strokePath (back, stroke);
    value.addCentredArc (c.x, c.y, r, r, 0.0f, jmin (from, angle), jmax (from, angle), true);
    g.setColour (s.findColour (s.isMouseOverOrDragging() ? accentBrightId : accentId, true).withMultipliedAlpha (alpha));
    g.strokePath (value, stroke);

    const float body = r - 9.0f;
    const auto disc = Rectangle<float> (body * 2, body * 2).withCentre (c);
    g.setColour (Colour (0xff2b2f33).withMultipliedAlpha (alpha));
    g.fillEllipse (disc);
    g.setColour (Colour (0xff50575e).withMultipliedAlpha (alpha));
    g.drawEllipse (disc, 1.2f);
    g.setColour (colours::text.withMultipliedAlpha (alpha));
    g.drawLine (Line<float> (c.getPointOnCircumference (body * 0.45f, angle), c.getPointOnCircumference (body - 3.0f, angle)), 3.0f);
}

void PentaLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle style, Slider& s)
{
    if (style == Slider::LinearBar) // carries its text inside, so it is a filled bar without a handle
    {
        const auto area = Rectangle<int> (x, y, w, h).toFloat();
        const float middle = s.getMinimum() < 0.0 ? area.getX() + area.getWidth() * static_cast<float> (s.valueToProportionOfLength (0.0)) : area.getX();
        g.setColour (colours::well);
        g.fillRect (area);
        g.setColour (s.findColour (accentDarkId, true).withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.3f));
        g.fillRect (Rectangle<float>::leftTopRightBottom (jmin (middle, pos), area.getY(), jmax (middle, pos), area.getBottom()));
        return;
    }
    const float cy = static_cast<float> (y) + static_cast<float> (h) * 0.5f, x0 = static_cast<float> (x), x1 = static_cast<float> (x + w);
    const float from = s.getMinimum() < 0.0 ? 0.5f * (x0 + x1) : x0;
    const float alpha = s.isEnabled() ? 1.0f : 0.3f;
    g.setColour (colours::track.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (x0, cy - 2.5f, x1 - x0, 5.0f, 2.5f);
    g.setColour (s.findColour (accentId, true).withMultipliedAlpha (alpha));
    g.fillRect (jmin (from, pos), cy - 2.5f, std::abs (pos - from), 5.0f);
    g.setColour (colours::text.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (pos - 4.0f, cy - 10.0f, 8.0f, 20.0f, 2.0f);
}

void PentaLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto fill = b.getToggleState() ? b.findColour (accentDarkId, true) : colours::well;
    if (b.isEnabled() && (over || down)) fill = fill.brighter (down ? 0.25f : 0.12f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (b.getToggleState() ? b.findColour (accentBrightId, true) : colours::panelEdge);
    g.drawRoundedRectangle (r, 3.0f, 1.2f);
}

void PentaLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setFont (font (17.0f, true));
    g.setColour (! b.isEnabled() ? colours::dim.withAlpha (0.4f) : b.getToggleState() ? colours::text : colours::dim);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (5, 0), Justification::centred, 1, 0.7f);
}

Label* PentaLookAndFeel::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (font (17.0f));
    l->setJustificationType (Justification::centred);
    l->setColour (Label::outlineColourId, colours::panelEdge);
    return l;
}
}
