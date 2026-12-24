#include "CyclicEngine.h"
#include "VirtualAnalog/BandlimitedTables.h"
#include <algorithm>
#include <cmath>

namespace penta
{
namespace
{
inline double wrap (double p) noexcept // for any finite phase; result in [0, 1]
{
    p -= static_cast<double> (static_cast<long long> (p));
    return p < 0.0 ? p + 1.0 : p;
}
}

namespace
{
inline float softClip (float x) noexcept // tanh-like, but a fraction of its cost
{
    x = std::clamp (x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
}

float CyclicEngine::drive (Shaper s, float x, float amount) noexcept
{
    const float gain = 1.0f + 9.0f * amount * amount;
    switch (s)
    {
        case Shaper::off:      break;
        case Shaper::fold:     return BandlimitedTables::read (BandlimitedTables::get().sine(), wrap (0.25 * x * gain));
        case Shaper::saturate: return softClip (x * gain) / softClip (gain);
        case Shaper::clip:     return std::clamp (x * gain, -1.0f, 1.0f);
    }
    return x;
}

float CyclicEngine::random() noexcept
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return static_cast<float> (static_cast<int> (rng)) * (1.0f / 2147483648.0f);
}

void CyclicEngine::noteOn (float phase, unsigned seed) noexcept
{
    rng = seed * 2654435761u | 1u;
    startPhase = phase - static_cast<float> (static_cast<int> (phase));
    for (int j = 0; j < kMaxUnison; ++j)
    {
        copies[j] = {};
        copies[j].phase = widenPhase (toPhase (startPhase + j * 0.61803399)); // spread phases, so unison starts evenly
        copies[j].drift = random();
        copies[j].driftTarget = random();
    }
    subPhase = 0.5 * startPhase;
    driftCountdown = 0.0f;
    pendingSync = -1.0f;
    fresh = true;
}

void CyclicEngine::updateDrift (int n) noexcept
{
    const auto a = static_cast<float> (1.0 - std::exp (-n / (0.25 * sampleRate)));
    driftCountdown -= static_cast<float> (n);
    const bool renew = driftCountdown <= 0.0f;
    if (renew) driftCountdown += static_cast<float> (0.2 * sampleRate);
    for (auto& c : copies)
    {
        if (renew) c.driftTarget = random();
        c.drift += a * (c.driftTarget - c.drift);
    }
}

void CyclicEngine::beginBlock (const OscillatorBlock& b) noexcept
{
    const float perSample = 1.0f / static_cast<float> (b.numSamples);
    unison = b.unison;
    shaper = static_cast<Shaper> (b.shaper);
    blockSize = b.numSamples;

    const auto increment = [&] (const OscillatorFrame& f, int j)
    {
        const float place = unison > 1 ? 2.0f * static_cast<float> (j) / static_cast<float> (unison - 1) - 1.0f : 0.0f;
        const float cents = 50.0f * f.detune * place + 15.0f * f.drift * copies[j].drift;
        return std::abs (cents) < 1.0e-6f ? f.increment : f.increment * std::exp2 (cents / 1200.0);
    };
    const auto gains = [&] (const OscillatorFrame& f, int j, float& l, float& r)
    {
        const float norm = 1.0f / std::sqrt (static_cast<float> (unison));
        if (unison == 1) { l = r = 1.0f; return; }
        const float place = f.spread * (2.0f * static_cast<float> (j) / static_cast<float> (unison - 1) - 1.0f);
        const float angle = (place + 1.0f) * 0.78539816f;
        l = norm * 1.41421356f * std::cos (angle);
        r = norm * 1.41421356f * std::sin (angle);
    };

    // Below half a cycle per sample, so the signed 64-bit range always suffices.
    const auto fixed = [] (double inc) { return static_cast<std::int64_t> (std::min (inc, 0.49) * kTwo64); };
    for (int j = 0; j < unison; ++j) copies[j].increment = fixed (increment (b.start, j));
    updateDrift (std::max (1, b.numSamples / b.oversampling));
    for (int j = 0; j < unison; ++j)
    {
        auto& c = copies[j];
        c.incrementStep = (fixed (increment (b.end, j)) - c.increment) / b.numSamples;
        float l1, r1;
        gains (b.start, j, c.gainL, c.gainR);
        gains (b.end, j, l1, r1);
        c.stepL = (l1 - c.gainL) * perSample;
        c.stepR = (r1 - c.gainR) * perSample;
    }

    sub.set (b.start.sub, b.end.sub, perSample);
    noise.set (b.start.noise, b.end.noise, perSample);
    shaping.set (b.start.drive, b.end.drive, perSample);
    noiseScale = 0.6f * std::sqrt (static_cast<float> (b.oversampling)); // same loudness after decimation

    // Partials always stop at the project's Nyquist frequency, even when oversampled.
    const double top = std::max (b.start.increment, b.end.increment) * b.oversampling * (unison > 1 ? 1.03 : 1.0);
    beginCycle (b, top, perSample, fresh);
    fresh = false;
}

void CyclicEngine::advance (Copy& c, const OscillatorInputs& in, std::uint32_t* phases, float* syncOut, int n) noexcept
{
    auto phase = c.phase;
    auto inc = c.increment;
    const auto step = c.incrementStep;

    if (in.frequency == nullptr && syncOut == nullptr) // the usual case, kept free of branches
        for (int i = 0; i < n; ++i)
        {
            phases[i] = static_cast<std::uint32_t> (phase >> 32);
            inc += step;
            phase += static_cast<std::uint64_t> (inc);
        }
    else
    {
        float restart = pendingSync;
        for (int i = 0; i < n; ++i)
        {
            phases[i] = static_cast<std::uint32_t> (phase >> 32);
            inc += step;
            double move = static_cast<double> (inc) / kTwo64;
            if (in.frequency != nullptr) move *= 1.0 + in.frequency[i];
            const double next = static_cast<double> (phase) / kTwo64 + move;
            phase += in.frequency != nullptr ? widenPhase (toPhase (move)) : static_cast<std::uint64_t> (inc);
            if (syncOut != nullptr)
            {
                syncOut[i] = restart;
                restart = next >= 1.0 ? static_cast<float> (std::min ((next - std::floor (next)) / move, 1.0)) : -1.0f;
            }
        }
        if (syncOut != nullptr) pendingSync = restart;
    }
    if (in.phase != nullptr)
        for (int i = 0; i < n; ++i) phases[i] += toPhase (in.phase[i]);
    c.phase = phase;
    c.increment = inc;
}

void CyclicEngine::process (const OscillatorInputs& in, float* left, float* right, float* syncOut, int n) noexcept
{
    std::fill_n (left, n, 0.0f);
    std::fill_n (right, n, 0.0f);
    const double subIncrement = 0.5 * static_cast<double> (copies[0].increment) / kTwo64;

    renderCycle (in, left, right, syncOut, n);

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
            const float s = noise.next() * noiseScale * random();
            left[i] += s;
            right[i] += s;
        }
    if (shaper != Shaper::off)
    {
        const bool mono = unison == 1; // both channels are then identical
        for (int i = 0; i < n; ++i)
        {
            const float amount = shaping.next();
            left[i] = drive (shaper, left[i], amount);
            right[i] = mono ? left[i] : drive (shaper, right[i], amount);
        }
    }

    blockSize -= n;
    if (blockSize <= 0) endCycle();
}
}
