#include "OscillatorColour.h"
#include "VirtualAnalog/BandlimitedTables.h"
#include <algorithm>
#include <cmath>

namespace penta
{
namespace
{
inline double wrapCycle (double p) noexcept // for any finite phase; result in [0, 1]
{
    p -= static_cast<double> (static_cast<long long> (p));
    return p < 0.0 ? p + 1.0 : p;
}
inline float softClip (float x) noexcept // tanh-like, but a fraction of its cost
{
    x = std::clamp (x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
}

float OscillatorColour::drive (Shaper s, float x, float amount) noexcept
{
    const float gain = 1.0f + 9.0f * amount * amount;
    switch (s)
    {
        case Shaper::off:      break;
        case Shaper::fold:     return BandlimitedTables::read (BandlimitedTables::get().sine(), wrapCycle (0.25 * x * gain));
        case Shaper::saturate: return softClip (x * gain) / softClip (gain);
        case Shaper::clip:     return std::clamp (x * gain, -1.0f, 1.0f);
    }
    return x;
}

void OscillatorColour::noteOn (float startPhase) noexcept
{
    subPhase = 0.5 * startPhase;
}

void OscillatorColour::beginBlock (const OscillatorBlock& b, float perSample) noexcept
{
    shaper = static_cast<Shaper> (b.shaper);
    sub.set (b.start.sub, b.end.sub, perSample);
    noise.set (b.start.noise, b.end.noise, perSample);
    shaping.set (b.start.drive, b.end.drive, perSample);
    noiseScale = 0.6f * std::sqrt (static_cast<float> (b.oversampling)); // same loudness after decimation
}

void OscillatorColour::process (float* left, float* right, int n, double subIncrement, bool identical, unsigned& random, const float* feed) noexcept
{
    if (feed != nullptr)
        for (int i = 0; i < n; ++i)
        {
            left[i] += feed[i];
            right[i] += feed[i];
        }
    if (! sub.silent())
        for (int i = 0; i < n; ++i)
        {
            const float s = sub.next() * BandlimitedTables::read (BandlimitedTables::get().sine(), subPhase);
            left[i] += s;
            right[i] += s;
            subPhase += subIncrement;
            if (subPhase >= 1.0) subPhase -= 1.0;
        }
    if (! noise.silent())
        for (int i = 0; i < n; ++i)
        {
            const float s = noise.next() * noiseScale * nextRandom (random);
            left[i] += s;
            right[i] += s;
        }
    if (shaper == Shaper::off) return;

    for (int i = 0; i < n; ++i)
    {
        const float amount = shaping.next();
        left[i] = drive (shaper, left[i], amount);
        right[i] = identical ? left[i] : drive (shaper, right[i], amount);
    }
}
}
