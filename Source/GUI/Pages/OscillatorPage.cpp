#include "OscillatorPage.h"

namespace penta
{
using namespace juce;
namespace
{
struct Item { int parameter; const char* caption; };
constexpr Item kKnobs[] { { osc::octave, "OCTAVE" }, { osc::semi, "SEMITONE" }, { osc::fine, "FINE" }, { osc::phase, "PHASE" },
                          { osc::width, "WIDTH" }, { osc::sub, "SUB" }, { osc::noise, "NOISE" }, { osc::drift, "DRIFT" },
                          { osc::unison, "UNISON" }, { osc::detune, "DETUNE" }, { osc::spread, "SPREAD" }, { osc::drive, "DRIVE" },
                          { osc::level, "LEVEL" }, { osc::pan, "PAN" } };
constexpr int kDetails = 12; // the last two sit beside the output switch
}

OscillatorPage::Strip::Strip (State& s, int l, int o)
    : Panel (String (l == 0 ? "LAYER A" : "LAYER B") + "  /  OSCILLATOR " + String (o + 1)),
      display (s, l, o), wave (s, ids::osc (l, o, osc::wave)), shaper (s, ids::osc (l, o, osc::shaper)), output (s, ids::osc (l, o, osc::output))
{
    for (const auto& k : kKnobs) addAndMakeVisible (knobs.add (new Knob (s, ids::osc (l, o, k.parameter), k.caption)));
    for (Component* c : std::initializer_list<Component*> { &display, &wave, &shaper, &output, &shaperTitle, &outputTitle }) addAndMakeVisible (c);
    shaperTitle.setText ("SHAPER", dontSendNotification);
    outputTitle.setText ("OUTPUT", dontSendNotification);
    for (auto* t : { &shaperTitle, &outputTitle })
    {
        t->setFont (font (16.0f, true));
        t->setColour (Label::textColourId, colours::dim);
        t->setBorderSize ({ 0, 0, 0, 0 });
    }
}

void OscillatorPage::Strip::resized()
{
    auto r = content();
    display.setBounds (r.removeFromTop (92));
    r.removeFromTop (8);
    wave.setBounds (r.removeFromTop (34));
    r.removeFromTop (8);
    constexpr int row = 118;
    for (int i = 0; i < kDetails; i += 4)
        layoutRow (r.removeFromTop (row), { knobs[i], knobs[i + 1], knobs[i + 2], knobs[i + 3] });
    r.removeFromTop (4);
    shaperTitle.setBounds (r.removeFromTop (20));
    shaper.setBounds (r.removeFromTop (34));
    r.removeFromTop (8);
    const int cell = r.getWidth() / 4;
    knobs[kDetails]->setBounds (r.getX() + 2 * cell, r.getY(), cell, jmin (row, r.getHeight()));
    knobs[kDetails + 1]->setBounds (r.getX() + 3 * cell, r.getY(), cell, jmin (row, r.getHeight()));
    auto left = r.withWidth (2 * cell - 12);
    outputTitle.setBounds (left.removeFromTop (20));
    output.setBounds (left.removeFromTop (34));
}

void OscillatorPage::Strip::refresh (State& s, int l, int o)
{
    const auto now = [&] (int p) { return currentChoice (s, ids::osc (l, o, p)); };
    for (int i = 0; i < knobs.size(); ++i)
    {
        const int p = kKnobs[i].parameter;
        if (p == osc::width) knobs[i]->setEnabled (now (osc::wave) == static_cast<int> (Wave::pulse));
        if (p == osc::detune || p == osc::spread) knobs[i]->setEnabled (now (osc::unison) > 1);
        if (p == osc::drive) knobs[i]->setEnabled (now (osc::shaper) != 0);
    }
}

OscillatorPage::OscillatorPage (State& s, int l) : LayerView (s, l)
{
    for (int o = 0; o < kNumOscs; ++o) addAndMakeVisible (strips.add (new Strip (s, l, o)));
    refresh();
}

void OscillatorPage::refresh() { for (int o = 0; o < kNumOscs; ++o) strips[o]->refresh (state, layer, o); }

void OscillatorPage::resized()
{
    constexpr int gap = 12;
    const int w = (getWidth() - 2 * gap) / 3;
    for (int o = 0; o < kNumOscs; ++o) strips[o]->setBounds (o * (w + gap), 0, w, getHeight());
}
}
