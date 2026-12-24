#pragma once
#include <juce_core/juce_core.h>

namespace penta
{
/** Where the user's own files live, on every system the same place as the wavetables and samples. */
inline juce::File userDataFolder (const juce::String& name)
{
    using namespace juce;
    return File::getSpecialLocation (File::userApplicationDataDirectory)
        .getChildFile ((SystemStats::getOperatingSystemType() & SystemStats::MacOSX) != 0 ? "Application Support/Pentaforge" : "Pentaforge").getChildFile (name);
}
}
