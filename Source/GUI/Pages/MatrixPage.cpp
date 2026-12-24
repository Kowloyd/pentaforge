#include "MatrixPage.h"
#include "../../Modulation/ModMatrix.h"

namespace penta
{
using namespace juce;
namespace { constexpr int kWidths[] { 56, 30, 190, 320, 360, 140, 130, 0 }; } // the last column takes the rest

MatrixPage::Row::Row (State& s, int l, int i)
    : on (s, ids::mod (l, i, slot::on), "ON"), source (s, ids::mod (l, i, slot::source), "Source " + String (i + 1), mod::sourceGroup),
      destination (s, ids::mod (l, i, slot::destination), "Destination " + String (i + 1), mod::destinationGroup),
      amount (s, ids::mod (l, i, slot::amount), "Amount " + String (i + 1)), polarity (s, ids::mod (l, i, slot::polarity), "Polarity " + String (i + 1)),
      curve (s, ids::mod (l, i, slot::curve), "Curve " + String (i + 1)), lag (s, ids::mod (l, i, slot::lag), "Lag " + String (i + 1))
{
    number.setText (String (i + 1), dontSendNotification);
    number.setFont (font (18.0f, true));
    number.setColour (Label::textColourId, colours::dim);
    number.setJustificationType (Justification::centred);
    number.setBorderSize ({ 0, 0, 0, 0 });
}

MatrixPage::MatrixPage (State& s, int l) : LayerView (s, l), panel (String (l == 0 ? "LAYER A" : "LAYER B") + "  /  MODULATION MATRIX")
{
    showIn (*this, { &panel });
    const char* names[kColumns] { "", "", "SOURCE", "DESTINATION", "AMOUNT", "POLARITY", "CURVE", "LAG" };
    for (int i = 0; i < kColumns; ++i)
    {
        headings[i].setText (names[i], dontSendNotification);
        headings[i].setFont (font (16.0f, true));
        headings[i].setColour (Label::textColourId, colours::dim);
        headings[i].setBorderSize ({ 0, 0, 0, 0 });
        panel.addAndMakeVisible (headings[i]);
    }
    for (int i = 0; i < kNumModSlots; ++i)
        for (auto* c : rows.add (new Row (s, l, i))->parts()) panel.addChildComponent (c);
    for (int b = 0; b < kBanks; ++b)
    {
        banks[b].onClick = [this, b] { showBank (b); };
        panel.addAndMakeVisible (banks[b]);
    }
    showBank (0);
}

void MatrixPage::showBank (int b)
{
    bank = b;
    for (int i = 0; i < rows.size(); ++i)
        for (auto* c : rows[i]->parts()) c->setVisible (i / kRows == b);
    for (int i = 0; i < kBanks; ++i) banks[i].setToggleState (i == b, dontSendNotification);
    refresh();
}

void MatrixPage::refresh()
{
    int used[kBanks] {};
    for (int i = 0; i < rows.size(); ++i)
    {
        const bool connected = currentChoice (state, ids::mod (layer, i, slot::source)) != 0 && currentChoice (state, ids::mod (layer, i, slot::destination)) != 0;
        const bool active = connected && currentChoice (state, ids::mod (layer, i, slot::on)) == 1;
        if (connected) ++used[i / kRows];
        rows[i]->on.setEnabled (connected);
        for (Component* c : std::initializer_list<Component*> { &rows[i]->amount, &rows[i]->polarity, &rows[i]->curve, &rows[i]->lag }) c->setEnabled (active);
    }
    for (int b = 0; b < kBanks; ++b)
        banks[b].setButtonText (String (b * kRows + 1) + " - " + String ((b + 1) * kRows) + (used[b] > 0 ? "  (" + String (used[b]) + ")" : String()));
}

void MatrixPage::resized()
{
    panel.setBounds (getLocalBounds());
    auto r = panel.content();
    auto top = r.removeFromTop (36);
    for (auto& b : banks) b.setBounds (top.removeFromLeft (140).withTrimmedRight (6));
    r.removeFromTop (10);
    const auto place = [] (Rectangle<int> line, auto&& put)
    {
        for (int i = 0; i < kColumns; ++i)
        {
            put (i, i + 1 < kColumns ? line.removeFromLeft (kWidths[i]) : line);
            line.removeFromLeft (12);
        }
    };
    place (r.removeFromTop (26), [this] (int i, Rectangle<int> b) { headings[i].setBounds (b); });
    const int height = r.getHeight() / kRows;
    for (int i = 0; i < rows.size(); ++i)
    {
        const auto line = r.withTrimmedTop (height * (i % kRows)).withHeight (height).withSizeKeepingCentre (r.getWidth(), 36);
        const auto parts = rows[i]->parts();
        place (line, [&parts] (int k, Rectangle<int> b) { parts[static_cast<size_t> (k)]->setBounds (b); });
    }
}
}
