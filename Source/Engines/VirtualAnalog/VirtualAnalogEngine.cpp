#include "VirtualAnalogEngine.h"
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
constexpr double kTwo32 = 4294967296.0, kTwo64 = kTwo32 * kTwo32;
inline std::uint32_t toPhase (double cycles) noexcept { return static_cast<std::uint32_t> (static_cast<std::int64_t> (cycles * kTwo32)); }
inline std::uint64_t widen (std::uint32_t p) noexcept { return static_cast<std::uint64_t> (p) << 32; }

inline float pulse (const float* saw, std::uint32_t p, float width) noexcept
{
    return 0.7f * (BandlimitedTables::read (saw, p) - BandlimitedTables::read (saw, p + toPhase (width)));
}
inline float pulse (const float* saw, double p, float width) noexcept
{
    // The difference of two saws is a pulse without DC at any width.
    double q = p + width;
    if (q >= 1.0) q -= 1.0;
    return 0.7f * (BandlimitedTables::read (saw, p) - BandlimitedTables::read (saw, q));
}
}

float VirtualAnalogEngine::shape (const BandlimitedTables& t, Wave w, int l, double p, float width) noexcept
{
    switch (w)
    {
        case Wave::sine:     return BandlimitedTables::read (t.sine(), p);
        case Wave::triangle: return BandlimitedTables::read (t.triangle (l), p);
        case Wave::saw:      return BandlimitedTables::read (t.saw (l), p);
        case Wave::pulse:    return pulse (t.saw (l), p, width);
    }
    return 0.0f;
}

namespace
{
inline float softClip (float x) noexcept // tanh-like, but a fraction of its cost
{
    x = std::clamp (x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
}

float VirtualAnalogEngine::drive (Shaper s, float x, float amount) noexcept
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

float VirtualAnalogEngine::random() noexcept
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return static_cast<float> (static_cast<int> (rng)) * (1.0f / 2147483648.0f);
}

void VirtualAnalogEngine::noteOn (float phase, unsigned seed) noexcept
{
    rng = seed * 2654435761u | 1u;
    startPhase = phase - static_cast<float> (static_cast<int> (phase));
    for (int j = 0; j < kMaxUnison; ++j)
    {
        copies[j] = {};
        copies[j].phase = widen (toPhase (startPhase + j * 0.61803399)); // spread phases, so unison starts evenly
        copies[j].drift = random();
        copies[j].driftTarget = random();
    }
    subPhase = 0.5 * startPhase;
    driftCountdown = 0.0f;
    pendingSync = -1.0f;
    fresh = true;
}

void VirtualAnalogEngine::updateDrift (int n) noexcept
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

void VirtualAnalogEngine::beginBlock (const OscillatorBlock& b) noexcept
{
    const float perSample = 1.0f / static_cast<float> (b.numSamples);
    unison = b.unison;
    shaper = static_cast<Shaper> (b.shaper);
    wave = static_cast<Wave> (b.wave);
    blockSize = b.numSamples;

    // Partials always stop at the project's Nyquist frequency, even when oversampled.
    const double top = std::max (b.start.increment, b.end.increment) * b.oversampling;
    level = tables.levelFor (top * (unison > 1 ? 1.03 : 1.0));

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

    width.set (b.start.width, b.end.width, perSample);
    sub.set (b.start.sub, b.end.sub, perSample);
    noise.set (b.start.noise, b.end.noise, perSample);
    shaping.set (b.start.drive, b.end.drive, perSample);
    noiseScale = 0.6f * std::sqrt (static_cast<float> (b.oversampling)); // same loudness after decimation

    if (fresh) { lastWave = wave; lastLevel = level; fresh = false; }
    fading = wave != lastWave || level != lastLevel;
    fade.set (0.0f, 1.0f, perSample);
}

void VirtualAnalogEngine::advance (Copy& c, const OscillatorInputs& in, std::uint32_t* phases, float* syncOut, int n) noexcept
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
            phase += in.frequency != nullptr ? widen (toPhase (move)) : static_cast<std::uint64_t> (inc);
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

template <typename Read>
void VirtualAnalogEngine::renderCopy (Copy& c, const OscillatorInputs& in, float* left, float* right, float* syncOut, int n, Read&& read) noexcept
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
                c.phase = widen (origin + travelled);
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

void VirtualAnalogEngine::process (const OscillatorInputs& in, float* left, float* right, float* syncOut, int n) noexcept
{
    std::fill_n (left, n, 0.0f);
    std::fill_n (right, n, 0.0f);
    const double subIncrement = 0.5 * static_cast<double> (copies[0].increment) / kTwo64;

    for (int j = 0; j < unison; ++j)
    {
        auto* sync = j == 0 ? syncOut : nullptr;
        auto& c = copies[j];
        if (fading)
            renderCopy (c, in, left, right, sync, n, [&] (std::uint32_t fixedPhase, int i)
            {
                const double p = fixedPhase / kTwo32;
                const float mix = fade.at (i), w = width.at (i);
                return mix * shape (tables, wave, level, p, w) + (1.0f - mix) * shape (tables, lastWave, lastLevel, p, w);
            });
        else if (wave == Wave::pulse)
            renderCopy (c, in, left, right, sync, n, [t = tables.saw (level), this] (std::uint32_t p, int i) { return pulse (t, p, width.at (i)); });
        else
        {
            const float* t = wave == Wave::sine ? tables.sine() : wave == Wave::saw ? tables.saw (level) : tables.triangle (level);
            renderCopy (c, in, left, right, sync, n, [t] (std::uint32_t p, int) { return BandlimitedTables::read (t, p); });
        }
    }
    width.skip (n);
    fade.skip (n);

    if (! sub.silent())
        for (int i = 0; i < n; ++i)
        {
            const float s = sub.next() * BandlimitedTables::read (tables.sine(), subPhase);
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
    if (blockSize <= 0) { lastWave = wave; lastLevel = level; }
}
}
