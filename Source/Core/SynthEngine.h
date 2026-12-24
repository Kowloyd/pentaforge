#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "VoiceManager.h"
#include "../Engines/Wavetable/WavetableStore.h"
#include "../SampleManager/SampleStore.h"

namespace penta
{
/** The complete sound generator, independent of the plugin wrapper and the GUI. */
class SynthEngine
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;

    /** Where the audio thread writes new parameter values, once per block, before anything else. */
    ParameterValues& values() noexcept { return params; }
    void valuesChanged() noexcept;

    /** The tables for this block; they must stay valid until render() returns. */
    void setTables (const WavetableStore::InUse&) noexcept;
    void setSamples (const SampleStore::InUse&) noexcept;
    /** Copies the FM patches if they have changed. */
    void updatePatches (const FmPatchStore&) noexcept;
    void setTempo (double bpm) noexcept { voices.setTempo (juce::jlimit (20.0, 999.0, bpm)); }

    void handleMidi (const juce::MidiMessage&) noexcept;
    /** Sent to every layer whose key, velocity and channel limits accept it. */
    void noteOn (int key, int channel, float velocity, bool ignoreLayerChannel = false) noexcept;
    /** Overwrites the output. Any length is accepted; it is split into chunks internally. */
    void render (float* left, float* right, int numSamples) noexcept;

    VoiceManager voices;

private:
    Frame targetFor (int layer) const noexcept;

    double sampleRate = 44100.0;
    ParameterValues params {};
    LayerContext layers[kNumLayers];
    FmPatch patches[kNumLayers][kNumOscs];
    int patchRevision = -1;
    float volume = 0.0f, bypassGain = 1.0f;
    bool snap = true;
};
}
