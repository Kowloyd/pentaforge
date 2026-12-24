#include "MatrixControls.h"

namespace penta
{
using namespace juce;
namespace
{
NumberField::Format formatFor (RangedAudioParameter& p)
{
    // Works on the 0..1 position, so ranges and texts are the parameter's own.
    NumberField::Format f { 0.0, 1.0, static_cast<double> (p.getDefaultValue()), 0.0, 0.0, false,
                            [&p] (double v) { return p.getText (static_cast<float> (v), 64); },
                            [&p] (const String& t) { return static_cast<double> (p.getValueForText (t)); } };
    const auto& range = p.getNormalisableRange();
    f.zero = range.start < 0.0f ? static_cast<double> (p.convertTo0to1 (0.0f)) : 0.0;
    return f;
}
AudioParameterChoice& choiceOf (State& s, const String& id)
{
    auto* p = dynamic_cast<AudioParameterChoice*> (s.getParameter (id));
    jassert (p != nullptr);
    return *p;
}
}

ParameterField::ParameterField (State& s, const String& id, const String& title)
    : parameter (*s.getParameter (id)), field (title, formatFor (parameter)),
      attachment (parameter, [this] (float v) { field.show (static_cast<double> (parameter.convertTo0to1 (v))); }, s.undoManager)
{
    setComponentID (id);
    addAndMakeVisible (field);
    field.onStart = [this] { attachment.beginGesture(); };
    field.onChange = [this] (double v) { attachment.setValueAsPartOfGesture (parameter.convertFrom0to1 (static_cast<float> (v))); };
    field.onEnd = [this] { attachment.endGesture(); };
    attachment.sendInitialUpdate();
}

Toggle::Toggle (State& s, const String& id, const String& text)
    : button (text), attachment (*s.getParameter (id), [this] (float v) { button.setToggleState (v > 0.5f, dontSendNotification); }, s.undoManager)
{
    setComponentID (id);
    addAndMakeVisible (button);
    button.onClick = [this] { attachment.setValueAsCompleteGesture (button.getToggleState() ? 0.0f : 1.0f); };
    attachment.sendInitialUpdate();
}

MenuChoice::MenuChoice (State& s, const String& id, const String& title, Group group)
    : parameter (choiceOf (s, id)), attachment (parameter, [this] (float v) { chosen = roundToInt (v); button.setButtonText (parameter.choices[chosen]); }, s.undoManager)
{
    setComponentID (id);
    addAndMakeVisible (button);
    button.setTitle (title);
    button.onClick = [this, group]
    {
        const Component::SafePointer<MenuChoice> safe (this);
        buildMenu (parameter.choices, group, chosen).showMenuAsync (PopupMenu::Options().withTargetComponent (button), [safe] (int result)
        {
            if (safe != nullptr && result > 0) safe->attachment.setValueAsCompleteGesture (static_cast<float> (result - 1));
        });
    };
    attachment.sendInitialUpdate();
}

PopupMenu MenuChoice::buildMenu (const StringArray& names, Group group, int chosen)
{
    PopupMenu menu;
    std::vector<std::pair<String, PopupMenu>> groups;
    String open;
    for (int i = 0; i < names.size(); ++i)
    {
        const auto heading = group (i);
        if (heading.isEmpty()) { menu.addItem (i + 1, names[i], true, i == chosen); continue; }
        if (heading == group (chosen)) open = heading;
        auto found = std::find_if (groups.begin(), groups.end(), [&] (const auto& g) { return g.first == heading; });
        if (found == groups.end()) { groups.push_back ({ heading, {} }); found = groups.end() - 1; }
        found->second.addItem (i + 1, names[i], true, i == chosen);
    }
    std::stable_sort (groups.begin(), groups.end(), [] (const auto& a, const auto& b) { return a.first.compareNatural (b.first) < 0; });
    menu.addSeparator();
    for (auto& [heading, items] : groups) menu.addSubMenu (heading, items, true, nullptr, heading == open);
    return menu;
}
}
