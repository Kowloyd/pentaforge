#pragma once
#include "Voice.h"

namespace penta
{
/** Shares 16 voices between the layers, steals and releases them, and keeps MIDI state. */
class VoiceManager
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    /** voicesB of 0 means Single mode: only Layer A sounds. */
    void setVoices (int voicesA, int voicesB) noexcept;

    void setMpe (MpeMode, int lowerMembers, int upperMembers, float bendRange) noexcept;
    const MpeZones& getZones() const noexcept { return zones; }
    void noteOn (const Voice::Note&) noexcept;
    void stopGenerated (std::uint32_t id) noexcept;
    void noteOff (int key, int channel) noexcept;
    void setSustain (int channel, bool down) noexcept;
    void setPolyPressure (int key, int channel, float) noexcept;
    void setTempo (double bpm) noexcept { tempo = bpm; }
    ChannelState& channel (int number) noexcept { return channels[index (number)]; }
    void releaseAll (int channel) noexcept;  // channel 0: all channels
    void silenceAll (int channel) noexcept;

    void render (const LayerContext*, float tuning, float bendRange, float (&left)[kNumLayers][kChunkSize], float (&right)[kNumLayers][kChunkSize], int numSamples) noexcept; // adds each layer to its own buffer

    /** The layer's newest note decides about what the whole layer shares, such as effects. Null in silence. */
    const Voice* newest (int layer) const noexcept;
    /** The LFOs of the layer's newest note, for display. */
    float getLfo (int layer, int index) const noexcept;
    int countActive() const noexcept;
    bool isNoteHeld (int key) const noexcept;

private:
    static size_t index (int c) noexcept { return static_cast<size_t> (juce::jlimit (1, kNumMidiChannels, c) - 1); }

    std::array<Voice, kMaxVoices> voices;
    std::array<ChannelState, kNumMidiChannels> channels;
    int first[kNumLayers] { 0, kMaxVoices }, last[kNumLayers] { kMaxVoices, kMaxVoices };
    MpeZones zones;
    MpeMode mpeMode = MpeMode::off;
    int mpeLower = 0, mpeUpper = 0;
    float mpeBend = 48.0f;
    double sampleRate = 44100.0, tempo = 120.0;
    juce::uint32 counter = 0;
};
}
