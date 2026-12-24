#pragma once
#include "../OscillatorEngine.h"
#include "BandlimitedTables.h"

namespace penta
{
/** Sine, triangle, saw and variable pulse with unison, drift, hard sync, sub oscillator,
    noise and a waveshaper. */
class VirtualAnalogEngine final : public OscillatorEngine
{
public:
    void prepare (double rate) override { sampleRate = rate; }
    void noteOn (float startPhase, unsigned seed) noexcept override;
    void beginBlock (const OscillatorBlock&) noexcept override;
    void process (const OscillatorInputs&, float*, float*, float*, int) noexcept override;

    // The GUI draws with these two, so it shows what is played.
    static float shape (const BandlimitedTables&, Wave, int level, double phase, float width) noexcept;
    static float drive (Shaper, float x, float amount) noexcept;

private:
    struct Copy // one unison member
    {
        std::uint64_t phase = 0;              // one cycle is the full range
        std::int64_t increment = 0, incrementStep = 0;
        float gainL = 1.0f, gainR = 1.0f, stepL = 0.0f, stepR = 0.0f;
        float held = 0.0f;                    // sync delays by one sample to smooth the step before it happens
        float drift = 0.0f, driftTarget = 0.0f;
    };

    static constexpr int kMaxBlock = kChunkSize * kMaxOversampling;
    void advance (Copy&, const OscillatorInputs&, std::uint32_t* phases, float* syncOut, int) noexcept;
    template <typename Read> void renderCopy (Copy&, const OscillatorInputs&, float*, float*, float*, int, Read&&) noexcept;
    void updateDrift (int baseSamples) noexcept;
    float random() noexcept; // -1..1

    const BandlimitedTables& tables = BandlimitedTables::get();
    double sampleRate = 44100.0;
    Copy copies[kMaxUnison];
    int unison = 1, blockSize = 1;
    Wave wave = Wave::saw, lastWave = Wave::saw;
    Shaper shaper = Shaper::off;
    int level = 0, lastLevel = 0;
    bool fresh = true, fading = false;
    float startPhase = 0.0f, noiseScale = 1.0f, pendingSync = -1.0f;
    float driftCountdown = 0.0f;
    double subPhase = 0.0;
    unsigned rng = 1;

    struct Ramp
    {
        float value = 0.0f, step = 0.0f;
        void set (float a, float b, float perSample) noexcept { value = a; step = (b - a) * perSample; }
        float next() noexcept { return value += step; }
        float at (int i) const noexcept { return value + step * static_cast<float> (i + 1); }
        void skip (int n) noexcept { value += step * static_cast<float> (n); }
        bool silent() const noexcept { return value <= 0.0f && step <= 0.0f; }
    };
    Ramp width, sub, noise, shaping, fade;
};
}
