#include "LayersPage.h"
#include "../../Core/ParameterManager.h"

namespace penta
{
using namespace juce;
namespace
{
struct Item { int parameter; const char* caption; };
constexpr Item kKnobs[] { { layer::volume, "VOLUME" }, { layer::pan, "PAN" }, { layer::octave, "OCTAVE" }, { layer::transpose, "TRANSPOSE" }, { layer::detune, "DETUNE" },
                          { layer::keyLow, "LOWEST KEY" }, { layer::keyHigh, "HIGHEST KEY" }, { layer::velocityLow, "VELOCITY FROM" }, { layer::velocityHigh, "VELOCITY TO" }, { layer::channel, "MIDI CHANNEL" } };
}

LayersPage::Column::Column (State& s, int l) : Panel (l == 0 ? "LAYER A" : "LAYER B")
{
    setLayerAccent (*this, l);
    for (const auto& k : kKnobs) addAndMakeVisible (knobs.add (new Knob (s, ids::layer (l, k.parameter), k.caption)));
}

void LayersPage::Column::resized()
{
    auto r = content();
    auto first = r.removeFromTop (r.getHeight() / 2);
    for (auto* area : { &first, &r }) *area = area->withSizeKeepingCentre (area->getWidth(), 150);
    layoutRow (first, { knobs[0], knobs[1], knobs[2], knobs[3], knobs[4] });
    layoutRow (r, { knobs[5], knobs[6], knobs[7], knobs[8], knobs[9] });
}

LayersPage::LayersPage (State& s)
    : state (s), mode (s, ids::global (global::mode)), voices (s, ids::global (global::voicesA), "VOICES FOR A"),
      balance (s, ids::global (global::balance), "BALANCE"), a (s, 0), b (s, 1)
{
    for (Component* c : std::initializer_list<Component*> { &top, &a, &b }) addAndMakeVisible (c);
    for (Component* c : std::initializer_list<Component*> { &mode, &voices, &balance, &summary }) top.addAndMakeVisible (c);
    summary.setFont (font (18.0f));
    summary.setColour (Label::textColourId, colours::dim);
    summary.setBorderSize ({ 0, 0, 0, 0 });
    timerCallback();
    startTimerHz (15);
}

void LayersPage::timerCallback()
{
    const bool dual = currentChoice (state, ids::global (global::mode)) == 1;
    const int total = jmax (dual ? 2 : 1, currentChoice (state, ids::global (global::polyphony)));
    const int first = jlimit (1, jmax (1, total - 1), currentChoice (state, ids::global (global::voicesA)));
    for (Component* c : std::initializer_list<Component*> { &voices, &balance }) c->setEnabled (dual);
    for (auto* k : b.knobs) k->setEnabled (dual);
    summary.setText (dual ? "Both layers play: " + String (first) + " voices for A, " + String (total - first) + " for B"
                          : "Layer A plays with all " + String (total) + " voices. Choose Dual to add Layer B.", dontSendNotification);
}

void LayersPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    top.setBounds (r.removeFromTop (210));
    r.removeFromTop (gap);
    a.setBounds (r.removeFromLeft ((r.getWidth() - gap) / 2));
    r.removeFromLeft (gap);
    b.setBounds (r);

    auto t = top.content();
    balance.setBounds (t.removeFromRight (170));
    voices.setBounds (t.removeFromRight (170));
    t = t.withSizeKeepingCentre (t.getWidth(), 90);
    mode.setBounds (t.removeFromTop (44).withWidth (360));
    summary.setBounds (t.removeFromBottom (30));
}
}
