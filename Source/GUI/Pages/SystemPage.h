#pragma once
#include "../Controls.h"

namespace penta
{
/** Global settings that belong to the instrument rather than to a layer. */
class SystemPage final : public juce::Component
{
public:
    explicit SystemPage (State&);
    void resized() override;

private:
    Panel tuningPanel { "TUNING AND PITCH BEND" }, voicePanel { "VOICES" }, about { "ABOUT" };
    Knob tuning, bend, polyphony;
    juce::Label info;
};
}
