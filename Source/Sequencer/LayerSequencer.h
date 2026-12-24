#pragma once
#include <algorithm>
#include <cstdint>
#include <utility>
#include "../Core/Parameters.h"
#include "SeqPattern.h"

namespace penta
{
/** A note made by the arpeggiator or the sequencer. */
struct GeneratedNote
{
    int layer = 0, key = 60, channel = 1;
    float velocity = 0.0f;
    std::uint32_t id = 0;                       // for stopNote()
    float fine = 0.0f;                          // semitones
    float glideFrom = 0.0f, glideSeconds = 0.0f; // starts this many semitones away and arrives after this time
};

struct NoteSink
{
    virtual ~NoteSink() = default;
    virtual void startNote (const GeneratedNote&) noexcept = 0;
    virtual void stopNote (std::uint32_t id) noexcept = 0;
};

/** One layer's arpeggiator and 32-step sequencer. They share the held keys and the clock. Runs on
    the audio thread. The owner calls fire(), renders up to samplesToNext(), and calls advance(). */
class LayerSequencer
{
public:
    void prepare (double sampleRate, int layer, NoteSink&) noexcept;
    void reset() noexcept; // forgets everything; the owner silences the voices

    /** Once per block, before any other call. beat is the song position in quarter notes. */
    void beginBlock (const LayerValues&, const SeqPattern&, double hostTempo, double beat, bool playing, bool enabled) noexcept;

    /** True if keys go to the arpeggiator or sequencer instead of straight to the voices. */
    bool takesNotes() const noexcept { return taking; }
    void keyDown (int key, int channel, float velocity) noexcept;
    void keyUp (int key, int channel) noexcept;
    void pedal (int channel, bool down) noexcept;
    void releaseKeys (int channel) noexcept; // 0: all; also ends what is sounding

    void fire() noexcept;
    int samplesToNext (int limit) const noexcept;
    void advance (int numSamples) noexcept;

    float getLane (int i) const noexcept { return laneNow[i]; }
    /** The sequencer step that is playing, or -1. */
    int getStep() const noexcept { return seq.active ? shownStep : -1; }

private:
    struct Key { int key = 0, channel = 1; float velocity = 0.0f; bool down = false, pedalled = false; std::uint32_t order = 0; };
    struct Track // a row of steps in time
    {
        bool active = false;
        double length = 0.25, origin = 0.0; // beats
        std::int64_t next = 0, count = 0;   // the coming step on the grid, and steps since the start
        double timeOf (std::int64_t k, float swing) const noexcept { return origin + static_cast<double> (k) * length + ((k & 1) != 0 ? 0.5 * static_cast<double> (swing) * length : 0.0); }
    };
    struct Start { double beat; GeneratedNote note; double length; };
    struct Sounding { double beat; std::uint32_t id; };

    void start (Track&, double length) noexcept;
    void changeLength (Track&, double length) noexcept;
    void updateTracks() noexcept;
    void stepArpeggiator() noexcept;
    void stepSequencer() noexcept;
    void add (double beat, double length, const GeneratedNote&) noexcept;
    void stopAll() noexcept;
    void removeKey (int index) noexcept;
    bool pedalDown (int channel) const noexcept { return pedals[std::clamp (channel, 1, kNumMidiChannels) - 1]; }
    std::uint32_t random() noexcept { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
    float chance() noexcept { return static_cast<float> (random() >> 8) * (1.0f / 16777216.0f); }
    double epsilon() const noexcept { return 0.01 * beatsPerSample; }

    static constexpr int kMaxKeys = 32, kMaxStarts = 64, kMaxSounding = 96;
    NoteSink* sink = nullptr;
    const LayerValues* values = nullptr;
    const SeqPattern* pattern = nullptr;
    double rate = 44100.0, beat = 0.0, tempo = 120.0, beatsPerSample = 0.0;
    int layer = 0;
    bool locked = false, taking = false, enabledNow = true; // locked: the grid belongs to the song
    Track arp, seq;
    Key keys[kMaxKeys];
    int numKeys = 0;
    bool pedals[kNumMidiChannels] {};
    Start starts[kMaxStarts];
    Sounding sounding[kMaxSounding];
    int numStarts = 0, numSounding = 0;
    std::uint32_t keyCounter = 0, idCounter = 0, rng = 0x9e3779b9u;
    float lastPitch = -1.0f;
    int shownStep = 0;
    float laneNow[kNumLanes] {}, laneTarget[kNumLanes] {};
};
}
