#include "ModulationPage.h"

namespace penta
{
using namespace juce;
namespace
{
String title (int l, const char* t) { return String (l == 0 ? "LAYER A  /  " : "LAYER B  /  ") + t; }
struct Item { int parameter; const char* caption; };
constexpr Item kEnvKnobs[] { { env::attack, "ATTACK" }, { env::hold, "HOLD" }, { env::decay, "DECAY" }, { env::sustain, "SUSTAIN" }, { env::release, "RELEASE" }, { env::curve, "CURVE" }, { env::velocity, "VELOCITY" } };
constexpr Item kLfoKnobs[] { { lfo::rate, "RATE" }, { lfo::phase, "PHASE" }, { lfo::delay, "DELAY" }, { lfo::fade, "FADE IN" }, { lfo::smooth, "SMOOTHING" } };
constexpr int kKnobRow = 126, kSide = 300; // width of the column with choices
}

ModulationPage::EnvelopeControls::EnvelopeControls (State& s, int l, int e) : type (s, ids::env (l, e, env::type)), loop (s, ids::env (l, e, env::loop), "LOOP")
{
    setInterceptsMouseClicks (false, true);
    for (const auto& k : kEnvKnobs) addAndMakeVisible (knobs.add (new Knob (s, ids::env (l, e, k.parameter), k.caption)));
    addAndMakeVisible (type);
    addAndMakeVisible (loop);
}
void ModulationPage::EnvelopeControls::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (34);
    loop.setBounds (head.removeFromRight (90));
    head.removeFromRight (10);
    type.setBounds (head.removeFromRight (200));
    layoutRow (r.removeFromBottom (kKnobRow), { knobs[0], knobs[1], knobs[2], knobs[3], knobs[4], knobs[5], knobs[6] });
}

ModulationPage::LfoControls::LfoControls (State& s, int l, int i)
    : shape (s, ids::lfo (l, i, lfo::shape), "Shape"), sync (s, ids::lfo (l, i, lfo::sync), "Sync"), start (s, ids::lfo (l, i, lfo::retrigger), "Start"), run (s, ids::lfo (l, i, lfo::oneShot), "Run")
{
    setInterceptsMouseClicks (false, true);
    for (const auto& k : kLfoKnobs) addAndMakeVisible (knobs.add (new Knob (s, ids::lfo (l, i, k.parameter), k.caption)));
    for (auto* c : { &shape, &sync, &start, &run }) addAndMakeVisible (c);
    const char* names[] { "SHAPE", "SYNC", "START", "RUN" };
    for (int k = 0; k < 4; ++k)
    {
        titles[k].setText (names[k], dontSendNotification);
        titles[k].setFont (font (16.0f, true));
        titles[k].setColour (Label::textColourId, colours::dim);
        titles[k].setBorderSize ({ 0, 0, 0, 0 });
        addAndMakeVisible (titles[k]);
    }
}
void ModulationPage::LfoControls::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (44);
    auto side = r.removeFromRight (kSide);
    Choice* list[] { &shape, &sync, &start, &run };
    const int row = side.getHeight() / 4;
    for (int k = 0; k < 4; ++k)
    {
        auto line = side.removeFromTop (row).withSizeKeepingCentre (kSide, 34);
        titles[k].setBounds (line.removeFromLeft (80));
        list[k]->setBounds (line);
    }
    r.removeFromRight (20);
    layoutRow (r.removeFromBottom (kKnobRow), { knobs[0], knobs[1], knobs[2], knobs[3], knobs[4] });
}

ModulationPage::ModulationPage (State& s, int l, EditorContext& c)
    : LayerView (s, l), envPanel (title (l, "ENVELOPES")), lfoPanel (title (l, "LFOS")), curve (s, c, l, 0), wave (s, c, l)
{
    showIn (*this, { &envPanel, &lfoPanel });
    showIn (envPanel, { &curve, &hint });
    showIn (lfoPanel, { &wave });
    for (int e = 0; e < kNumEnvelopes; ++e)
    {
        envButtons[e].setButtonText (e == 0 ? "1  VOLUME" : String (e + 1));
        envButtons[e].onClick = [this, e] { showEnvelope (e); };
        envPanel.addChildComponent (envelopes.add (new EnvelopeControls (s, l, e)));
        envPanel.addAndMakeVisible (envButtons[e]);
    }
    for (int i = 0; i < kNumLfos; ++i)
    {
        lfoButtons[i].setButtonText (String (i + 1));
        lfoButtons[i].onClick = [this, i] { showLfo (i); };
        lfoPanel.addChildComponent (lfos.add (new LfoControls (s, l, i)));
        lfoPanel.addAndMakeVisible (lfoButtons[i]);
    }
    hint.setFont (font (15.0f));
    hint.setColour (Label::textColourId, colours::dim);
    hint.setBorderSize ({ 0, 0, 0, 0 });
    hint.setMinimumHorizontalScale (0.75f);
    showEnvelope (0);
    showLfo (0);
}

void ModulationPage::showEnvelope (int e)
{
    envelope = e;
    curve.setEnvelope (e);
    for (int i = 0; i < kNumEnvelopes; ++i) { envelopes[i]->setVisible (i == e); envButtons[i].setToggleState (i == e, dontSendNotification); }
    refresh();
}
void ModulationPage::showLfo (int l)
{
    lfo = l;
    wave.setLfo (l);
    for (int i = 0; i < kNumLfos; ++i) { lfos[i]->setVisible (i == l); lfoButtons[i].setToggleState (i == l, dontSendNotification); }
    refresh();
}

void ModulationPage::refresh()
{
    const bool points = currentChoice (state, ids::env (layer, envelope, env::type)) == 1;
    for (int i = 0; i < 6; ++i) envelopes[envelope]->knobs[i]->setEnabled (! points); // the points have times and curves of their own
    hint.setText (points ? "Drag points and lines. Double-click adds or removes a point, right-click sets sustain and loop. Used from the next note." : "Drag the circles, or use the knobs.", dontSendNotification);
    const bool each = currentChoice (state, ids::lfo (layer, lfo, lfo::retrigger)) == 1;
    lfos[lfo]->run.setEnabled (each); // a free LFO never ends
    lfos[lfo]->knobs[0]->setEnabled (currentChoice (state, ids::lfo (layer, lfo, lfo::sync)) == 0);
}

void ModulationPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    envPanel.setBounds (r.removeFromTop ((r.getHeight() - gap) / 2));
    r.removeFromTop (gap);
    lfoPanel.setBounds (r);

    auto e = envPanel.content();
    for (auto* c : envelopes) c->setBounds (e);
    auto head = e.removeFromTop (34);
    for (int i = 0; i < kNumEnvelopes; ++i) envButtons[i].setBounds (head.removeFromLeft (i == 0 ? 120 : 52).withTrimmedRight (6));
    head.removeFromLeft (10);
    hint.setBounds (head.withTrimmedRight (310));
    e.removeFromTop (10);
    e.removeFromBottom (kKnobRow + 8);
    curve.setBounds (e);

    auto l = lfoPanel.content();
    for (auto* c : lfos) c->setBounds (l);
    head = l.removeFromTop (34);
    for (auto& b : lfoButtons) b.setBounds (head.removeFromLeft (52).withTrimmedRight (6));
    l.removeFromTop (10);
    l.removeFromRight (kSide + 20);
    l.removeFromBottom (kKnobRow + 8);
    wave.setBounds (l);
}
}
