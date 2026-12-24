#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Engines/OscillatorEngine.h"
#include "PentaLookAndFeel.h"

namespace penta
{
using State = juce::AudioProcessorValueTreeState;

/** Every bound control carries its parameter ID as component ID, so the tests can prove
    that nothing on screen is decorative and nothing in the parameter set is missing. */
class Knob final : public juce::Component
{
public:
    Knob (State&, const juce::String& parameterID, const juce::String& caption);
    void resized() override;
    void enablementChanged() override;
    void setCaption (const juce::String& t) { label.setText (t, juce::dontSendNotification); }

    void mouseDown (const juce::MouseEvent&) override; // right-click: lock against RANDOM
    void paintOverChildren (juce::Graphics&) override;

private:
    State& state;
    juce::Label label;
    juce::Slider slider;
    State::SliderAttachment attachment;
};

/** Row of buttons for a choice parameter: all options visible, one click away. */
class ChoiceRow final : public juce::Component
{
public:
    ChoiceRow (State&, const juce::String& parameterID);
    void resized() override;

private:
    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

/** Drop-down for a choice parameter with many options or little room. */
class Choice final : public juce::Component
{
public:
    Choice (State&, const juce::String& parameterID, const juce::String& title);
    void resized() override { box.setBounds (getLocalBounds()); }
    void enablementChanged() override { box.setEnabled (isEnabled()); }

private:
    juce::ComboBox box;
    std::unique_ptr<State::ComboBoxAttachment> attachment;
};

/** Horizontal slider with its value on the right. */
class Fader final : public juce::Component
{
public:
    Fader (State&, const juce::String& parameterID, const juce::String& title);
    void resized() override { slider.setBounds (getLocalBounds()); }
    void enablementChanged() override { slider.setEnabled (isEnabled()); slider.setAlpha (isEnabled() ? 1.0f : 0.45f); }

private:
    juce::Slider slider;
    State::SliderAttachment attachment;
};

/** Titled frame that groups controls. */
class Panel : public juce::Component
{
public:
    explicit Panel (juce::String title) : name (std::move (title)) {}
    void paint (juce::Graphics&) override;
    juce::Rectangle<int> content() const { return getLocalBounds().reduced (18).withTrimmedTop (32); }

private:
    juce::String name;
};

/** Current plain value of a parameter, for deciding what to grey out. */
int currentChoice (State&, const juce::String& parameterID);

/** Spreads components evenly over a rectangle. */
void layoutRow (juce::Rectangle<int> area, std::initializer_list<juce::Component*>);
}
