#include "FxPage.h"
#include "../MatrixControls.h"

namespace penta
{
using namespace juce;

String fxGroup (int i)
{
    const auto t = static_cast<FxType> (i);
    if (t == FxType::off) return {};
    if (t <= FxType::warpReverb) return "Reverbs";
    if (t <= FxType::grainDelay) return "Delays";
    if (t <= FxType::flanger || t == FxType::comb) return "Modulation";
    if (t <= FxType::bitCrusher) return "Drive";
    if (t <= FxType::spectral) return "Frequency";
    return "Tools";
}

FxKnob::FxKnob (State& s, const String& id, int k) : index (k), slider (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow), attachment (s, id, slider)
{
    setComponentID (id);
    label.setFont (font (14.0f, true));
    label.setColour (Label::textColourId, colours::dim);
    label.setJustificationType (Justification::centred);
    label.setBorderSize ({ 0, 0, 0, 0 });
    label.setMinimumHorizontalScale (0.7f);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);
    addAndMakeVisible (slider);
    slider.textFromValueFunction = [this] (double v)
    {
        const auto& c = fxInfo (type).control[index];
        return c.name != nullptr ? c.textAt (static_cast<float> (v)) : String ("-");
    };
    slider.valueFromTextFunction = [this] (const String& t)
    {
        const auto& c = fxInfo (type).control[index];
        float v = t.getFloatValue();
        if (c.unit == FxUnit::percent || c.unit == FxUnit::signedPercent) v *= 0.01f;
        if (c.unit == FxUnit::hertz && t.containsIgnoreCase ("k")) v *= 1000.0f;
        if ((c.unit == FxUnit::seconds || c.unit == FxUnit::secondsLinear) && t.containsIgnoreCase ("ms")) v *= 0.001f;
        return static_cast<double> (c.positionOf (v));
    };
    show (FxType::off);
}

void FxKnob::show (FxType t)
{
    type = t;
    const auto& c = fxInfo (t).control[index];
    const bool used = c.name != nullptr;
    label.setText (used ? c.name : "", dontSendNotification);
    slider.setEnabled (used);
    slider.setAlpha (used ? 1.0f : 0.25f);
    slider.setTitle (used ? c.name : "Not used");
    slider.setDoubleClickReturnValue (true, static_cast<double> (used ? c.positionOf (c.standard) : 0.5f));
    slider.updateText();
}

void FxKnob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (16));
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, jmin (90, getWidth() - 4), 20);
    slider.setBounds (r);
}

//==============================================================================
FxRack::Slot::Slot (State& s, int rack, int i)
    : mix (s, ids::fx (rack, i, fxp::mix), "Mix of effect " + String (i + 1)), stereo (s, ids::fx (rack, i, fxp::stereo), "Part of the sound for effect " + String (i + 1))
{
    type.setComponentID (ids::fx (rack, i, fxp::type));
    type.setTitle ("Effect " + String (i + 1));
    earlier.setTooltip ("Move this effect one place earlier");
    later.setTooltip ("Move this effect one place later");
    for (int k = 0; k < kNumFxControls; ++k) knobs.add (new FxKnob (s, ids::fx (rack, i, fxp::c1 + k), k));
}

FxRack::FxRack (State& s, EditorContext& c, int r)
    : Panel (r == 0 ? "LAYER A  /  EFFECTS" : r == 1 ? "LAYER B  /  EFFECTS" : "MASTER EFFECTS, BOTH LAYERS"), state (s), context (c), rack (r)
{
    for (int i = 0; i < kNumFxSlots; ++i)
    {
        auto* x = slots.add (new Slot (s, r, i));
        for (Component* k : std::initializer_list<Component*> { &x->type, &x->earlier, &x->later, &x->mix, &x->stereo }) addAndMakeVisible (k);
        for (auto* k : x->knobs) addAndMakeVisible (k);
        x->type.onClick = [this, i] { choose (i); };
        x->earlier.onClick = [this, i] { swap (i, i - 1); };
        x->later.onClick = [this, i] { swap (i, i + 1); };
        x->earlier.setEnabled (i > 0);
        x->later.setEnabled (i + 1 < kNumFxSlots);
    }
    refresh();
}

void FxRack::put (int slot, int parameter, float position)
{
    auto* p = state.getParameter (ids::fx (rack, slot, parameter));
    p->beginChangeGesture();
    p->setValueNotifyingHost (position);
    p->endChangeGesture();
}

void FxRack::choose (int i)
{
    const int now = currentChoice (state, ids::fx (rack, i, fxp::type));
    const Component::SafePointer<FxRack> safe (this);
    MenuChoice::buildMenu (fxNames(), fxGroup, now).showMenuAsync (PopupMenu::Options().withTargetComponent (slots[i]->type), [safe, i, now] (int result)
    {
        if (safe == nullptr || result <= 0 || result - 1 == now) return;
        const auto chosen = static_cast<FxType> (result - 1);
        const auto& info = fxInfo (chosen);
        const ParameterUndo::Group step (safe->context.undo, "Effect");
        auto* type = safe->state.getParameter (ids::fx (safe->rack, i, fxp::type));
        safe->put (i, fxp::type, type->convertTo0to1 (static_cast<float> (result - 1)));
        if (chosen == FxType::off) return; // the settings stay, in case it comes back
        safe->put (i, fxp::mix, info.standardMix);
        for (int k = 0; k < kNumFxControls; ++k)
            if (info.control[k].name != nullptr) safe->put (i, fxp::c1 + k, info.control[k].positionOf (info.control[k].standard));
    });
}

void FxRack::swap (int i, int other)
{
    if (other < 0 || other >= kNumFxSlots) return;
    const ParameterUndo::Group step (context.undo, "Move effect");
    for (int p = 0; p < fxp::count; ++p)
    {
        const float a = state.getParameter (ids::fx (rack, i, p))->getValue(), b = state.getParameter (ids::fx (rack, other, p))->getValue();
        put (i, p, b);
        put (other, p, a);
    }
}

void FxRack::refresh()
{
    for (int i = 0; i < kNumFxSlots; ++i)
    {
        auto& s = *slots[i];
        const int type = currentChoice (state, ids::fx (rack, i, fxp::type));
        if (type == s.shown) continue;
        s.shown = type;
        s.type.setButtonText (type == 0 ? "Choose an effect" : String (fxInfo (static_cast<FxType> (type)).name));
        s.type.setToggleState (type != 0, dontSendNotification);
        for (auto* k : s.knobs) k->show (static_cast<FxType> (type));
        s.mix.setEnabled (type != 0);
        s.stereo.setEnabled (type != 0);
    }
}

void FxRack::paint (Graphics& g)
{
    Panel::paint (g);
    for (int i = 0; i < kNumFxSlots; ++i)
    {
        const auto a = slots[i]->area.toFloat();
        g.setColour (Colour (0xff25292d));
        g.fillRoundedRectangle (a, 4.0f);
        g.setColour (colours::panelEdge);
        g.drawRoundedRectangle (a, 4.0f, 1.0f);
    }
}

void FxRack::resized()
{
    constexpr int gap = 10;
    const auto r = content();
    for (int i = 0; i < kNumFxSlots; ++i)
    {
        auto& s = *slots[i];
        const int x0 = (r.getWidth() + gap) * i / kNumFxSlots, x1 = (r.getWidth() + gap) * (i + 1) / kNumFxSlots - gap;
        s.area = { r.getX() + x0, r.getY(), x1 - x0, r.getHeight() };
        auto a = s.area.reduced (8);
        auto top = a.removeFromTop (30);
        s.earlier.setBounds (top.removeFromLeft (28));
        s.later.setBounds (top.removeFromRight (28));
        s.type.setBounds (top.reduced (6, 0));
        auto bottom = a.removeFromBottom (28);
        s.stereo.setBounds (bottom.removeFromRight (92));
        bottom.removeFromRight (6);
        s.mix.setBounds (bottom);
        a.removeFromTop (6);
        a.removeFromBottom (4);
        const int height = a.getHeight() / 2;
        layoutRow (a.removeFromTop (height), { s.knobs[0], s.knobs[1], s.knobs[2] });
        layoutRow (a, { s.knobs[3], s.knobs[4], s.knobs[5] });
    }
}

FxPage::FxPage (State& s, int l, EditorContext& c) : LayerView (s, l), own (s, c, l), master (s, c, 2)
{
    addAndMakeVisible (own);
    addAndMakeVisible (master);
}

void FxPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    own.setBounds (r.removeFromTop ((r.getHeight() - gap) / 2));
    r.removeFromTop (gap);
    master.setBounds (r);
}
}
