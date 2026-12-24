#include "RandomPage.h"
#include "../../Randomize/ParameterLocks.h"

namespace penta
{
using namespace juce;

RandomPage::RandomPage (State& s, int l, PentaforgeProcessor& p)
    : LayerView (s, l), processor (p), actionPanel (String (l == 0 ? "LAYER A" : "LAYER B") + "  /  RANDOMIZE")
{
    showIn (*this, { &actionPanel, &sectionPanel, &lockPanel });
    showIn (actionPanel, { &musical, &experimental, &run, &everything, &hint });
    showIn (sectionPanel, { &all, &none });
    showIn (lockPanel, { &locks, &unlockAll, &lockHint });

    float* const targets[] { &p.randomOptions.amount, &p.randomOptions.complexity, &p.randomOptions.harmonicity };
    const char* names[] { "AMOUNT", "COMPLEXITY", "HARMONICITY" };
    for (int i = 0; i < 3; ++i)
    {
        auto& x = sliders[i];
        x.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        x.setTextBoxStyle (Slider::TextBoxBelow, false, 110, 24);
        x.setRange (0.0, 1.0, 0.01);
        x.textFromValueFunction = [] (double v) { return String (roundToInt (v * 100.0)) + " %"; };
        x.valueFromTextFunction = [] (const String& t) { return t.getDoubleValue() * 0.01; };
        x.setValue (static_cast<double> (*targets[i]), dontSendNotification);
        x.updateText();
        x.setTitle (names[i]);
        x.onValueChange = [&x, target = targets[i]] { *target = static_cast<float> (x.getValue()); };
        titles[i].setText (names[i], dontSendNotification);
        titles[i].setFont (font (16.0f, true));
        titles[i].setColour (Label::textColourId, colours::dim);
        titles[i].setJustificationType (Justification::centred);
        showIn (actionPanel, { &titles[i], &x });
    }
    musical.onClick = [this] { processor.randomOptions.experimental = false; refresh(); };
    experimental.onClick = [this] { processor.randomOptions.experimental = true; refresh(); };
    run.onClick = [this] { processor.randomise (layer, false); };
    everything.onClick = [this] { processor.randomise (layer, true); };
    for (int i = 0; i < Randomizer::numSections; ++i)
    {
        auto* b = sections.add (new TextButton (Randomizer::sectionNames()[i].toUpperCase()));
        b->onClick = [this, i] { auto& on = processor.randomOptions.section[i]; on = ! on; refresh(); };
        sectionPanel.addAndMakeVisible (b);
    }
    all.onClick = [this] { for (auto& x : processor.randomOptions.section) x = true; refresh(); };
    none.onClick = [this] { for (auto& x : processor.randomOptions.section) x = false; refresh(); };
    unlockAll.onClick = [this] { ParameterLocks::clear (state); refresh(); };
    locks.onOpen = [this] (int row) { if (isPositiveAndBelow (row, lockedIDs.size())) ParameterLocks::set (state, String (lockedIDs[row]), false); refresh(); };
    for (auto* t : { &hint, &lockHint })
    {
        t->setFont (font (16.0f));
        t->setColour (Label::textColourId, colours::dim);
        t->setBorderSize ({ 0, 0, 0, 0 });
        t->setJustificationType (Justification::topLeft);
    }
    hint.setText ("AMOUNT mixes the new sound with the present one. COMPLEXITY switches more parts on. HARMONICITY keeps pitches in simple ratios. UNDO brings the old sound back.", dontSendNotification);
    lockHint.setText ("Right-click any knob to lock it. Double-click a line here to unlock it.", dontSendNotification);
    refresh();
}

void RandomPage::refresh()
{
    const auto& o = processor.randomOptions;
    const float values[] { o.amount, o.complexity, o.harmonicity };
    for (int i = 0; i < 3; ++i) if (! sliders[i].isMouseButtonDown()) sliders[i].setValue (static_cast<double> (values[i]), dontSendNotification); // both layers' pages share them
    musical.setToggleState (! o.experimental, dontSendNotification);
    experimental.setToggleState (o.experimental, dontSendNotification);
    bool any = false;
    for (int i = 0; i < sections.size(); ++i) { sections[i]->setToggleState (o.section[i], dontSendNotification); any = any || o.section[i]; }
    run.setEnabled (any);
    everything.setEnabled (any && currentChoice (state, ids::global (global::mode)) == 1);

    const auto now = ParameterLocks::all (state);
    if (now == lockedIDs && ! (now.isEmpty() && unlockAll.isEnabled())) return;
    lockedIDs = now;
    StringArray rows;
    for (const auto& id : now) if (auto* p = state.getParameter (id)) rows.add (p->getName (64)); else rows.add (id);
    locks.setRows (rows);
    unlockAll.setEnabled (! now.isEmpty());
}

void RandomPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    lockPanel.setBounds (r.removeFromRight (440));
    r.removeFromRight (gap);
    actionPanel.setBounds (r.removeFromTop (430));
    r.removeFromTop (gap);
    sectionPanel.setBounds (r);

    auto a = actionPanel.content();
    auto style = a.removeFromTop (38);
    musical.setBounds (style.removeFromLeft (180).withTrimmedRight (6));
    experimental.setBounds (style.removeFromLeft (180).withTrimmedRight (6));
    a.removeFromTop (16);
    auto knobs = a.removeFromTop (180);
    for (int i = 0; i < 3; ++i)
    {
        auto k = knobs.removeFromLeft (190);
        titles[i].setBounds (k.removeFromTop (24));
        sliders[i].setBounds (k);
    }
    knobs.removeFromLeft (20);
    hint.setBounds (knobs);
    a.removeFromTop (20);
    auto buttons = a.removeFromTop (60);
    run.setBounds (buttons.removeFromLeft (400));
    buttons.removeFromLeft (12);
    everything.setBounds (buttons.removeFromLeft (320));

    auto s = sectionPanel.content();
    auto top = s.removeFromTop (34);
    all.setBounds (top.removeFromLeft (100).withTrimmedRight (6));
    none.setBounds (top.removeFromLeft (100).withTrimmedRight (6));
    s.removeFromTop (12);
    for (int i = 0; i < sections.size(); ++i)
    {
        const int column = i % 5, row = i / 5, w = s.getWidth() / 5;
        sections[i]->setBounds (s.getX() + column * w, s.getY() + row * 54, w - 8, 44);
    }

    auto k = lockPanel.content();
    lockHint.setBounds (k.removeFromTop (46));
    unlockAll.setBounds (k.removeFromBottom (36));
    k.removeFromBottom (10);
    locks.setBounds (k);
}
}
