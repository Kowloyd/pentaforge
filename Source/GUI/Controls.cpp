#include "Controls.h"
#include "../Randomize/ParameterLocks.h"

namespace penta
{
using namespace juce;

Knob::Knob (State& s, const String& id, const String& caption)
    : state (s), slider (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow), attachment (s, id, slider)
{
    setComponentID (id);
    slider.addMouseListener (this, false);
    label.setText (caption, dontSendNotification);
    label.setFont (font (16.0f, true));
    label.setColour (Label::textColourId, colours::dim);
    label.setJustificationType (Justification::centred);
    label.setInterceptsMouseClicks (false, false);
    slider.setTitle (caption);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, 110, 24);
    auto* p = s.getParameter (id);
    slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    addAndMakeVisible (label);
    addAndMakeVisible (slider);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (22));
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, jmin (110, getWidth() - 14), 24);
    slider.setBounds (r);
}

void Knob::mouseDown (const MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) return;
    const auto id = getComponentID();
    const bool locked = ParameterLocks::isLocked (state, id);
    PopupMenu menu;
    menu.addItem (1, "Lock against RANDOM", true, locked);
    const Component::SafePointer<Knob> safe (this);
    menu.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe, id, locked] (int result)
    {
        if (safe == nullptr || result != 1) return;
        ParameterLocks::set (safe->state, id, ! locked);
        safe->repaint();
    });
}

void Knob::paintOverChildren (Graphics& g)
{
    if (! ParameterLocks::isLocked (state, getComponentID())) return;
    g.setColour (findColour (accentBrightId, true));
    g.fillEllipse (static_cast<float> (getWidth()) - 11.0f, 7.0f, 7.0f, 7.0f);
}

void Knob::enablementChanged()
{
    slider.setEnabled (isEnabled());
    slider.setAlpha (isEnabled() ? 1.0f : 0.45f);
    label.setAlpha (isEnabled() ? 1.0f : 0.45f);
}

ChoiceRow::ChoiceRow (State& s, const String& id)
{
    setComponentID (id);
    auto* p = dynamic_cast<AudioParameterChoice*> (s.getParameter (id));
    jassert (p != nullptr);
    for (int i = 0; i < p->choices.size(); ++i)
    {
        auto* b = buttons.add (new TextButton (p->choices[i].toUpperCase()));
        b->onClick = [this, i] { attachment->setValueAsCompleteGesture (static_cast<float> (i)); };
        addAndMakeVisible (b);
    }
    attachment = std::make_unique<ParameterAttachment> (*p, [this] (float v)
    {
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState (i == roundToInt (v), dontSendNotification);
    }, s.undoManager);
    attachment->sendInitialUpdate();
}

void ChoiceRow::resized()
{
    for (int i = 0; i < buttons.size(); ++i)
    {
        const int x0 = getWidth() * i / buttons.size(), x1 = getWidth() * (i + 1) / buttons.size();
        buttons[i]->setBounds (x0, 0, x1 - x0 - (i + 1 < buttons.size() ? 6 : 0), getHeight());
    }
}

Choice::Choice (State& s, const String& id, const String& title)
{
    setComponentID (id);
    auto* p = dynamic_cast<AudioParameterChoice*> (s.getParameter (id));
    jassert (p != nullptr);
    box.addItemList (p->choices, 1);
    box.setTitle (title);
    addAndMakeVisible (box);
    attachment = std::make_unique<State::ComboBoxAttachment> (s, id, box);
}

Fader::Fader (State& s, const String& id, const String& title)
    : slider (Slider::LinearHorizontal, Slider::TextBoxRight), attachment (s, id, slider)
{
    setComponentID (id);
    slider.setTitle (title);
    slider.setTextBoxStyle (Slider::TextBoxRight, false, 72, 26);
    auto* p = s.getParameter (id);
    slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    addAndMakeVisible (slider);
}

int currentChoice (State& s, const String& id) { return roundToInt (s.getRawParameterValue (id)->load()); }

void Panel::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (colours::text);
    g.setFont (font (19.0f, true));
    g.drawText (name, 18, 10, getWidth() - 36, 26, Justification::centredLeft);
}

void layoutRow (Rectangle<int> area, std::initializer_list<Component*> items)
{
    const int n = static_cast<int> (items.size());
    int i = 0;
    for (auto* c : items)
    {
        const int x0 = area.getX() + area.getWidth() * i / n, x1 = area.getX() + area.getWidth() * (i + 1) / n;
        c->setBounds (x0, area.getY(), x1 - x0, area.getHeight());
        ++i;
    }
}
}
