#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "FxInfo.h"

namespace penta
{
/** Small building blocks that the effects share. */
namespace fx
{
constexpr float kTwoPi = 6.28318530718f;

/** From a to b during a block, reached with the last sample. */
struct Line
{
    Line (float a, float b, int n) noexcept : value (a), step ((b - a) / static_cast<float> (n)) {}
    float at (int i) const noexcept { return value + step * static_cast<float> (i + 1); }
    float value, step;
};

/** A soft limit at 1 / k that leaves small signals alone. */
inline float soften (float x, float k) noexcept { return x / std::sqrt (1.0f + (k * x) * (k * x)); }
inline float gainOf (float decibels) noexcept { return std::exp2 (decibels / 6.0205999f); }

/** A ring of samples in memory that belongs to someone else. Read first, then write. */
struct Delay
{
    float* data = nullptr;
    int size = 0, position = 0;

    void use (float* memory, int n) noexcept { data = memory; size = n; position = 0; }
    void write (float x) noexcept { data[position] = x; if (++position == size) position = 0; }
    /** The value written t samples ago; 1 is the newest. */
    float whole (int t) const noexcept { int i = position - t; if (i < 0) i += size; return data[i]; }
    float read (float t) const noexcept
    {
        t = std::clamp (t, 2.0f, static_cast<float> (size - 3));
        const int i = static_cast<int> (t);
        const float f = t - static_cast<float> (i);
        const float a = whole (i - 1), b = whole (i), c = whole (i + 1), d = whole (i + 2);
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
};

/** Hands out parts of an effect's memory. */
struct Arena
{
    float* data;
    int left;
    void give (Delay& d, int n) noexcept
    {
        n = std::clamp (n, 8, std::max (8, left));
        d.use (data, n);
        data += n;
        left -= n;
    }
};

/** Low-pass of the first order; the high-pass is what it leaves over. */
struct OnePole
{
    float state = 0.0f;
    static float coefficient (float hz, double rate) noexcept { return 1.0f - std::exp (-kTwoPi * std::min (hz, static_cast<float> (0.45 * rate)) / static_cast<float> (rate)); }
    float low (float x, float a) noexcept  { state += a * (x - state); return state; }
    float high (float x, float a) noexcept { return x - low (x, a); }
};

/** A sine that is moved on once per sample. */
struct Oscillator
{
    float phase = 0.0f;
    void move (float cycles) noexcept { phase += cycles; phase -= std::floor (phase); }
    float sine (float offset = 0.0f) const noexcept { return std::sin (kTwoPi * (phase + offset)); }
};

struct Noise
{
    std::uint32_t state = 0x2545f491u;
    float next() noexcept // -1..1
    {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return static_cast<float> (static_cast<std::int32_t> (state)) * (1.0f / 2147483648.0f);
    }
};

/** Seconds for a time control that can follow the tempo. */
inline float timeOf (float seconds, float syncValue, double tempo) noexcept
{
    const double beats = fxSyncBeats (syncValue);
    if (beats <= 0.0) return seconds;
    double t = beats * 60.0 / tempo;
    while (t > 2.0) t *= 0.5; // stays in time when the delay line is too short
    return static_cast<float> (t);
}
}

/** One family of effects. Values arrive in real units, for the start and the end of the block.
    Everything but prepare() runs on the audio thread. */
class FxEffect
{
public:
    static constexpr int kMaxBlock = kChunkSize;
    virtual ~FxEffect() = default;
    virtual void prepare (double sampleRate) = 0;
    /** Begins from silence. The memory has been cleared. */
    virtual void reset (FxType, float* memory, int size) noexcept = 0;
    /** Replaces the sound by the wet signal alone. */
    virtual void process (const float* from, const float* to, double tempo, float* left, float* right, int n) noexcept = 0;
    /** How late the wet signal is, in samples, so that the dry one can wait for it. */
    virtual int latency() const noexcept { return 0; }
};
}
