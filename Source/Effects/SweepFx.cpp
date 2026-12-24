#include "SweepFx.h"

namespace penta
{
void SweepFx::reset (FxType t, float* memory, int size) noexcept
{
    type = t;
    fx::Arena arena { memory, size };
    for (int c = 0; c < 2; ++c)
    {
        arena.give (lines[c], static_cast<int> (0.12 * rate) + 16);
        tone[c] = {};
        last[c] = 0.0f;
        for (auto& s : stages[c]) s = 0.0f;
    }
    lfo = {};
}

void SweepFx::process (const float* a, const float* b, double, float* left, float* right, int n) noexcept
{
    if (type == FxType::phaser) { phaser (a, b, left, right, n); return; }
    if (type == FxType::comb) { comb (a, b, left, right, n); return; }

    const bool chorus = type == FxType::chorus;
    const auto sampleRate = static_cast<float> (rate);
    const fx::Line delay (a[2] * sampleRate, b[2] * sampleRate, n), depth (a[1], b[1], n), feedback (a[3], b[3], n);
    const float bright = fx::OnePole::coefficient (b[5], rate), offset = 0.25f * b[4];
    float* data[] { left, right };
    for (int i = 0; i < n; ++i)
    {
        lfo.move (b[0] / sampleRate);
        for (int c = 0; c < 2; ++c)
        {
            const float side = c == 0 ? 0.0f : offset, d = delay.at (i), swing = depth.at (i) * (chorus ? 0.6f : 0.9f);
            float wet = lines[c].read (d * (1.0f + swing * lfo.sine (side)) + 2.0f);
            if (chorus) // two more voices at other places in the cycle
                wet = 0.6f * (wet + lines[c].read (d * 1.31f * (1.0f + swing * lfo.sine (side + 0.33f)) + 2.0f) + lines[c].read (d * 1.67f * (1.0f + swing * lfo.sine (side + 0.67f)) + 2.0f));
            lines[c].write (data[c][i] + fx::soften (feedback.at (i) * (chorus ? 0.55f : 1.0f) * wet, 0.3f));
            data[c][i] = tone[c].low (wet, bright);
        }
    }
}

void SweepFx::phaser (const float* a, const float* b, float* left, float* right, int n) noexcept
{
    const auto sampleRate = static_cast<float> (rate);
    const int count = std::clamp (static_cast<int> (b[4]) & ~1, 2, kMaxStages); // pairs make the notches
    const fx::Line feedback (a[3], b[3], n);
    float* data[] { left, right };
    float g0[2], g1[2];
    const auto coefficient = [&] (const float* v, float side)
    {
        const float hz = std::clamp (v[2] * std::exp2 (2.0f * v[1] * lfo.sine (side)), 20.0f, 0.45f * sampleRate);
        const float t = std::tan (0.5f * fx::kTwoPi * hz / sampleRate);
        return (t - 1.0f) / (t + 1.0f);
    };
    for (int c = 0; c < 2; ++c) g0[c] = coefficient (a, c == 0 ? 0.0f : 0.25f * b[5]);
    lfo.move (b[0] * static_cast<float> (n) / sampleRate);
    for (int c = 0; c < 2; ++c) g1[c] = coefficient (b, c == 0 ? 0.0f : 0.25f * b[5]);
    for (int c = 0; c < 2; ++c)
    {
        const fx::Line g (g0[c], g1[c], n);
        for (int i = 0; i < n; ++i)
        {
            float x = data[c][i] + fx::soften (feedback.at (i) * last[c], 0.5f);
            const float k = g.at (i);
            for (int s = 0; s < count; ++s)
            {
                const float y = k * x + stages[c][s];
                stages[c][s] = x - k * y;
                x = y;
            }
            last[c] = x;
            data[c][i] = x; // together with the dry sound this gives the notches
        }
    }
}

void SweepFx::comb (const float* a, const float* b, float* left, float* right, int n) noexcept
{
    const auto sampleRate = static_cast<float> (rate);
    const float damp = 1.0f - 0.9f * b[2], late = 0.9f * b[2] / damp; // the damping delays low tones by this much
    const fx::Line feedback (a[1], b[1], n);
    const float limit = static_cast<float> (lines[0].size - 4);
    float* data[] { left, right };
    const auto length = [&] (const float* v, float side) { return std::clamp (sampleRate / (v[0] * std::exp2 (side * v[3] / 1200.0f + v[5] * lfo.sine (0.25f * (side + 1.0f)))) - late, 3.0f, limit); };
    const float l0[2] { length (a, -1.0f), length (a, 1.0f) };
    lfo.move (b[4] * static_cast<float> (n) / sampleRate);
    for (int c = 0; c < 2; ++c)
    {
        const fx::Line t (l0[c], length (b, c == 0 ? -1.0f : 1.0f), n);
        for (int i = 0; i < n; ++i)
        {
            const float g = feedback.at (i);
            const float y = data[c][i] * std::sqrt (1.0f - g * g) + g * tone[c].low (lines[c].read (t.at (i)), damp);
            lines[c].write (y);
            data[c][i] = y;
        }
    }
}
}
