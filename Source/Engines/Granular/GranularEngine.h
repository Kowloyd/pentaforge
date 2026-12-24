#pragma once
#include "../OscillatorColour.h"
#include "../../SampleManager/Sample.h"

namespace penta
{
/** Plays samples as clouds of grains, or straight through as a sampler. Pitch and speed are
    independent in Grains mode. */
class GranularEngine final : public OscillatorEngine
{
public:
    GranularEngine();
    void prepare (double rate) override { sampleRate = rate; colour.prepare (rate); }
    void noteOn (float startPhase, unsigned seed) noexcept override;
    void beginBlock (const OscillatorBlock&) noexcept override;
    void process (const OscillatorInputs&, float*, float*, float*, int) noexcept override;
    int countGrains() const noexcept override { return active; }

    /** Height of a grain's window; t runs from 0 to 1, shape moves the peak. The GUI draws this. */
    static float window (GrainWindow, float t, float shape) noexcept;

private:
    struct Grain
    {
        double position = 0.0;        // frames of the original
        float tune = 1.0f;            // relative speed, negative when playing backwards
        float gainL = 0.0f, gainR = 0.0f, shape = 0.5f;
        int age = 0, length = 0, wait = 0, level = 0;
        GrainWindow window = GrainWindow::hann;
    };

    void restart (const SampleMap*, int key) noexcept;
    void spawn (int sampleIndex) noexcept;
    void renderGrains (const OscillatorInputs&, float*, float*, float* syncOut, int) noexcept;
    void renderSampler (const OscillatorInputs&, float*, float*, float* syncOut, int) noexcept;
    double regionLength() const noexcept { return static_cast<double> (zone->end - zone->start); }
    double ratioAt (int i) const noexcept { return ratio + ratioStep * (i + 1); }

    double sampleRate = 44100.0, renderRate = 44100.0;
    OscillatorColour colour;
    Grain grains[kMaxGrains]; // the first `active` ones are sounding
    int active = 0;

    const SampleMap* map = nullptr;       // only followed while mapID is known to be alive
    std::uint64_t mapID = 0;
    const SampleZone* zone = nullptr;
    const SampleMap* nextMap = nullptr;
    bool fresh = true, fading = false;
    int key = 60, blockLeft = 0, blockSize = 1;

    // Settings of the current block
    OscillatorFrame::Granular from, to;
    GrainMode mode = GrainMode::grains;
    GrainWindow windowType = GrainWindow::hann;
    GrainStereo stereo = GrainStereo::random;
    bool frozen = false, backwards = false;
    double ratio = 1.0, ratioStep = 0.0;  // original frames per rendered sample
    double interval = 1.0;                // rendered samples between grains
    double subIncrement = 0.0, period = 0.0; // period: one cycle of the root note, in frames
    float zoneGain = 1.0f;
    int oversampling = 1;
    int* grainsLeft = nullptr;

    // Playback state
    double untilNext = 0.0, travelled = 0.0, head = 0.0;
    bool playing = false, otherSide = false;
    unsigned rng = 1;
};
}
