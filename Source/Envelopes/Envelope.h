#pragma once
#include <algorithm>
#include <cmath>
#include "ModShapes.h"

namespace penta
{
/** AHDSR with exponential segments that always continue from the current level. */
class Envelope
{
public:
    struct Settings { float attack, decay, sustain, release, hold = 0.0f, curve = 0.0f; bool loop = false; };

    void prepare (double rate) noexcept { sampleRate = rate; known = false; reset(); }
    void reset() noexcept               { level = 0.0f; stage = Stage::idle; }
    void noteOn() noexcept              { stage = Stage::attack; }
    void noteOff() noexcept             { if (stage != Stage::idle) stage = Stage::release; }

    /** Call once per chunk, before next(). Curve runs from -1 (steep) through 0 to 1 (straight). */
    void update (const Settings& s) noexcept
    {
        const float now[] { s.attack, s.decay, s.release, s.hold, s.curve };
        sustain = s.sustain;
        loop = s.loop;
        if (known && std::equal (now, now + 5, last, [] (float a, float b) { return ! (a < b || a > b); })) return; // the rest is slow to work out
        std::copy_n (now, 5, last);
        known = true;
        attackCurve = kAttackCurve;
        fallCurve = kFallCurve;
        bent = std::abs (s.curve) > 0.0f;
        if (bent) { attackCurve *= std::exp (4.0f * s.curve); fallCurve *= std::exp (8.0f * s.curve); }
        attackCoef  = coefficient (s.attack, attackCurve);
        decayCoef   = coefficient (s.decay, fallCurve);
        releaseCoef = coefficient (s.release, fallCurve);
        holdSamples = static_cast<int> (s.hold * static_cast<float> (sampleRate));
        decaySamples = static_cast<int> (s.decay * static_cast<float> (sampleRate));
    }

    float next() noexcept
    {
        switch (stage)
        {
            case Stage::idle: return 0.0f;
            case Stage::attack:
                level = (1.0f + attackCurve) + (level - (1.0f + attackCurve)) * attackCoef;
                if (level >= 1.0f) { level = 1.0f; stage = holdSamples > 0 ? Stage::hold : Stage::decay; count = 0; }
                break;
            case Stage::hold:
                if (++count >= holdSamples) { stage = Stage::decay; count = 0; }
                break;
            case Stage::decay: // approaches and then follows the sustain level
                if (! bent) level = sustain + (level - sustain) * decayCoef;
                else if (level > sustain + 1.0e-6f)
                {
                    const float aim = sustain - fallCurve * (1.0f - sustain);
                    level = std::max (sustain, aim + (level - aim) * decayCoef);
                }
                else level += (sustain - level) * 0.01f;
                if (loop && ++count >= decaySamples) stage = Stage::attack;
                break;
            case Stage::release:
                level = -fallCurve + (level + fallCurve) * releaseCoef;
                if (level <= 0.0f) { level = 0.0f; stage = Stage::idle; }
                break;
        }
        return level;
    }

    bool isActive() const noexcept    { return stage != Stage::idle; }
    bool isReleasing() const noexcept { return stage == Stage::release; }
    float getLevel() const noexcept   { return level; }

    static constexpr float kAttackCurve = 0.3f;   // larger is more linear
    static constexpr float kFallCurve = 0.0005f;

private:
    enum class Stage { idle, attack, hold, decay, release };

    float coefficient (float seconds, float curve) const noexcept
    {
        const float samples = std::max (1.0f, seconds * static_cast<float> (sampleRate));
        return std::exp (-std::log ((1.0f + curve) / curve) / samples);
    }

    double sampleRate = 44100.0;
    float level = 0.0f, sustain = 1.0f, attackCoef = 0.0f, decayCoef = 0.0f, releaseCoef = 0.0f;
    float attackCurve = kAttackCurve, fallCurve = kFallCurve;
    int holdSamples = 0, decaySamples = 0, count = 0;
    bool loop = false, bent = false, known = false;
    float last[5] {};                             // settings that the coefficients were made from
    Stage stage = Stage::idle;
};

/** Plays an EnvelopePoints shape. Each segment starts from the present level, so nothing jumps. */
class PointEnvelope
{
public:
    void prepare (double rate) noexcept { sampleRate = rate; reset(); }
    void reset() noexcept               { level = 0.0f; stage = Stage::idle; }
    void noteOn() noexcept              { stage = Stage::running; go (0); }
    void noteOff() noexcept             { if (stage == Stage::idle || stage == Stage::release) return; stage = Stage::release; go (std::max (segment, shape.sustainPoint() + 1)); }
    void update (const EnvelopePoints& s, bool shouldLoop) noexcept { shape = s; loop = shouldLoop; }

    float next() noexcept
    {
        if (stage == Stage::idle) return 0.0f;
        const int last = shape.numPoints() - 1;
        if (stage == Stage::waiting)
        {
            level += (shape.point[shape.sustainPoint()].level - level) * 0.01f; // follows edits
            if (loop) { stage = Stage::running; go (std::min (shape.loopPoint() + 1, shape.sustainPoint())); }
            return level;
        }
        segment = std::min (segment, last);
        const auto& p = shape.point[segment];
        elapsed += static_cast<float> (1.0 / sampleRate);
        if (elapsed < p.time) { level = start + (p.level - start) * EnvelopePoints::bend (elapsed / p.time, p.curve); return level; }
        level = p.level;
        if (stage == Stage::running && segment >= shape.sustainPoint())
        {
            if (loop && shape.loopPoint() < shape.sustainPoint()) go (shape.loopPoint() + 1);
            else stage = Stage::waiting;
        }
        else if (segment >= last) { level = 0.0f; stage = Stage::idle; }
        else go (segment + 1);
        return level;
    }

    bool isActive() const noexcept    { return stage != Stage::idle; }
    bool isReleasing() const noexcept { return stage == Stage::release; }
    float getLevel() const noexcept   { return level; }

private:
    enum class Stage { idle, running, waiting, release };
    void go (int s) noexcept { segment = s; elapsed = 0.0f; start = level; }

    EnvelopePoints shape;
    double sampleRate = 44100.0;
    float level = 0.0f, start = 0.0f, elapsed = 0.0f;
    int segment = 0;
    bool loop = false;
    Stage stage = Stage::idle;
};

/** One of a layer's envelopes: AHDSR or breakpoints, decided when a note starts. */
class LayerEnvelope
{
public:
    void prepare (double rate) noexcept { adsr.prepare (rate); points.prepare (rate); }
    void reset() noexcept               { adsr.reset(); points.reset(); }
    void noteOn (bool usePoints, const EnvelopePoints& shape) noexcept
    {
        reset();
        drawn = usePoints;
        if (drawn) { points.update (shape, false); points.noteOn(); }
        else adsr.noteOn();
    }
    void noteOff() noexcept { if (drawn) points.noteOff(); else adsr.noteOff(); }
    /** p: the values of one envelope in the order of penta::env. */
    void update (const float* p, const EnvelopePoints&) noexcept;
    float next() noexcept             { return drawn ? points.next() : adsr.next(); }
    bool isActive() const noexcept    { return drawn ? points.isActive() : adsr.isActive(); }
    bool isReleasing() const noexcept { return drawn ? points.isReleasing() : adsr.isReleasing(); }
    float getLevel() const noexcept   { return drawn ? points.getLevel() : adsr.getLevel(); }

private:
    Envelope adsr;
    PointEnvelope points;
    bool drawn = false;
};
}
