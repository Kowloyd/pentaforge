#include "ShapeEditors.h"
#include "DrawCurve.h"
#include "../Envelopes/Envelope.h"
#include "../Modulation/Lfo.h"

namespace penta
{
using namespace juce;
namespace
{
// Times become widths on a scale that leaves short stages visible.
constexpr float kLeast = 0.35f, kSustainWidth = 0.6f;
float widthOf (float s) { return kLeast + std::log10 (1.0f + s * 50.0f); }
float holdWidth (float s) { return s <= 0.0f ? 0.0f : std::log10 (1.0f + s * 50.0f); }
float timeOf (float width, float least) { return (std::pow (10.0f, jmax (0.0f, width - least)) - 1.0f) / 50.0f; }
constexpr float kTop = 0.9f; // share of the height that a level of 1 takes
constexpr float kReach = 11.0f;

void drawHandle (Graphics& g, Point<float> at, Colour colour, bool held)
{
    const float r = held ? 6.5f : 5.0f;
    g.setColour (colours::well);
    g.fillEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (at));
    g.setColour (colour);
    g.drawEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (at), 2.0f);
}
}

EnvelopeEditor::EnvelopeEditor (State& s, EditorContext& c, int l, int e) : ParameterDisplay (s, l), state (s), context (c), index (e)
{
    setInterceptsMouseClicks (true, false);
}

std::vector<EnvelopeEditor::Handle> EnvelopeEditor::handles (const float* p) const
{
    const auto r = area();
    const float a = widthOf (p[env::attack]), h = holdWidth (p[env::hold]), d = widthOf (p[env::decay]), rel = widthOf (p[env::release]);
    const float unit = r.getWidth() / (a + h + d + kSustainWidth + rel);
    const auto y = [&] (float level) { return r.getBottom() - level * kTop * r.getHeight(); };
    std::vector<Handle> list { { { r.getX() + a * unit, y (1.0f) }, env::attack, -1 } };
    if (h > 0.0f) list.push_back ({ { r.getX() + (a + h) * unit, y (1.0f) }, env::hold, -1 });
    list.push_back ({ { r.getX() + (a + h + d) * unit, y (p[env::sustain]) }, env::decay, env::sustain });
    list.push_back ({ { r.getRight(), y (0.0f) }, env::release, -1 });
    return list;
}

std::vector<Point<float>> EnvelopeEditor::places (const EnvelopePoints& e, float& unit) const
{
    const auto r = area();
    float total = 0.0f;
    for (int i = 0; i < e.numPoints(); ++i) total += widthOf (e.point[i].time);
    unit = r.getWidth() / jmax (3.0f, total); // short envelopes leave room to grow
    std::vector<Point<float>> list { { r.getX(), r.getBottom() } };
    for (int i = 0; i < e.numPoints(); ++i)
        list.push_back ({ list.back().x + widthOf (e.point[i].time) * unit, r.getBottom() - e.point[i].level * kTop * r.getHeight() });
    return list; // one more than there are points: the start comes first
}

void EnvelopeEditor::draw (Graphics& g, Rectangle<float> r, const LayerValues& v)
{
    const auto* p = v.env[index];
    if (p[env::type] > 0.5f) { drawPoints (g, r, context.shapes.get (layer).envelope[index]); return; }

    const float wa = widthOf (p[env::attack]), whold = holdWidth (p[env::hold]), wd = widthOf (p[env::decay]), wr = widthOf (p[env::release]);
    const float total = wa + whold + wd + kSustainWidth + wr;
    constexpr double rate = 1000.0; // each stage is run normalised to its own length
    Envelope stage;
    stage.prepare (rate);
    stage.update ({ 1.0f, 1.0f, p[env::sustain], 1.0f, whold > 0.0f ? 1.0f : 0.0f, p[env::curve] });
    stage.noteOn();
    std::vector<Point<float>> pts;
    float x = 0.0f;
    const auto run = [&] (float stageWidth)
    {
        for (int i = 0; i < static_cast<int> (rate); ++i)
        {
            pts.push_back ({ x + stageWidth * static_cast<float> (i) / static_cast<float> (rate), stage.getLevel() });
            stage.next();
        }
        x += stageWidth;
    };
    run (wa);
    if (whold > 0.0f) run (whold);
    run (wd); run (kSustainWidth);
    stage.noteOff();
    run (wr);

    const float sx = r.getX() + r.getWidth() * (total - wr) / total;
    g.setColour (colours::track);
    g.drawVerticalLine (roundToInt (sx), r.getY(), r.getBottom());
    g.setColour (colours::dim);
    g.setFont (font (14.0f));
    g.drawText (p[env::loop] > 0.5f ? "key up, loops until here" : "key up", Rectangle<float> (sx + 5.0f, r.getY(), 160.0f, 16.0f), Justification::left);

    size_t k = 0;
    drawCurve (g, *this, r, true, [&] (float t)
    {
        while (k + 1 < pts.size() && pts[k + 1].x / total <= t) ++k;
        return r.getBottom() - pts[k].y * kTop * r.getHeight();
    });
    const auto list = handles (p);
    for (size_t i = 0; i < list.size(); ++i) drawHandle (g, list[i].at, findColour (accentBrightId, true), static_cast<int> (i) == held);
}

void EnvelopeEditor::drawPoints (Graphics& g, Rectangle<float> r, const EnvelopePoints& e)
{
    float unit = 1.0f;
    const auto at = places (e, unit);
    const auto accent = findColour (accentBrightId, true);
    const int sustain = e.sustainPoint(), loop = e.loopPoint();
    const bool looping = currentChoice (state, ids::env (layer, index, env::loop)) == 1;

    g.setFont (font (14.0f));
    const float sx = at[static_cast<size_t> (sustain + 1)].x, lx = at[static_cast<size_t> (loop + 1)].x;
    if (looping && loop < sustain)
    {
        g.setColour (findColour (accentId, true).withAlpha (0.13f));
        g.fillRect (Rectangle<float>::leftTopRightBottom (lx, r.getY(), sx, r.getBottom()));
        g.setColour (colours::dim);
        g.drawText ("loop", Rectangle<float> (lx + 5.0f, r.getY(), 50.0f, 16.0f), Justification::left);
    }
    g.setColour (colours::track);
    g.drawVerticalLine (roundToInt (sx), r.getY(), r.getBottom());
    g.setColour (colours::dim);
    g.drawText ("sustain", Rectangle<float> (sx + 5.0f, r.getY(), 60.0f, 16.0f), Justification::left);

    Path line;
    line.startNewSubPath (at[0]);
    for (size_t i = 1; i < at.size(); ++i)
        for (int k = 1; k <= 24; ++k)
        {
            const float t = static_cast<float> (k) / 24.0f;
            line.lineTo (at[i - 1].x + (at[i].x - at[i - 1].x) * t, at[i - 1].y + (at[i].y - at[i - 1].y) * EnvelopePoints::bend (t, e.point[i - 1].curve));
        }
    Path fill (line);
    fill.lineTo (at.back().x, r.getBottom());
    fill.closeSubPath();
    g.setColour (findColour (accentId, true).withAlpha (0.18f));
    g.fillPath (fill);
    g.setColour (accent);
    g.strokePath (line, PathStrokeType (2.2f, PathStrokeType::curved));
    for (size_t i = 1; i < at.size(); ++i) drawHandle (g, at[i], accent, static_cast<int> (i) - 1 == held);
}

void EnvelopeEditor::change (const std::function<void (EnvelopePoints&)>& edit)
{
    auto s = context.shapes.get (layer);
    edit (s.envelope[index]);
    context.shapes.set (layer, s);
    repaint();
}

void EnvelopeEditor::mouseDown (const MouseEvent& e)
{
    held = heldLine = -1;
    if (usesPoints())
    {
        before = context.shapes.get (layer);
        const auto& shape = before.envelope[index];
        const auto at = places (shape, unitAtStart);
        for (int i = 0; i < shape.numPoints(); ++i)
            if (at[static_cast<size_t> (i + 1)].getDistanceFrom (e.position) < kReach) held = i;
        if (held >= 0)
        {
            timeAtStart = shape.point[held].time;
            levelAtStart = shape.point[held].level;
            if (e.mods.isPopupMenu()) { const int point = held; held = -1; showPointMenu (point); }
        }
        else if (! e.mods.isPopupMenu())
            for (int i = 0; i < shape.numPoints(); ++i)
                if (e.position.x > at[static_cast<size_t> (i)].x && e.position.x < at[static_cast<size_t> (i + 1)].x) { heldLine = i; levelAtStart = shape.point[i].curve; }
        repaint();
        return;
    }
    float values[env::count];
    for (int p = 0; p < env::count; ++p) values[p] = state.getRawParameterValue (ids::env (layer, index, p))->load();
    const auto list = handles (values);
    float nearest = kReach * 1.5f;
    for (size_t i = 0; i < list.size(); ++i)
        if (const float d = list[i].at.getDistanceFrom (e.position); d < nearest) { nearest = d; held = static_cast<int> (i); }
    if (held < 0) return;
    const auto& h = list[static_cast<size_t> (held)];
    unitAtStart = area().getWidth() / (widthOf (values[env::attack]) + holdWidth (values[env::hold]) + widthOf (values[env::decay]) + kSustainWidth + widthOf (values[env::release]));
    timeAtStart = values[h.across];
    if (h.down >= 0) levelAtStart = values[h.down];
    gestures.clear();
    for (int p : { h.across, h.down })
        if (p >= 0) { gestures.push_back (state.getParameter (ids::env (layer, index, p))); gestures.back()->beginChangeGesture(); }
    repaint();
}

void EnvelopeEditor::mouseDrag (const MouseEvent& e)
{
    const float dx = static_cast<float> (e.getDistanceFromDragStartX()) / unitAtStart, dy = -static_cast<float> (e.getDistanceFromDragStartY()) / (kTop * area().getHeight());
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    if (usesPoints())
    {
        if (held >= 0) change ([&] (EnvelopePoints& p) { p.point[held].time = timeOf (widthOf (timeAtStart) + dx * fine, kLeast); p.point[held].level = levelAtStart + dy * fine; });
        if (heldLine >= 0) change ([&] (EnvelopePoints& p)
        {
            const float from = heldLine > 0 ? p.point[heldLine - 1].level : 0.0f;
            p.point[heldLine].curve = levelAtStart + 2.0f * dy * fine * (p.point[heldLine].level >= from ? 1.0f : -1.0f); // the line follows the mouse
        });
        return;
    }
    if (held < 0 || gestures.empty()) return;
    const auto put = [] (RangedAudioParameter& p, float v) { p.setValueNotifyingHost (p.convertTo0to1 (p.getNormalisableRange().getRange().clipValue (v))); };
    const bool isHold = gestures[0] == state.getParameter (ids::env (layer, index, env::hold));
    put (*gestures[0], isHold ? timeOf (holdWidth (timeAtStart) + dx * fine, 0.0f) : timeOf (widthOf (timeAtStart) + dx * fine, kLeast));
    if (gestures.size() > 1) put (*gestures[1], levelAtStart + dy * fine);
}

void EnvelopeEditor::mouseUp (const MouseEvent&)
{
    for (auto* p : gestures) p->endChangeGesture();
    gestures.clear();
    if (usesPoints() && (held >= 0 || heldLine >= 0)) context.undo.changeShapes (context.shapes, layer, before, context.shapes.get (layer));
    held = heldLine = -1;
    repaint();
}

void EnvelopeEditor::mouseDoubleClick (const MouseEvent& e)
{
    if (! usesPoints()) return;
    const auto old = context.shapes.get (layer);
    const auto& shape = old.envelope[index];
    float unit = 1.0f;
    const auto at = places (shape, unit);
    const auto r = area();
    const float level = jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / (kTop * r.getHeight()));
    for (int i = 0; i < shape.numPoints(); ++i)
        if (at[static_cast<size_t> (i + 1)].getDistanceFrom (e.position) < kReach)
        {
            change ([i] (EnvelopePoints& p) { p.remove (i); });
            context.undo.changeShapes (context.shapes, layer, old, context.shapes.get (layer));
            return;
        }
    for (int i = 0; i < shape.numPoints(); ++i)
        if (const float x0 = at[static_cast<size_t> (i)].x, x1 = at[static_cast<size_t> (i + 1)].x; e.position.x > x0 && e.position.x < x1)
        {
            const float t = (e.position.x - x0) / (x1 - x0), time = shape.point[i].time;
            change ([&] (EnvelopePoints& p) { if (p.numPoints() < EnvelopePoints::kMax) { p.point[i].time = time * (1.0f - t); p.insert (i, { time * t, level, 0.0f }); } });
            context.undo.changeShapes (context.shapes, layer, old, context.shapes.get (layer));
            return;
        }
}

void EnvelopeEditor::showPointMenu (int point)
{
    const auto old = context.shapes.get (layer);
    const auto& e = old.envelope[index];
    const bool end = point == e.numPoints() - 1;
    PopupMenu m;
    m.addItem (1, "Sustain here", ! end, point == e.sustainPoint());
    m.addItem (2, "Loop starts here", point <= e.sustainPoint(), point == e.loopPoint());
    m.addSeparator();
    m.addItem (3, "Remove point", ! end && e.numPoints() > 2);
    m.addItem (4, "Straight line before it");
    const Component::SafePointer<EnvelopeEditor> safe (this);
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe, point, old] (int result)
    {
        if (safe == nullptr || result == 0) return;
        safe->change ([&] (EnvelopePoints& p)
        {
            if (result == 1) p.sustain = static_cast<float> (point);
            if (result == 2) p.loop = static_cast<float> (point);
            if (result == 3) p.remove (point);
            if (result == 4) p.point[point].curve = 0.0f;
        });
        safe->context.undo.changeShapes (safe->context.shapes, safe->layer, old, safe->context.shapes.get (safe->layer));
    });
}

//==============================================================================
LfoEditor::LfoEditor (State& s, EditorContext& c, int l) : ParameterDisplay (s, l), state (s), context (c) { setInterceptsMouseClicks (true, false); }

void LfoEditor::draw (Graphics& g, Rectangle<float> r, const LayerValues& v)
{
    const auto* p = v.lfo[index];
    const auto shape = static_cast<LfoShape> (roundToInt (p[lfo::shape]));
    g.setColour (colours::track);
    g.drawHorizontalLine (roundToInt (r.getCentreY()), r.getX(), r.getRight());
    const auto shapes = context.shapes.get (layer);
    if (shape == LfoShape::drawn) // plain, without the start phase, so that the pen and the line agree
    {
        for (int i = 1; i < 4; ++i) g.drawVerticalLine (roundToInt (r.getX() + r.getWidth() * static_cast<float> (i) / 4.0f), r.getY(), r.getBottom());
        g.setColour (colours::dim);
        g.setFont (font (14.0f));
        g.drawText ("Draw one cycle here", r.withHeight (16.0f), Justification::centredRight);
        drawCurve (g, *this, r, false, [&] (float t) { return r.getCentreY() - lfoValue (shape, jmin (0.99999, static_cast<double> (t)), 5u, shapes.lfo[index], ModShapes::kLfoSteps) * 0.44f * r.getHeight(); });
        return;
    }
    const bool once = p[lfo::oneShot] > 0.5f && p[lfo::retrigger] > 0.5f;
    drawCurve (g, *this, r, false, [&] (float t)
    {
        const double cycles = once ? jmin (0.999999, 2.0 * t) : 3.999 * t;
        return r.getCentreY() - lfoValue (shape, cycles + p[lfo::phase], 5u) * 0.44f * r.getHeight();
    });
}

void LfoEditor::mouseDown (const MouseEvent& e)
{
    drawing = isDrawn();
    if (! drawing) return;
    before = context.shapes.get (layer);
    last = e.position;
    mouseDrag (e);
}

void LfoEditor::mouseDrag (const MouseEvent& e)
{
    if (! drawing) return;
    const auto r = getLocalBounds().toFloat().reduced (12.0f, 10.0f);
    const auto step = [&] (Point<float> p) { return (p.x - r.getX()) / r.getWidth() * ModShapes::kLfoSteps; };
    const auto level = [&] (Point<float> p) { return (r.getCentreY() - p.y) / (0.44f * r.getHeight()); };
    auto s = context.shapes.get (layer);
    const float x0 = step (last), x1 = step (e.position), y0 = level (last), y1 = level (e.position);
    const int a = roundToInt (jmin (x0, x1)), b = roundToInt (jmax (x0, x1));
    for (int i = jmax (0, a); i <= jmin (ModShapes::kLfoSteps - 1, b); ++i) // fast strokes leave no gaps
        s.lfo[index][i] = jlimit (-1.0f, 1.0f, a == b ? y1 : jmap (static_cast<float> (i), x0, x1, y0, y1));
    context.shapes.set (layer, s);
    last = e.position;
    repaint();
}

void LfoEditor::mouseUp (const MouseEvent&)
{
    if (drawing) context.undo.changeShapes (context.shapes, layer, before, context.shapes.get (layer));
    drawing = false;
}

void LfoLights::paint (Graphics& g)
{
    const float w = static_cast<float> (getWidth()) / kNumLfos;
    for (int i = 0; i < kNumLfos; ++i)
    {
        auto r = Rectangle<float> (w * static_cast<float> (i), 0.0f, w, static_cast<float> (getHeight())).reduced (3.0f, 0.0f);
        g.setColour (colours::dim);
        g.setFont (font (13.0f, true));
        g.drawText ("LFO " + String (i + 1), r.removeFromTop (16.0f), Justification::centred);
        g.setColour (colours::well);
        g.fillRoundedRectangle (r, 2.0f);
        const float x = audio.lfo[layer][i].load (std::memory_order_relaxed), centre = r.getCentreX(), end = centre + x * (r.getWidth() * 0.5f - 2.0f);
        g.setColour (findColour (accentBrightId, true));
        g.fillRect (Rectangle<float>::leftTopRightBottom (jmin (centre, end) - 0.5f, r.getY() + 2.0f, jmax (centre, end) + 0.5f, r.getBottom() - 2.0f));
    }
}
}
