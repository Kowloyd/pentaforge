#include "ToolFx.h"

namespace penta
{
void ToolFx::reset (FxType t, float* memory, int size) noexcept
{
    type = t;
    fx::Arena arena { memory, size };
    arena.give (haas, static_cast<int> (0.031 * rate) + 16);
    for (auto& b : bands) b = {};
    bass = {};
    reduction = 0.0f;
}

void ToolFx::Biquad::design (Shape shape, float hz, float gainDb, float q, double sampleRate) noexcept
{
    const float A = std::exp2 (gainDb / 12.0412f), w = fx::kTwoPi * std::min (hz, static_cast<float> (0.45 * sampleRate)) / static_cast<float> (sampleRate);
    const float c = std::cos (w), alpha = std::sin (w) / (2.0f * q), root = 2.0f * std::sqrt (A) * alpha;
    float a0 = 1.0f;
    switch (shape)
    {
        case Shape::peak:
            a0 = 1.0f + alpha / A;
            b0 = 1.0f + alpha * A; b1 = -2.0f * c; b2 = 1.0f - alpha * A;
            a1 = -2.0f * c;        a2 = 1.0f - alpha / A;
            break;
        case Shape::low:
            a0 = (A + 1.0f) + (A - 1.0f) * c + root;
            b0 = A * ((A + 1.0f) - (A - 1.0f) * c + root); b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * c); b2 = A * ((A + 1.0f) - (A - 1.0f) * c - root);
            a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * c);    a2 = (A + 1.0f) + (A - 1.0f) * c - root;
            break;
        case Shape::high:
            a0 = (A + 1.0f) - (A - 1.0f) * c + root;
            b0 = A * ((A + 1.0f) + (A - 1.0f) * c + root); b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * c); b2 = A * ((A + 1.0f) + (A - 1.0f) * c - root);
            a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * c);     a2 = (A + 1.0f) - (A - 1.0f) * c - root;
            break;
    }
    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
}

void ToolFx::process (const float* a, const float* b, double, float* left, float* right, int n) noexcept
{
    if (type == FxType::imager) { imager (a, b, left, right, n); return; }
    if (type == FxType::compressor) { compressor (a, b, left, right, n); return; }
    bands[0].design (Biquad::Shape::low, b[1], b[0], 0.7071f, rate);
    bands[1].design (Biquad::Shape::peak, b[3], b[2], b[4], rate);
    bands[2].design (Biquad::Shape::high, 6000.0f, b[5], 0.7071f, rate);
    for (int i = 0; i < n; ++i)
        for (auto& band : bands)
        {
            left[i] = band.process (left[i], 0);
            right[i] = band.process (right[i], 1);
        }
}

void ToolFx::imager (const float* a, const float* b, float* left, float* right, int n) noexcept
{
    const fx::Line width (a[0], b[0], n), late (a[2] * static_cast<float> (rate), b[2] * static_cast<float> (rate), n), balance (a[3], b[3], n);
    const fx::Line middle (fx::gainOf (a[4]), fx::gainOf (b[4]), n), sides (fx::gainOf (a[5]), fx::gainOf (b[5]), n);
    const float below = fx::OnePole::coefficient (b[1], rate);
    for (int i = 0; i < n; ++i)
    {
        haas.write (right[i]);
        const float t = late.at (i), r = t < 1.0f ? right[i] + (haas.read (2.0f) - right[i]) * t : haas.read (t + 1.0f);
        const float mid = 0.5f * (left[i] + r) * middle.at (i);
        const float side = bass.high (0.5f * (left[i] - r), below) * width.at (i) * sides.at (i); // low tones stay in the middle
        const float p = balance.at (i);
        left[i] = (mid + side) * std::min (1.0f, 1.0f - p);
        right[i] = (mid - side) * std::min (1.0f, 1.0f + p);
    }
}

void ToolFx::compressor (const float* a, const float* b, float* left, float* right, int n) noexcept
{
    const float threshold = b[0], slope = 1.0f / b[1] - 1.0f, knee = std::max (0.01f, b[4]);
    const auto speed = [this] (float seconds) { return static_cast<float> (1.0 - std::exp (-1.0 / (static_cast<double> (seconds) * rate))); };
    const float attack = speed (b[2]), release = speed (b[3]);
    const fx::Line makeup (fx::gainOf (a[5]), fx::gainOf (b[5]), n);
    for (int i = 0; i < n; ++i)
    {
        const float loud = std::max (std::abs (left[i]), std::abs (right[i])); // both sides get the same gain, so the image stays
        const float over = 6.0205999f * std::log2 (loud + 1.0e-6f) - threshold;
        const float wanted = over <= -0.5f * knee ? 0.0f : over >= 0.5f * knee ? slope * over : slope * (over + 0.5f * knee) * (over + 0.5f * knee) / (2.0f * knee);
        reduction += (wanted < reduction ? attack : release) * (wanted - reduction);
        const float g = fx::gainOf (reduction) * makeup.at (i);
        left[i] *= g;
        right[i] *= g;
    }
}
}
