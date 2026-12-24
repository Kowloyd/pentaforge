#pragma once
#include "PentaLookAndFeel.h"

namespace penta
{
/** Draws a line through yAt (0..1), which returns pixels, optionally with the area below it. */
template <typename Fn> void drawCurve (juce::Graphics& g, const juce::Component& owner, juce::Rectangle<float> r, bool filled, Fn&& yAt)
{
    using namespace juce;
    Path p;
    const int steps = jmax (2, roundToInt (r.getWidth()));
    for (int i = 0; i <= steps; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (steps);
        const Point<float> pt (r.getX() + t * r.getWidth(), jlimit (r.getY(), r.getBottom(), yAt (t)));
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    if (filled)
    {
        Path area (p);
        area.lineTo (r.getBottomRight());
        area.lineTo (r.getBottomLeft());
        area.closeSubPath();
        g.setColour (owner.findColour (accentId, true).withAlpha (0.18f));
        g.fillPath (area);
    }
    g.setColour (owner.findColour (accentBrightId, true));
    g.strokePath (p, PathStrokeType (2.2f, PathStrokeType::curved));
}
}
