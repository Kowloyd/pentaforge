#include "ModulationPage.h"

namespace penta
{
using namespace juce;
namespace { String title (int l, const char* t) { return String (l == 0 ? "LAYER A  /  " : "LAYER B  /  ") + t; } }

ModulationPage::Slot::Slot (State& s, int l, int i)
    : source (s, ids::mod (l, i, ids::Slot::source), "Source " + String (i + 1)),
      destination (s, ids::mod (l, i, ids::Slot::destination), "Destination " + String (i + 1)),
      amount (s, ids::mod (l, i, ids::Slot::amount), "Amount " + String (i + 1))
{
    number.setText (String (i + 1), dontSendNotification);
    number.setFont (font (18.0f, true));
    number.setColour (Label::textColourId, colours::dim);
}

ModulationPage::ModulationPage (State& s, int l)
    : LayerView (s, l), envPanel (title (l, "MOD ENVELOPE")), lfoPanel (title (l, "LFO 1")), matrix (title (l, "MODULATION SLOTS")),
      curve (s, l, EnvelopeDisplay::Which::mod), wave (s, l),
      attack (s, ids::modEnv (l, env::attack), "ATTACK"), decay (s, ids::modEnv (l, env::decay), "DECAY"),
      sustain (s, ids::modEnv (l, env::sustain), "SUSTAIN"), release (s, ids::modEnv (l, env::release), "RELEASE"),
      rate (s, ids::lfo (l, lfo::rate), "RATE"), shape (s, ids::lfo (l, lfo::shape)), start (s, ids::lfo (l, lfo::retrigger))
{
    showIn (*this, { &envPanel, &lfoPanel, &matrix });
    showIn (envPanel, { &curve, &attack, &decay, &sustain, &release });
    showIn (lfoPanel, { &wave, &shape, &rate, &start, &startTitle });
    startTitle.setText ("START", dontSendNotification);
    const char* names[] { "SOURCE", "DESTINATION", "AMOUNT" };
    for (int i = 0; i < 3; ++i) { headings[i].setText (names[i], dontSendNotification); matrix.addAndMakeVisible (headings[i]); }
    for (auto* h : { &startTitle, &headings[0], &headings[1], &headings[2] })
    {
        h->setFont (font (16.0f, true));
        h->setColour (Label::textColourId, colours::dim);
        h->setBorderSize ({ 0, 0, 0, 0 });
    }
    for (int i = 0; i < kNumModSlots; ++i)
    {
        auto* x = slots.add (new Slot (s, l, i));
        showIn (matrix, { &x->number, &x->source, &x->destination, &x->amount });
    }
    refresh();
}

void ModulationPage::refresh()
{
    for (int i = 0; i < slots.size(); ++i)
        slots[i]->amount.setEnabled (currentChoice (state, ids::mod (layer, i, ids::Slot::source)) != 0
                                     && currentChoice (state, ids::mod (layer, i, ids::Slot::destination)) != 0);
}

void ModulationPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    auto left = r.removeFromLeft (600);
    r.removeFromLeft (gap);
    matrix.setBounds (r);
    envPanel.setBounds (left.removeFromTop ((left.getHeight() - gap) / 2));
    left.removeFromTop (gap);
    lfoPanel.setBounds (left);

    auto e = envPanel.content();
    layoutRow (e.removeFromBottom (132), { &attack, &decay, &sustain, &release });
    e.removeFromBottom (10);
    curve.setBounds (e);

    auto l = lfoPanel.content();
    auto bottom = l.removeFromBottom (132);
    rate.setBounds (bottom.removeFromLeft (150));
    bottom.removeFromLeft (20);
    bottom = bottom.withSizeKeepingCentre (bottom.getWidth(), 66);
    startTitle.setBounds (bottom.removeFromTop (24));
    start.setBounds (bottom.removeFromTop (38));
    l.removeFromBottom (10);
    shape.setBounds (l.removeFromBottom (38));
    l.removeFromBottom (10);
    wave.setBounds (l);

    auto m = matrix.content();
    constexpr int xs[] { 0, 36, 270, 560 };
    auto head = m.removeFromTop (28);
    for (int i = 0; i < 3; ++i) headings[i].setBounds (head.withX (head.getX() + xs[i + 1]).withWidth (200));
    const int row = m.getHeight() / kNumModSlots;
    for (int i = 0; i < slots.size(); ++i)
    {
        auto a = m.removeFromTop (row).withSizeKeepingCentre (m.getWidth(), 36);
        auto& s = *slots[i];
        const auto part = [&a] (int x0, int x1) { return Rectangle<int> (a.getX() + x0, a.getY(), x1 - x0, a.getHeight()); };
        s.number.setBounds (part (xs[0], xs[1]));
        s.source.setBounds (part (xs[1], xs[2] - 14));
        s.destination.setBounds (part (xs[2], xs[3] - 14));
        s.amount.setBounds (part (xs[3], a.getWidth()));
    }
}
}
