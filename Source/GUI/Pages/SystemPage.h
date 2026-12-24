#pragma once
#include "../Controls.h"

namespace penta
{
/** Global settings that belong to the instrument rather than to a layer. */
class SystemPage final : public juce::Component, private juce::Timer
{
public:
    explicit SystemPage (State&);
    void resized() override;

private:
    Panel tuningPanel { "TUNING AND PITCH BEND" }, voicePanel { "VOICES" }, mpePanel { "MPE: ONE CHANNEL FOR EVERY NOTE" }, about { "ABOUT" };
    State& state;
    void timerCallback() override;
    Knob tuning, bend, polyphony;
    ChoiceRow mpeMode;
    Knob mpeLower, mpeUpper, mpeBend;
    juce::Label info, mpeInfo;
};
}
