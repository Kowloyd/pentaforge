#pragma once
#include <juce_data_structures/juce_data_structures.h>

namespace penta
{
/** The presets that come with the instrument. They are written as text in
    Resources/FactoryPresets.txt, which explains its own format. */
struct FactoryPresets
{
    struct Entry { juce::String name, category; juce::StringArray tags, lines; };
    static const std::vector<Entry>& all();
    /** The sound in the form in which projects are saved. Lines that make no sense are reported. */
    static juce::ValueTree makeSound (const Entry&, const juce::String& stateType, juce::StringArray& problems);
    static const juce::StringArray& categories();
};
}
