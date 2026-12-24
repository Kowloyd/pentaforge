#include "StepEditor.h"

namespace penta
{
using namespace juce;
namespace { constexpr float kButtons = 46.0f, kGap = 12.0f; }

StepEditor::StepEditor (State& s, EditorContext& c, int l) : state (s), context (c), layer (l) { startTimerHz (30); }

void StepEditor::setField (int f) { field = jlimit (1, kNumSeqFields - 1, f); repaint(); }

void StepEditor::timerCallback()
{
    if (! isShowing()) return;
    const int revision = context.sequences.getRevision(), step = context.audio.sequencerStep[layer].load (std::memory_order_relaxed), length = currentChoice (state, ids::seq (layer, seq::length));
    if (revision == shownRevision && step == shownStep && length == shownLength && cursor == shownCursor) return;
    shownRevision = revision;
    shownStep = step;
    shownLength = length;
    shownCursor = cursor;
    repaint();
}

Rectangle<float> StepEditor::button (int step) const
{
    // A little more room after every four steps
    const float group = 8.0f, w = (static_cast<float> (getWidth()) - 7.0f * group) / kNumSteps;
    return { w * static_cast<float> (step) + group * static_cast<float> (step / 4), 0.0f, w, kButtons };
}
Rectangle<float> StepEditor::bar (int step) const { return button (step).withTop (kButtons + kGap).withBottom (static_cast<float> (getHeight())); }
int StepEditor::stepAt (float x) const
{
    for (int i = 0; i < kNumSteps; ++i) if (x < button (i).getRight()) return i;
    return kNumSteps - 1;
}

void StepEditor::paint (Graphics& g)
{
    auto p = context.sequences.get (layer);
    const auto accent = findColour (accentId, true), bright = findColour (accentBrightId, true), dark = findColour (accentDarkId, true);
    const int length = currentChoice (state, ids::seq (layer, seq::length));
    const auto& range = seqField (field);
    for (int i = 0; i < kNumSteps; ++i)
    {
        const bool used = i < length, on = p.step[i].on > 0.5f, playing = i == shownStep;
        const float alpha = used ? 1.0f : 0.35f;
        const auto b = button (i).reduced (2.0f);
        g.setColour ((on ? (playing ? bright : accent) : playing ? dark : colours::well).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour ((playing || i == cursor ? bright : i % 4 == 0 ? colours::dim : colours::panelEdge).withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (b, 4.0f, i == cursor ? 3.0f : playing ? 2.0f : 1.0f);
        g.setColour ((on ? colours::background : colours::dim).withMultipliedAlpha (alpha));
        g.setFont (font (15.0f, true));
        g.drawText (String (i + 1), b, Justification::centred);

        auto area = bar (i).reduced (2.0f, 0.0f);
        const auto text = area.removeFromBottom (20.0f);
        g.setColour (colours::well.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (area, 2.0f);
        const float v = seqValue (p, field, i), zero = range.bipolar ? 0.0f : range.low;
        const auto yOf = [&] (float x) { return jmap (x, range.low, range.high, area.getBottom() - 2.0f, area.getY() + 2.0f); };
        const float y0 = yOf (zero), y1 = yOf (v);
        const bool matters = field >= SeqPattern::kStepFields || on;
        g.setColour ((playing ? bright : accent).withMultipliedAlpha (matters ? alpha : alpha * 0.4f));
        g.fillRect (Rectangle<float>::leftTopRightBottom (area.getX() + 2.0f, jmin (y0, y1) - 1.0f, area.getRight() - 2.0f, jmax (y0, y1) + 1.0f));
        if (range.bipolar)
        {
            g.setColour (colours::track);
            g.drawHorizontalLine (roundToInt (y0), area.getX(), area.getRight());
        }
        g.setColour (colours::dim.withMultipliedAlpha (alpha));
        g.setFont (font (13.0f));
        g.drawText (range.step > 0.0f ? String (roundToInt (v)) : String (roundToInt (v * 100.0f)), text, Justification::centred);
    }
}

void StepEditor::paintTo (Point<float> to, bool standard)
{
    auto p = context.sequences.get (layer);
    const int a = stepAt (last.x), b = stepAt (to.x);
    const auto area = bar (0).withTrimmedBottom (20.0f);
    const auto& range = seqField (field);
    for (int i = jmin (a, b); i <= jmax (a, b); ++i) // fast strokes leave no gaps
    {
        if (drag == Drag::buttons) { p.step[i].on = paintedState; continue; }
        const float y = a == b ? to.y : jmap (static_cast<float> (i), static_cast<float> (a), static_cast<float> (b), last.y, to.y);
        seqValue (p, field, i) = standard ? range.standard : jmap (jlimit (area.getY(), area.getBottom(), y), area.getBottom(), area.getY(), range.low, range.high);
    }
    context.sequences.set (layer, p);
    last = to;
    repaint();
}

void StepEditor::mouseDown (const MouseEvent& e)
{
    before = context.sequences.get (layer);
    last = e.position;
    drag = e.position.y < kButtons + kGap * 0.5f ? Drag::buttons : Drag::bars;
    if (drag == Drag::buttons) paintedState = before.step[stepAt (e.position.x)].on > 0.5f ? 0.0f : 1.0f;
    paintTo (e.position, e.mods.isPopupMenu());
}
void StepEditor::mouseDrag (const MouseEvent& e) { if (drag != Drag::none) paintTo (e.position, e.mods.isPopupMenu()); }
void StepEditor::mouseUp (const MouseEvent&)
{
    if (drag != Drag::none) context.undo.changeShared (context.sequences, layer, before, context.sequences.get (layer), "Steps");
    drag = Drag::none;
}
}
