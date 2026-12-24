#pragma once
#include "Controls.h"
#include "NumberField.h"

namespace penta
{
/** A NumberField that belongs to a parameter, for places where a knob is too big. */
class ParameterField final : public juce::Component
{
public:
    ParameterField (State&, const juce::String& parameterID, const juce::String& title);
    void resized() override { field.setBounds (getLocalBounds()); }
    void enablementChanged() override { field.setEnabled (isEnabled()); }

private:
    juce::RangedAudioParameter& parameter;
    NumberField field;
    juce::ParameterAttachment attachment;
};

/** One button for a choice of two. */
class Toggle final : public juce::Component
{
public:
    Toggle (State&, const juce::String& parameterID, const juce::String& text);
    void resized() override { button.setBounds (getLocalBounds()); }
    void enablementChanged() override { button.setEnabled (isEnabled()); }

private:
    juce::TextButton button;
    juce::ParameterAttachment attachment;
};

/** Chooses from a long list through a menu with groups, which is only built when opened. */
class MenuChoice final : public juce::Component
{
public:
    using Group = juce::String (*) (int index);
    MenuChoice (State&, const juce::String& parameterID, const juce::String& title, Group);
    void resized() override { button.setBounds (getLocalBounds()); }
    static juce::PopupMenu buildMenu (const juce::StringArray& names, Group, int chosen);

private:
    juce::AudioParameterChoice& parameter;
    juce::TextButton button;
    juce::ParameterAttachment attachment;
    int chosen = 0;
};
}
