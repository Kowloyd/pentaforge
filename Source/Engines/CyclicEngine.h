#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "OscillatorEngine.h"

namespace penta
{
/** Fixed-point phase: one cycle is the full 32-bit range, so wrapping is free. */
constexpr double kTwo32 = 4294967296.0, kTwo64 = kTwo32 * kTwo32;
inline std::uint32_t toPhase (double cycles) noexcept { return static_cast<std::uint32_t> (static_cast<std::int64_t> (cycles * kTwo32)); }
inline std::uint64_t widenPhase (std::uint32_t p) noexcept { return static_cast<std::uint64_t> (p) << 32; }

/** Everything that engines repeating a single cycle have in common: unison, drift, FM, PM,
    hard sync, sub oscillator, noise and the waveshaper. A subclass only reads the cycle. */
class CyclicEngine : public OscillatorEngine
{
public:
    void prepare (double rate) override { sampleRate = rate; }
    void noteOn (float startPhase, unsigned seed) noexcept final;
    void beginBlock (const OscillatorBlock&) noexcept final;
    void process (const OscillatorInputs&, float*, float*, float*, int) noexcept final;

    static float drive (Shaper, float x, float amount) noexcept;

protected:
    struct Ramp
    {
        float value = 0.0f, step = 0.0f;
        void set (float a, float b, float perSample) noexcept { value = a; step = (b - a) * perSample; }
        float next() noexcept { return value += step; }
        float at (int i) const noexcept { return value + step * static_cast<float> (i + 1); }
        void skip (int n) noexcept { value += step * static_cast<float> (n); }
        bool silent() const noexcept { return value <= 0.0f && step <= 0.0f; }
    };

    /** Choose what to read for this block. topIncrement is in cycles per project sample. */
    virtual void beginCycle (const OscillatorBlock&, double topIncrement, float perSample, bool firstBlock) noexcept = 0;
    /** Call renderAll with a function (phase, sample index) -> value, then move the ramps on by n. */
    virtual void renderCycle (const OscillatorInputs&, float*, float*, float*, int n) noexcept = 0;
    virtual void endCycle() noexcept = 0;

    template <typename Read> void renderAll (const OscillatorInputs& in, float* left, float* right, float* syncOut, int n, Read&& read) noexcept
    {
        for (int j = 0; j < unison; ++j) renderCopy (copies[j], in, left, right, j == 0 ? syncOut : nullptr, n, read);
    }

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

    double sampleRate = 44100.0;
    Copy copies[kMaxUnison];
    int unison = 1, blockSize = 1;
    Shaper shaper = Shaper::off;
    bool fresh = true;
    float startPhase = 0.0f, noiseScale = 1.0f, pendingSync = -1.0f, driftCountdown = 0.0f;
    double subPhase = 0.0;
    unsigned rng = 1;
    Ramp sub, noise, shaping;
};

template <typename Read>
void CyclicEngine::renderCopy (Copy& c, const OscillatorInputs& in, float* left, float* right, float* syncOut, int n, Read&& read) noexcept
{
    float out[kMaxBlock];
    if (in.sync == nullptr)
    {
        std::uint32_t phases[kMaxBlock];
        advance (c, in, phases, syncOut, n);
        for (int i = 0; i < n; ++i) out[i] = read (phases[i], i);
    }
    else
    {
        const std::uint32_t origin = toPhase (startPhase);
        for (int i = 0; i < n; ++i) // one sample at a time, since each restart changes what follows
        {
            const std::uint32_t offset = in.phase != nullptr ? toPhase (in.phase[i]) : 0u;
            const float f = in.sync[i];
            float correction = 0.0f;
            if (f >= 0.0f) // the driver restarted f samples ago: jump, and round the corner on both sides
            {
                const auto travelled = toPhase (static_cast<double> (c.increment) / kTwo64 * f);
                const auto now = static_cast<std::uint32_t> (c.phase >> 32);
                const float jump = read (origin + offset, i) - read (now - travelled + offset, i);
                c.phase = widenPhase (origin + travelled);
                c.held += jump * 0.5f * f * f;
                correction = -jump * 0.5f * (1.0f - f) * (1.0f - f);
            }
            out[i] = c.held;
            std::uint32_t now;
            const OscillatorInputs own { in.phase != nullptr ? in.phase + i : nullptr, in.frequency != nullptr ? in.frequency + i : nullptr, nullptr };
            advance (c, own, &now, syncOut != nullptr ? syncOut + i : nullptr, 1);
            c.held = read (now, i) + correction;
        }
    }
    const float gl = c.gainL, gr = c.gainR, stepL = c.stepL, stepR = c.stepR;
    for (int i = 0; i < n; ++i)
    {
        const auto t = static_cast<float> (i + 1);
        left[i] += out[i] * (gl + stepL * t);
        right[i] += out[i] * (gr + stepR * t);
    }
    c.gainL += stepL * static_cast<float> (n);
    c.gainR += stepR * static_cast<float> (n);
}

}
