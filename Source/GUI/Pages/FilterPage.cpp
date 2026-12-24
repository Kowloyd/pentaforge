#include "FilterPage.h"
#include "../../Filters/Filter.h"

namespace penta
{
using namespace juce;
namespace
{
String title (int l, const String& t) { return String (l == 0 ? "LAYER A  /  " : "LAYER B  /  ") + t; }
struct Item { int parameter; const char* caption; };
constexpr Item kKnobs[] { { flt::cutoff, "CUTOFF" }, { flt::resonance, "RESONANCE" }, { flt::drive, "DRIVE" }, { flt::morph, "MORPH" },
                          { flt::envAmount, "ENV AMOUNT" }, { flt::modAmount, "MOD AMOUNT" }, { flt::keyTrack, "KEY TRACK" },
                          { flt::input, "INPUT" }, { flt::output, "OUTPUT" } };
constexpr int kMorph = 3, kNumKnobs = 9;
}

FilterPage::Column::Column (State& s, int l, int f)
    : Panel ("FILTER " + String (f + 1)), modelID (ids::filter (l, f, flt::mode)), model (s, modelID, "Model of filter " + String (f + 1)),
      envelope (s, ids::filter (l, f, flt::envSource), "Envelope of filter " + String (f + 1))
{
    for (Component* c : std::initializer_list<Component*> { &model, &envelope, &envelopeTitle }) addAndMakeVisible (c);
    for (const auto& k : kKnobs) addAndMakeVisible (knobs.add (new Knob (s, ids::filter (l, f, k.parameter), k.caption)));
    envelopeTitle.setText ("ENVELOPE", dontSendNotification);
    envelopeTitle.setFont (font (16.0f, true));
    envelopeTitle.setColour (Label::textColourId, colours::dim);
    envelopeTitle.setBorderSize ({ 0, 0, 0, 0 });
}

void FilterPage::Column::refresh (State& s)
{
    const auto m = static_cast<FilterModel> (currentChoice (s, modelID));
    const bool on = m != FilterModel::off;
    for (int i = 0; i < kNumKnobs; ++i) knobs[i]->setEnabled (on && (i != kMorph || Filter::usesMorph (m)));
    knobs[kMorph]->setCaption (m == FilterModel::formant ? "VOWEL" : m == FilterModel::comb ? "DAMPING" : "MORPH");
    envelope.setEnabled (on);
    envelopeTitle.setAlpha (on ? 1.0f : 0.45f);
}

void FilterPage::Column::resized()
{
    auto r = content();
    model.setBounds (r.removeFromTop (34));
    r.removeFromTop (12);
    const int row = (r.getHeight() - 24) / 3;
    layoutRow (r.removeFromTop (row), { knobs[0], knobs[1], knobs[2], knobs[3] });
    r.removeFromTop (12);
    layoutRow (r.removeFromTop (row), { knobs[7], knobs[8], knobs[6], knobs[5] });
    r.removeFromTop (12);
    knobs[4]->setBounds (r.removeFromLeft (r.getWidth() / 4));
    r.removeFromLeft (16);
    r = r.withSizeKeepingCentre (r.getWidth(), 60);
    envelopeTitle.setBounds (r.removeFromTop (24));
    envelope.setBounds (r.removeFromTop (34).withWidth (200));
}

FilterPage::FilterPage (State& s, int l) : LayerView (s, l), top (title (l, "FILTERS")), response (s, l), routing (s, ids::filterRouting (l))
{
    showIn (*this, { &top });
    showIn (top, { &response, &routing });
    for (int f = 0; f < kNumFilters; ++f) addAndMakeVisible (columns.add (new Column (s, l, f)));
    refresh();
}

void FilterPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    top.setBounds (r.removeFromTop (262));
    r.removeFromTop (gap);
    for (int f = 0; f < kNumFilters; ++f)
    {
        const int x0 = (r.getWidth() + gap) * f / kNumFilters, x1 = (r.getWidth() + gap) * (f + 1) / kNumFilters - gap;
        columns[f]->setBounds (r.getX() + x0, r.getY(), x1 - x0, r.getHeight());
    }
    routing.setBounds (top.getWidth() - 18 - 480, 10, 480, 32);
    response.setBounds (top.content().withTrimmedTop (2));
}
}
