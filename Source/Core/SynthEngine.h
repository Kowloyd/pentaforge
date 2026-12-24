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
    void updateShapes (const ModShapeStore&) noexcept;
    /** beat: position in the song in quarter notes, used while it plays. */
    void setTransport (double bpm, double beat, bool playing) noexcept;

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
    ModShapes shapes[kNumLayers];
    int patchRevision = -1, shapeRevision = -1;
    double tempo = 120.0, songBeat = 0.0;
    bool songPlaying = false;
    float volume = 0.0f, bypassGain = 1.0f;
    bool snap = true;
};
}
