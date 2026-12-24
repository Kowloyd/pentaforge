#pragma once
#include "OscillatorEngine.h"

namespace penta
{
/** A value that moves in a straight line over one block. */
struct Ramp
{
    float value = 0.0f, step = 0.0f;
    void set (float a, float b, float perSample) noexcept { value = a; step = (b - a) * perSample; }
    float next() noexcept { return value += step; }
    float at (int i) const noexcept { return value + step * static_cast<float> (i + 1); }
    void skip (int n) noexcept { value += step * static_cast<float> (n); }
    bool silent() const noexcept { return value <= 0.0f && step <= 0.0f; }
};

inline float nextRandom (unsigned& state) noexcept // -1..1; the state must not be 0
{
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    return static_cast<float> (static_cast<int> (state)) * (1.0f / 2147483648.0f);
}

/** What every engine adds to its raw sound: sub oscillator, noise and the waveshaper. */
class OscillatorColour
{
public:
    static float drive (Shaper, float x, float amount) noexcept;

    void noteOn (float startPhase) noexcept;
    void beginBlock (const OscillatorBlock&, float perSample) noexcept;
    /** identical: both channels hold the same signal, so one can be copied. feed is the audio of
        another oscillator, or null. */
    void process (float* left, float* right, int n, double subIncrement, bool identical, unsigned& random, const float* feed) noexcept;

private:
    double subPhase = 0.0;
    Shaper shaper = Shaper::off;
    Ramp sub, noise, shaping;
    float noiseScale = 1.0f;
};
}
