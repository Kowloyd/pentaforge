#pragma once
#include "Frame.h"
#include "Parameters.h"
#include "../Engines/FmMatrix/FmPatch.h"
#include "../Engines/OscillatorEngine.h"
#include "../Envelopes/Envelope.h"
#include "../Filters/Filter.h"
#include "../Modulation/ModMatrix.h"
#include "../Utilities/Decimator.h"

namespace penta
{
/** What a layer hands to its voices for one chunk. */
struct LayerContext
{
    const LayerValues* values = nullptr;
    Frame start {}, end {};
    double lfoStart[kNumLfos] {}, lfoEnd[kNumLfos] {}; // free-running LFOs, in cycles
    double lfoRate[kNumLfos] {};                       // Hz, after synchronisation
    mod::ActiveSlots slots;
    const ModShapes* shapes = nullptr;
    const WavetableBank* const* tables = nullptr;         // one per oscillator
    const WavetableBank* const* previousTables = nullptr; // set in the block where a table was replaced
    const SampleMap* const* samples = nullptr;            // the same for the Granular engine
    const SampleMap* const* previousSamples = nullptr;
    const FmPatch* patches = nullptr;                     // one per oscillator, for the FM Matrix engine
};

struct ChannelState
{
    float bend = 0.0f, wheel = 0.0f, pressure = 0.0f;                         // as received
    float bendStart = 0.0f, bendEnd = 0.0f, wheelStart = 0.0f, wheelEnd = 0.0f; // smoothed, both ends of the chunk
    float pressureStart = 0.0f, pressureEnd = 0.0f;
    bool sustain = false;
};

struct VoiceBlock
{
    const LayerContext* layers;
    const ChannelState* channels;
    float tuning, bendRange;
    int unisonBudget;    // what the other voices leave over
    float* left;
    float* right;
    int numSamples;
    double tempo;
    int* grainsLeft;
    int* modesLeft;
};

class Voice
{
public:
    Voice();
    void prepare (double sampleRate);
    void reset() noexcept;

    struct Note { int layer = 0, key = 60, channel = 1; float velocity = 0.0f; };

    /** Starts now if free; otherwise fades the old note out first (about 3 ms). */
    void start (const Note&, juce::uint32 order) noexcept;
    void noteOff() noexcept;
    void setPressure (float p) noexcept { polyPressure = p; }
    void render (const VoiceBlock&) noexcept; // adds to the output

    bool isActive() const noexcept     { return amp.isActive() || pending.waiting; }
    bool isReleasing() const noexcept  { return ! pending.waiting && amp.isReleasing(); }
    bool isHeld() const noexcept       { return isActive() && held; }
    bool matches (int key, int channel) const noexcept { return isActive() && current.key == key && current.channel == channel; }
    const Note& getNote() const noexcept { return current; }
    float getLevel() const noexcept    { return amp.getLevel(); }
    float getLfo (int i) const noexcept { return lfoOut[i]; }
    juce::uint32 getOrder() const noexcept { return order; }
    int getUnisonLoad() const noexcept { return isActive() ? load : 0; }
    int getGrainLoad() const noexcept; // grains x oversampling
    int getModeLoad() const noexcept;  // the same for resonances

    bool sustained = false; // key is up but the pedal holds the note

private:
    struct Pending { bool waiting = false, released = false; };

    /** Settings that cannot glide. A change is hidden behind a 2 ms dip. */
    struct Structure
    {
        int filterModel[kNumFilters] {}, filterRouting = 0, oversampling = 1;
        bool filterOversampled = false; // filters that distort work before the sample rate is reduced
        int linkMode[kNumLinks] {}, shaper[kNumOscs] {}, unison[kNumOscs] {}, output[kNumOscs] {}, engine[kNumOscs] {}, warp[kNumOscs] {}, grainMode[kNumOscs] {}, resonator[kNumOscs] {};
        bool operator== (const Structure&) const noexcept;
    };

    void begin (const VoiceBlock&) noexcept;
    void adopt (const Structure&, int unisonBudget) noexcept;
    Structure wanted (const LayerValues&, const mod::ActiveSlots&) const noexcept;
    Frame evaluate (const Frame& layerFrame, const LayerContext&, const VoiceBlock&, bool atEnd, float seconds) noexcept;
    void renderPart (const VoiceBlock&, int offset, int count, float fade0, float fade1) noexcept;
    void renderOscillators (const VoiceBlock&, const LayerContext&, const Frame& a, const Frame& b, int count) noexcept;
    void renderFilters (const Frame& a, const Frame& b, int numSamples, double rate) noexcept;

    /** Every engine exists in every slot from the start, so switching never allocates. */
    std::unique_ptr<OscillatorEngine> engines[kNumOscs][kNumEngines];
    OscillatorEngine& engine (int o) noexcept { return *engines[o][active.engine[o]]; }
    void startEngine (int o, const LayerValues&) noexcept;
    FilterBank filters;
    Decimator busDecimators[4];
    LayerEnvelope envelopes[kNumEnvelopes];
    LayerEnvelope& amp = envelopes[0];
    Note current;        // the note this voice belongs to
    Note sounding;       // differs from current only while a stolen note fades out
    Pending pending;
    Structure active;    // in use now
    Structure requested; // last seen in the parameters
    int granted[kNumOscs] { 1, 1, 1 }, load = 0;
    Frame frame {};      // modulated values at the end of the last chunk
    double sampleRate = 44100.0;
    double lfoCycles[kNumLfos] {}, lfoShift[kNumLfos] {}; // since the note began; and what rate modulation has added
    float lfoOut[kNumLfos] {}, slotLag[kNumModSlots] {}, age = 0.0f, follow = 0.0f;
    float fade = 1.0f, fadeStep = 0.0f, dip = 1.0f, dipStep = 0.0f;
    float polyPressure = 0.0f, randomValue = 0.0f;
    static constexpr int kCrossDelay = 4;
    std::array<float, kCrossDelay> crossFeedback[kNumLinks] {};
    float offsetL[kNumOscs] {}, offsetR[kNumOscs] {}; // DC that a waveshaper adds to an asymmetric wave
    int settling = 0;
    juce::uint32 order = 0;
    bool held = false;

    // Scratch: [oscillator][sample], and the filter and direct buses
    static constexpr int kMaxOver = kChunkSize * kMaxOversampling;
    float oscL[kNumOscs][kMaxOver], oscR[kNumOscs][kMaxOver], syncs[kNumOscs][kMaxOver];
    float busL[2][kMaxOver], busR[2][kMaxOver];
    bool busUsed[2] {};
};
}
