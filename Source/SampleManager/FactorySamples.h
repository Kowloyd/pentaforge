#pragma once
#include "Sample.h"

namespace penta
{
/** Sounds for the Granular engine that need no files: each is calculated from formulas the first
    time it is used. A path "factory:Name" stands for one of them. */
struct FactorySamples
{
    static constexpr const char* kPrefix = "factory:";
    static const juce::StringArray& names(); // saved in projects: append only, never rename
    static SampleAudioPtr get (int index);
    /** Null if the path does not belong to a factory sample. */
    static SampleAudioPtr find (const juce::String& path);
    /** Over the whole keyboard, repeating. */
    static SampleMapPtr map (int index);
};
}
