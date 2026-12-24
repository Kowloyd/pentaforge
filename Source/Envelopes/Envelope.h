#pragma once
#include <algorithm>
#include <cmath>

namespace penta
{
/** ADSR with exponential segments that always continue from the current level. */
class Envelope
{
public:
    struct Settings { float attack, decay, sustain, release; };

    void prepare (double rate) noexcept { sampleRate = rate; reset(); }
    void reset() noexcept               { level = 0.0f; stage = Stage::idle; }
    void noteOn() noexcept              { stage = Stage::attack; }
    void noteOff() noexcept             { if (stage != Stage::idle) stage = Stage::release; }

    /** Call once per chunk, before next(). */
    void update (const Settings& s) noexcept
    {
        attackCoef  = coefficient (s.attack, kAttackCurve);
        decayCoef   = coefficient (s.decay, kFallCurve);
        releaseCoef = coefficient (s.release, kFallCurve);
        sustain = s.sustain;
    }

    float next() noexcept
    {
        switch (stage)
        {
            case Stage::idle: return 0.0f;
            case Stage::attack:
                level = (1.0f + kAttackCurve) + (level - (1.0f + kAttackCurve)) * attackCoef;
                if (level >= 1.0f) { level = 1.0f; stage = Stage::decay; }
                break;
            case Stage::decay: // approaches and then follows the sustain level
                level = sustain + (level - sustain) * decayCoef;
                break;
            case Stage::release:
                level = -kFallCurve + (level + kFallCurve) * releaseCoef;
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
    enum class Stage { idle, attack, decay, release };

    float coefficient (float seconds, float curve) const noexcept
    {
        const float samples = std::max (1.0f, seconds * static_cast<float> (sampleRate));
        return std::exp (-std::log ((1.0f + curve) / curve) / samples);
    }

    double sampleRate = 44100.0;
    float level = 0.0f, sustain = 1.0f, attackCoef = 0.0f, decayCoef = 0.0f, releaseCoef = 0.0f;
    Stage stage = Stage::idle;
};
}
