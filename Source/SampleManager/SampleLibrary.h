#pragma once
#include "Sample.h"

namespace penta
{
/** Everything that touches sample files. Never call from the audio thread. */
struct SampleLibrary
{
    static constexpr double kMaxSeconds = 180.0;

    /** The user's own folder. Collected samples and unpacked packages go here. */
    static juce::File folder();
    static bool isAudioFile (const juce::File&);

    /** Reads WAV or AIFF: 16, 24 and 32 bit PCM and floating point, mono or stereo. A file that
        is already in memory is shared. Null on failure, with the reason in problem. */
    static SampleAudioPtr load (const juce::File&, juce::String& problem);
    /** Looks at the old path, then in the user's folder. Never null: a missing file gives a placeholder. */
    static SampleAudioPtr find (const juce::String& path, const juce::String& name, const juce::String& fingerprint, juce::StringArray& problems);
    static juce::String fingerprintOf (const juce::File&);

    /** One zone over the whole keyboard, with loop and root note taken from the file. */
    static SampleZone wholeZone (SampleAudioPtr);
    /** Reads the root note from the sound itself. False if it has no clear pitch. */
    static bool detectRoot (SampleZone&);
    /** Sorts zones by root note and lets each reach halfway to its neighbours. */
    static std::vector<SampleZone> autoMapped (std::vector<SampleZone>);
    /** Cuts a zone into pieces on neighbouring keys, starting at firstKey. */
    static std::vector<SampleZone> slicedEvenly (const SampleZone&, int pieces, int firstKey);
    static std::vector<SampleZone> slicedAtHits (const SampleZone&, int firstKey);

    /** Copies every file the map uses into the user's folder and points the map there. */
    static SampleMapPtr collected (const SampleMap&, juce::StringArray& problems);
    /** Replaces placeholders with files of the same name found in a folder. */
    static SampleMapPtr relocated (const SampleMap&, const juce::File& where, int& found);
    /** One file with the map and all its samples. Returns an error text, empty on success. */
    static juce::String writePackage (const SampleMap&, const juce::File&);
    /** Unpacks into a folder of its own inside the user's folder. */
    static SampleMapPtr readPackage (const juce::File&, juce::StringArray& problems);
    static constexpr const char* kPackageExtension = ".pentasamples";
};
}
