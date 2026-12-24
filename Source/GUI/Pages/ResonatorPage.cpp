#include "ResonatorPage.h"

namespace penta
{
using namespace juce;
namespace
{
struct Item { int parameter; const char* caption; };
constexpr Item kStrike[] { { osc::rsExcitation, "EXCITATION" }, { osc::rsHardness, "HARDNESS" }, { osc::rsPosition, "POSITION" }, { osc::rsFeedback, "FEEDBACK" } };
constexpr Item kBody[] { { osc::rsDecay, "DECAY" }, { osc::rsDamping, "DAMPING" }, { osc::rsMaterial, "MATERIAL" }, { osc::rsInharmonicity, "INHARMONIC" },
                         { osc::rsDensity, "DENSITY" }, { osc::rsSpread, "SPREAD" }, { osc::rsResonance, "RESONANCE" } };
}

ResonatorPage::Controls::Controls (State& s, int l, int o)
    : model (s, ids::osc (l, o, osc::rsModel)), exciter (s, ids::osc (l, o, osc::rsExciter))
{
    addAndMakeVisible (exciterPanel);
    addAndMakeVisible (bodyPanel);
    exciterPanel.addAndMakeVisible (exciter);
    bodyPanel.addAndMakeVisible (model);
    for (const auto& k : kStrike) exciterPanel.addAndMakeVisible (strike.add (new Knob (s, ids::osc (l, o, k.parameter), k.caption)));
    for (const auto& k : kBody) bodyPanel.addAndMakeVisible (body.add (new Knob (s, ids::osc (l, o, k.parameter), k.caption)));
}

void ResonatorPage::Controls::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    exciterPanel.setBounds (r.removeFromLeft ((r.getWidth() - gap) * 2 / 5));
    r.removeFromLeft (gap);
    bodyPanel.setBounds (r);

    auto e = exciterPanel.content();
    exciter.setBounds (e.removeFromTop (38));
    layoutRow (e.withSizeKeepingCentre (e.getWidth(), 150), { strike[0], strike[1], strike[2], strike[3] });
    auto b = bodyPanel.content();
    model.setBounds (b.removeFromTop (38));
    layoutRow (b.withSizeKeepingCentre (b.getWidth(), 150), { body[0], body[1], body[2], body[3], body[4], body[5], body[6] });
}

ResonatorPage::ResonatorPage (State& s, int l, EditorContext&)
    : LayerView (s, l), display (String (l == 0 ? "LAYER A" : "LAYER B") + "  /  RESONANCES"), modes (s, l)
{
    addAndMakeVisible (display);
    showIn (display, { &modes, &hint });
    for (int o = 0; o < kNumOscs; ++o)
    {
        oscButtons[o].setButtonText ("OSC " + String (o + 1));
        oscButtons[o].onClick = [this, o] { showOscillator (o); };
        display.addAndMakeVisible (oscButtons[o]);
        addChildComponent (controls.add (new Controls (s, l, o)));
    }
    hint.setFont (font (15.0f));
    hint.setColour (Label::textColourId, colours::dim);
    hint.setBorderSize ({ 0, 0, 0, 0 });
    showOscillator (0);
}

void ResonatorPage::showOscillator (int o)
{
    oscillator = o;
    modes.setOscillator (o);
    for (int i = 0; i < kNumOscs; ++i)
    {
        oscButtons[i].setToggleState (i == o, dontSendNotification);
        controls[i]->setVisible (i == o);
    }
    refresh();
}

void ResonatorPage::refresh()
{
    const auto now = [this] (int p) { return currentChoice (state, ids::osc (layer, oscillator, p)); };
    const auto exciter = static_cast<Exciter> (now (osc::rsExciter));
    controls[oscillator]->strike[1]->setEnabled (exciter != Exciter::bow && exciter != Exciter::input); // hardness is about a single strike

    const bool active = now (osc::engine) == static_cast<int> (EngineType::resonator);
    hint.setText (! active ? "This oscillator uses another engine. Choose RESONATOR for it on the OSC page."
                  : exciter == Exciter::input ? "Waiting for another oscillator: connect one with Feed on the MAIN page."
                                              : "Another oscillator can excite this one too: connect it with Feed on the MAIN page.", dontSendNotification);
}

void ResonatorPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    auto bottom = r.removeFromBottom (270);
    r.removeFromBottom (gap);
    display.setBounds (r);
    for (auto* c : controls) c->setBounds (bottom);

    auto d = display.content();
    auto top = d.removeFromTop (32);
    for (auto& b : oscButtons) b.setBounds (top.removeFromLeft (110).withTrimmedRight (6));
    top.removeFromLeft (12);
    hint.setBounds (top);
    d.removeFromTop (10);
    modes.setBounds (d);
}
}
