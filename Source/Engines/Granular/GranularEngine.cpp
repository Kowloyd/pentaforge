#include "GranularEngine.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace penta
{
namespace
{
constexpr int kWindowSize = 512, kNumWindows = 4;

/** Symmetric windows, calculated once. Both ends are zero. */
const std::array<std::array<float, kWindowSize + 2>, kNumWindows>& windowTables()
{
    static const auto tables = []
    {
        std::array<std::array<float, kWindowSize + 2>, kNumWindows> t {};
        for (size_t i = 0; i <= kWindowSize; ++i)
        {
            const double x = static_cast<double> (i) / kWindowSize, side = 1.0 - std::abs (2.0 * x - 1.0);
            const auto gauss = [] (double u) { return std::exp (-0.5 * u * u / (0.35 * 0.35)); };
            t[0][i] = static_cast<float> (0.5 - 0.5 * std::cos (6.283185307179586 * x));
            t[1][i] = static_cast<float> (side);
            t[2][i] = static_cast<float> ((gauss (1.0 - side) - gauss (1.0)) / (1.0 - gauss (1.0)));
            const double edge = std::min (1.0, side * 5.0); // flat for 80 % of its length
            t[3][i] = static_cast<float> (edge * edge * (3.0 - 2.0 * edge));
        }
        for (auto& w : t) w[kWindowSize] = w[kWindowSize + 1] = 0.0f;
        return t;
    }();
    return tables;
}

double beatsOf (GrainSync s) noexcept
{
    switch (s)
    {
        case GrainSync::off:              break;
        case GrainSync::quarter:          return 1.0;
        case GrainSync::eighth:           return 0.5;
        case GrainSync::eighthTriplet:    return 1.0 / 3.0;
        case GrainSync::sixteenth:        return 0.25;
        case GrainSync::sixteenthTriplet: return 1.0 / 6.0;
        case GrainSync::thirtySecond:     return 0.125;
    }
    return 0.0;
}
float mix (float a, float b, float t) noexcept { return a + (b - a) * t; }
}

GranularEngine::GranularEngine() { windowTables(); } // built here, never on the audio thread

float GranularEngine::window (GrainWindow type, float t, float shape) noexcept
{
    const float peak = 0.04f + 0.92f * shape;
    const float x = t < peak ? 0.5f * t / peak : 0.5f + 0.5f * (t - peak) / (1.0f - peak);
    const float place = std::clamp (x, 0.0f, 1.0f) * static_cast<float> (kWindowSize);
    const auto i = static_cast<size_t> (place);
    const auto& w = windowTables()[static_cast<size_t> (type)];
    return w[i] + (place - static_cast<float> (i)) * (w[i + 1] - w[i]);
}

void GranularEngine::noteOn (float startPhase, unsigned seed) noexcept
{
    rng = seed * 2654435761u | 1u;
    colour.noteOn (startPhase);
    active = 0;
    playing = false;
    fading = false;
    fresh = true;
}

void GranularEngine::restart (const SampleMap* m, int noteKey) noexcept
{
    active = 0;
    fading = false;
    map = m;
    mapID = m != nullptr ? m->id : 0;
    key = noteKey;
    zone = m != nullptr ? m->find (noteKey) : nullptr;
    travelled = untilNext = 0.0;
    playing = zone != nullptr;
    if (playing) head = static_cast<double> (to.position) * regionLength();
}

void GranularEngine::beginBlock (const OscillatorBlock& b) noexcept
{
    const float perSample = 1.0f / static_cast<float> (b.numSamples);
    colour.beginBlock (b, perSample);
    subIncrement = 0.5 * b.start.increment;
    renderRate = sampleRate * b.oversampling;
    oversampling = b.oversampling;
    blockSize = blockLeft = b.numSamples;
    from = b.start.granular;
    to = b.end.granular;
    mode = b.grainMode;
    windowType = b.grainWindow;
    stereo = b.grainStereo;
    frozen = b.freeze;
    grainsLeft = b.grainsLeft;

    // IDs are compared through pointers that are valid now; our own may be long gone.
    const std::uint64_t wantedID = b.samples != nullptr ? b.samples->id : 0;
    if (fresh) { restart (b.samples, b.key); fresh = false; }
    else if (wantedID != mapID)
    {
        if (zone != nullptr && b.previousSamples != nullptr && b.previousSamples->id == mapID)
        {
            fading = true; // play this block to its end from the old samples, going silent
            nextMap = b.samples;
        }
        else restart (b.samples, b.key);
    }
    if (zone == nullptr) return;

    backwards = b.reverse != zone->reverse;
    zoneGain = std::pow (10.0f, zone->gain * 0.05f);
    const double rootHz = 440.0 * std::exp2 ((zone->root - 69 - zone->tune * 0.01) / 12.0);
    period = zone->audio->sampleRate / rootHz;
    const auto ratioOf = [this] (const OscillatorFrame& f) { return f.increment * period * std::exp2 (f.granular.pitch / 12.0f); };
    ratio = ratioOf (b.start);
    ratioStep = (ratioOf (b.end) - ratio) * perSample;

    const double beats = beatsOf (b.grainSync);
    const double seconds = beats > 0.0 ? beats * 60.0 / b.tempo : 1.0 / std::max (1.0f, to.density);
    interval = std::max (1.0, seconds * renderRate);
}

void GranularEngine::spawn (int i) noexcept
{
    if (active >= kMaxGrains || grainsLeft == nullptr || *grainsLeft < oversampling) return; // CPU protection
    *grainsLeft -= oversampling;

    const float t = static_cast<float> (blockSize - blockLeft + i) / static_cast<float> (blockSize);
    const double region = regionLength(), rate = std::max (1.0e-6, ratioAt (i));
    auto& g = grains[active++];
    g = {};
    g.wait = i;
    g.window = windowType;
    g.shape = mix (from.shape, to.shape, t);
    const float seconds = mix (from.seconds, to.seconds, t);
    g.length = std::max (16, static_cast<int> (seconds * renderRate));
    const float detune = std::exp2 (nextRandom (rng) * mix (from.pitchRandom, to.pitchRandom, t)); // up to an octave each way
    g.level = zone->audio->levelFor (rate * detune);

    // Where in the region this grain begins
    const double speed = frozen ? 0.0 : mix (from.speed, to.speed, t) * zone->audio->sampleRate / renderRate;
    double x = mix (from.position, to.position, t) * region + travelled + speed * i
             + 0.5 * nextRandom (rng) * mix (from.positionRandom, to.positionRandom, t) * region;
    double loopStart = zone->loopStart - zone->start, loopEnd = zone->loopEnd - zone->start;
    if (backwards) { const double s = region - loopEnd; loopEnd = region - loopStart; loopStart = s; } // in playing order
    if (zone->loop && x >= loopEnd) x = loopStart + std::fmod (x - loopStart, std::max (1.0, loopEnd - loopStart));
    x -= std::floor (x / region) * region;
    const double span = g.length * rate * detune;
    x = std::min (x, std::max (0.0, region - span)); // a grain that fits the region stays inside it
    g.position = backwards ? zone->end - 1 - x : zone->start + x;
    g.tune = backwards ? -detune : detune;

    float side = 0.0f;
    if (stereo == GrainStereo::random) side = nextRandom (rng);
    else { side = otherSide ? 1.0f : -1.0f; otherSide = ! otherSide; }
    const float angle = (side * mix (from.spread, to.spread, t) + 1.0f) * 0.78539816f; // equal power
    const float overlap = static_cast<float> (g.length / interval);
    const float gain = zoneGain * 1.41421356f / std::sqrt (std::max (1.0f, overlap)); // dense clouds are not louder
    g.gainL = gain * std::cos (angle);
    g.gainR = gain * std::sin (angle);
}

void GranularEngine::renderGrains (const OscillatorInputs& in, float* left, float* right, float* syncOut, int n) noexcept
{
    if (! fading)
    {
        if (in.sync != nullptr) // each cycle of the driving oscillator starts a grain
        {
            for (int i = 0; i < n; ++i)
                if (in.sync[i] >= 0.0f) { spawn (i); if (syncOut != nullptr) syncOut[i] = in.sync[i]; }
        }
        else
        {
            while (untilNext < n)
            {
                const int i = std::max (0, static_cast<int> (untilNext));
                spawn (i);
                if (syncOut != nullptr) syncOut[i] = 0.0f;
                const float t = static_cast<float> (blockSize - blockLeft + i) / static_cast<float> (blockSize);
                untilNext += std::max (1.0, interval * (1.0 + 0.95 * nextRandom (rng) * mix (from.scatter, to.scatter, t)));
            }
            untilNext -= n;
        }
    }
    if (! frozen) travelled += n * static_cast<double> (to.speed) * zone->audio->sampleRate / renderRate;
    if (travelled > 1.0e9) travelled = 0.0;

    const auto& audio = *zone->audio;
    for (int k = 0; k < active;)
    {
        auto& g = grains[k];
        const float perSample = 1.0f / static_cast<float> (g.length);
        for (int i = g.wait; i < n && g.age < g.length; ++i, ++g.age)
        {
            const float w = window (g.window, static_cast<float> (g.age) * perSample, g.shape);
            const double at = g.position + (in.phase != nullptr ? in.phase[i] * period : 0.0);
            const float l = audio.read (g.level, 0, at);
            left[i] += w * g.gainL * l;
            right[i] += w * g.gainR * (audio.numChannels > 1 ? audio.read (g.level, 1, at) : l);
            const double move = in.frequency != nullptr ? 1.0 + in.frequency[i] : 1.0;
            g.position += ratioAt (i) * g.tune * move;
        }
        g.wait = 0;
        if (g.age >= g.length) { g = grains[--active]; if (grainsLeft != nullptr) *grainsLeft += oversampling; }
        else ++k;
    }
}

void GranularEngine::renderSampler (const OscillatorInputs& in, float* left, float* right, float* syncOut, int n) noexcept
{
    const auto& audio = *zone->audio;
    const double region = regionLength();
    // In playing order, so the same code runs forwards and backwards
    double loopStart = zone->loopStart - zone->start, loopEnd = zone->loopEnd - zone->start;
    if (backwards) { const double s = region - loopEnd; loopEnd = region - loopStart; loopStart = s; }
    const double loopLength = loopEnd - loopStart;
    const bool looping = zone->loop && loopLength >= 32.0;
    const double blend = looping ? std::min ({ 0.01 * audio.sampleRate, 0.5 * loopLength, loopStart }) : 0.0;
    const int level = audio.levelFor (ratioAt (n - 1));
    const auto read = [&] (int channel, double x) { return audio.read (level, channel, backwards ? zone->end - 1 - x : zone->start + x); };

    for (int i = 0; i < n && playing; ++i)
    {
        if (in.sync != nullptr && in.sync[i] >= 0.0f)
        {
            head = static_cast<double> (to.position) * region;
            if (syncOut != nullptr) syncOut[i] = in.sync[i];
        }
        const double at = head + (in.phase != nullptr ? in.phase[i] * period : 0.0);
        float l = read (0, at), r = audio.numChannels > 1 ? read (1, at) : l;
        if (blend > 1.0 && head > loopEnd - blend) // fade into what comes before the loop, so the jump back is seamless
        {
            const float t = static_cast<float> (std::min (1.0, (head - (loopEnd - blend)) / blend));
            const float l2 = read (0, at - loopLength), r2 = audio.numChannels > 1 ? read (1, at - loopLength) : l2;
            l = mix (l, l2, t);
            r = mix (r, r2, t);
        }
        const float gain = looping ? zoneGain : zoneGain * static_cast<float> (std::clamp ((region - head) / 64.0, 0.0, 1.0));
        left[i] += l * gain;
        right[i] += r * gain;

        head = std::max (0.0, head + ratioAt (i) * (in.frequency != nullptr ? 1.0 + in.frequency[i] : 1.0));
        if (looping && head >= loopEnd)
        {
            head = loopStart + std::fmod (head - loopStart, loopLength);
            if (syncOut != nullptr && i + 1 < n) syncOut[i + 1] = 0.0f;
        }
        else if (! looping && head >= region) playing = false;
    }
}

void GranularEngine::process (const OscillatorInputs& in, float* left, float* right, float* syncOut, int n) noexcept
{
    std::fill_n (left, n, 0.0f);
    std::fill_n (right, n, 0.0f);
    if (syncOut != nullptr) std::fill_n (syncOut, n, -1.0f);

    if (zone != nullptr)
    {
        if (mode == GrainMode::grains) renderGrains (in, left, right, syncOut, n);
        else                           renderSampler (in, left, right, syncOut, n);
        ratio += ratioStep * n;
        if (fading)
            for (int i = 0; i < n; ++i)
            {
                const float g = std::max (0.0f, static_cast<float> (blockLeft - i - 1) / static_cast<float> (blockSize));
                left[i] *= g;
                right[i] *= g;
            }
    }
    colour.process (left, right, n, subIncrement, false, rng);

    blockLeft -= n;
    if (blockLeft <= 0 && fading) restart (nextMap, key);
}
}
