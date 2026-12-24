#include "ReverbFx.h"

namespace penta
{
namespace
{
// Milliseconds without common factors, so that echoes never pile up
constexpr float kLengths[8] { 29.71f, 37.11f, 41.17f, 43.73f, 53.39f, 61.79f, 67.93f, 73.17f };
constexpr float kDiffusion[2][4] { { 4.77f, 3.59f, 12.73f, 9.31f }, { 5.13f, 3.17f, 11.93f, 8.71f } };
float sizeFactor (float size) noexcept { return 0.35f + 1.3f * size; }
}

void ReverbFx::reset (FxType t, float* memory, int size) noexcept
{
    type = t;
    switch (t)
    {
        case FxType::room:  character = 0.33f; density = 0.55f; break;
        case FxType::hall:  character = 1.35f; density = 0.65f; break;
        case FxType::plate: character = 0.62f; density = 0.72f; break;
        case FxType::shimmer:
        case FxType::warpReverb: character = 1.2f; density = 0.65f; break;
        default: character = 1.0f; density = 0.62f; break;
    }
    fx::Arena arena { memory, size };
    const auto samples = [this] (float ms) { return static_cast<int> (ms * 0.001f * static_cast<float> (rate)) + 8; };
    for (int k = 0; k < kLines; ++k) arena.give (lines[k], samples (kLengths[k] * character * 1.65f + 14.0f)); // with room for movement
    for (int c = 0; c < 2; ++c)
    {
        for (int k = 0; k < kDiffusers; ++k) arena.give (diffusers[c][k], samples (kDiffusion[c][k]));
        arena.give (preDelay[c], samples (255.0f));
        lowCut[c] = {};
    }
    arena.give (pitch, samples (140.0f));
    for (auto& d : damping) d = {};
    movement[0].phase = 0.0f;
    movement[1].phase = 0.25f;
    pitchPhase = pitched = 0.0f;
}

void ReverbFx::process (const float* a, const float* b, double, float* left, float* right, int n) noexcept
{
    using fx::Line;
    const bool shimmer = type == FxType::shimmer, warp = type == FxType::warpReverb;
    const auto perMs = static_cast<float> (0.001 * rate);
    const bool frozen = warp && b[3] > 0.5f;
    const float decay = std::max (0.05f, b[1]);

    float gain[kLines];
    for (int k = 0; k < kLines; ++k)
    {
        const float seconds = kLengths[k] * 0.001f * character * sizeFactor (b[0]);
        gain[k] = frozen ? 1.0f : std::pow (10.0f, -3.0f * seconds / decay);
    }
    const Line size (sizeFactor (a[0]) * character * perMs, sizeFactor (b[0]) * character * perMs, n);
    const Line pre (a[3] * static_cast<float> (rate) + 2.0f, b[3] * static_cast<float> (rate) + 2.0f, n);
    const float damp = frozen ? 1.0f : fx::OnePole::coefficient (b[2], rate);
    const float cut = fx::OnePole::coefficient (shimmer || warp ? 120.0f : b[4], rate);
    const float depth = warp ? b[4] * b[4] * 10.0f * perMs : b[5] * 0.7f * perMs;
    const float speed = (warp ? 0.17f + 0.9f * b[4] : 0.55f) / static_cast<float> (rate);
    const float grit = warp && ! frozen ? 0.2f + 3.0f * b[5] * b[5] : 0.05f; // never quite 0: the loop then has a ceiling
    const float window = 60.0f * perMs, ratio = shimmer ? std::exp2 (b[4] / 12.0f) : 1.0f;
    const float fold = 1.0f / std::sqrt (8.0f);

    for (int i = 0; i < n; ++i)
    {
        float in[2] { left[i], right[i] };
        for (int c = 0; c < 2; ++c)
        {
            if (! shimmer && ! warp)
            {
                preDelay[c].write (in[c]);
                in[c] = preDelay[c].read (pre.at (i));
            }
            in[c] = lowCut[c].high (in[c], cut);
            for (auto& d : diffusers[c])
            {
                const float old = d.whole (d.size), x = in[c] - density * old;
                d.write (x);
                in[c] = old + density * x;
            }
            if (frozen) in[c] = 0.0f;
        }

        movement[0].move (speed);
        movement[1].move (speed * 0.73f);
        const float sway[4] { movement[0].sine(), movement[1].sine(), -movement[0].sine (0.31f), -movement[1].sine (0.17f) };
        float y[kLines];
        for (int k = 0; k < kLines; ++k)
        {
            const float t = kLengths[k] * size.at (i) + depth * (1.0f + sway[k & 3]);
            y[k] = damping[k].low (lines[k].read (t), damp) * gain[k];
        }
        left[i]  = 0.5f * (y[0] - y[2] + y[4] - y[6]);
        right[i] = 0.5f * (y[1] - y[3] + y[5] - y[7]);

        for (int span = 1; span < kLines; span *= 2) // the matrix: sums and differences in three rounds
            for (int k = 0; k < kLines; ++k)
                if ((k & span) == 0) { const float p = y[k], q = y[k + span]; y[k] = p + q; y[k + span] = p - q; }

        if (shimmer)
        {
            // Two crossfading taps that run through the past at another speed
            pitch.write (left[i] + right[i]);
            pitchPhase += (1.0f - ratio) / window;
            pitchPhase -= std::floor (pitchPhase);
            const float other = pitchPhase < 0.5f ? pitchPhase + 0.5f : pitchPhase - 0.5f;
            const float w = std::sin (0.5f * fx::kTwoPi * pitchPhase);
            pitched = pitch.read (3.0f + pitchPhase * window) * w * w + pitch.read (3.0f + other * window) * (1.0f - w * w);
            pitched = 0.45f * b[3] * fx::soften (pitched, 0.7f); // limited, so this second way around cannot run away
        }
        for (int k = 0; k < kLines; ++k)
        {
            const float x = y[k] * fold + 0.4f * in[k & 1] + (k < 4 ? pitched : 0.0f);
            lines[k].write (fx::soften (x, grit));
        }
    }
}
}
