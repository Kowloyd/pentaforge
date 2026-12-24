#pragma once
#include <juce_core/juce_core.h>
#include "../Core/Constants.h"

namespace penta
{
/** How a control's position 0..1 becomes a number and a text. */
enum class FxUnit { percent, signedPercent, hertz, hertzLinear, seconds, secondsLinear, decibels, semitones, cents, number, ratio, sync, onOff };

struct FxControl
{
    const char* name; // null: this effect does not use the control
    FxUnit unit;
    float low, high, standard; // in real units

    float valueAt (float position) const noexcept;
    float positionOf (float value) const noexcept;
    juce::String textAt (float position) const;
};

struct FxInfo
{
    const char* name;
    FxControl control[kNumFxControls];
    float standardMix;
};

/** In the order of FxType. */
const FxInfo& fxInfo (FxType) noexcept;
juce::StringArray fxNames();
/** Length in quarter notes for a sync control's value; 0 means "not synchronised". */
double fxSyncBeats (float value) noexcept;
}
