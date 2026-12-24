#pragma once
#include "../Engines/Wavetable/Wavetable.h"
#include "Formula.h"

namespace penta::tools
{
/** Harmonics of one cycle: index 0 is unused, a sine of level 1 has magnitude 1 and phase 0. */
struct Spectrum
{
    explicit Spectrum (int count) : magnitude ((size_t) count, 0.0f), phase ((size_t) count, 0.0f) {}
    std::vector<float> magnitude, phase;
};
Spectrum toSpectrum (const Wavetable::Frame&);
Wavetable::Frame fromSpectrum (const Spectrum&, int size);

// One frame
void removeDC (Wavetable::Frame&);
void normalise (Wavetable::Frame&);          // peak to 1; silence stays silent
void smooth (Wavetable::Frame&);             // gentle circular low-pass; repeat for more
Wavetable::Frame resized (const Wavetable::Frame&, int size); // exact, by its harmonics
Wavetable::Frame alignedPhases (const Wavetable::Frame&);     // same spectrum, all partials starting at zero
Wavetable::Frame fromFormula (const Formula&, int size, float y);

// Whole tables. Each returns a new one; unchanged frames stay shared.
std::shared_ptr<Wavetable> edited (const Wavetable&);         // a copy that no longer counts as a factory table
WavetablePtr withFrame (const Wavetable&, int index, Wavetable::Frame);
WavetablePtr withFrameCount (const Wavetable&, int count);    // spreads the existing frames over the new count
WavetablePtr withFrameSize (const Wavetable&, int size);
WavetablePtr withInserted (const Wavetable&, int index);      // duplicates a frame; the count grows by one
WavetablePtr withRemoved (const Wavetable&, int index);
enum class Morph { crossfade, spectral };
WavetablePtr withMorph (const Wavetable&, int from, int to, Morph); // refills the frames in between

// Audio
/** Cuts audio into cycles of a fixed length, as in wavetable files. */
WavetablePtr fromCycles (const juce::String& name, const std::vector<float>& audio, int cycleLength);
/** Follows the pitch of any recording and rebuilds its harmonics as frames. Null if no pitch is found. */
WavetablePtr resynthesise (const juce::String& name, const std::vector<float>& audio, double sampleRate, int numFrames);
double detectPitch (const float* audio, int length, double sampleRate); // Hz, or 0

struct Audio { std::vector<float> samples; double sampleRate = 0.0; int cycleLength = 0; }; // cycleLength from the file, or 0
/** Reads WAV or AIFF, mixed to mono. Returns an error text, empty on success. */
juce::String readAudio (const juce::File&, Audio&);
/** Decides between cycles and resynthesis. */
WavetablePtr importAudio (const juce::String& name, const Audio&, juce::String& howItWasRead);
juce::String writeWav (const Wavetable&, const juce::File&); // 2048 samples per frame, 32-bit float

juce::File userFolder();
juce::Array<juce::File> userFiles();
}
