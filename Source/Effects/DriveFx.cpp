#include "DriveFx.h"

namespace penta
{
void DriveFx::reset (FxType t, float*, int) noexcept
{
    type = t;
    for (int c = 0; c < 2; ++c)
    {
        tone[c] = {};
        lowCut[c] = {};
        centre[c] = {};
        before[c] = held[c] = 0.0f;
    }
    phase = wait = 1.0f;
}

float DriveFx::shaped (float x, float& previous, float hardness) const noexcept
{
    const auto curve = [] (float v, float h) { return (1.0f - h) * v / std::sqrt (1.0f + v * v) + h * std::clamp (v, -1.0f, 1.0f); };
    const auto integral = [] (float v, float h)
    {
        const float size = std::abs (v);
        return (1.0f - h) * std::sqrt (1.0f + v * v) + h * (size <= 1.0f ? 0.5f * v * v : size - 0.5f);
    };
    const float d = x - previous, middle = 0.5f * (x + previous);
    const float y = std::abs (d) < 1.0e-3f ? curve (middle, hardness) : (integral (x, hardness) - integral (previous, hardness)) / d;
    previous = x;
    return y;
}

void DriveFx::process (const float* a, const float* b, double, float* left, float* right, int n) noexcept
{
    if (type == FxType::bitCrusher) { crush (a, b, left, right, n); return; }
    const bool hard = type == FxType::distortion;
    const fx::Line drive (fx::gainOf (a[0]), fx::gainOf (b[0]), n), output (fx::gainOf (a[hard ? 5 : 4]), fx::gainOf (b[hard ? 5 : 4]), n);
    const float bright = fx::OnePole::coefficient (b[1], rate), cut = fx::OnePole::coefficient (b[hard ? 4 : 3], rate), still = fx::OnePole::coefficient (8.0f, rate);
    const float hardness = hard ? b[2] : 0.0f, bias = 0.7f * (hard ? b[3] : b[2]);
    // Loud settings are turned down, so that DRIVE changes the colour more than the level.
    const float level = 1.0f / std::sqrt (fx::gainOf (b[0]));
    float* data[] { left, right };
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            const float x = lowCut[c].high (data[c][i], cut) * drive.at (i) + bias;
            const float y = centre[c].high (shaped (x, before[c], hardness), still); // the bias must not leave a constant part
            data[c][i] = tone[c].low (y, bright) * level * output.at (i);
        }
}

void DriveFx::crush (const float* a, const float* b, float* left, float* right, int n) noexcept
{
    const fx::Line drive (fx::gainOf (a[4]), fx::gainOf (b[4]), n), output (fx::gainOf (a[5]), fx::gainOf (b[5]), n);
    const float bright = fx::OnePole::coefficient (b[3], rate), steps = std::exp2 (b[0] - 1.0f);
    const float advance = std::min (1.0f, b[1] / static_cast<float> (rate));
    for (int i = 0; i < n; ++i)
    {
        phase += advance;
        if (phase >= wait)
        {
            phase -= wait;
            wait = std::max (0.2f, 1.0f + 0.8f * b[2] * noise.next());
            const auto coarse = [&] (float x) { return std::round (std::clamp (x * drive.at (i), -1.0f, 1.0f) * steps) / steps; };
            held[0] = coarse (left[i]);
            held[1] = coarse (right[i]);
        }
        left[i] = tone[0].low (held[0], bright) * output.at (i);
        right[i] = tone[1].low (held[1], bright) * output.at (i);
    }
}
}
