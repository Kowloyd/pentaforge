#include "ShiftFx.h"

namespace penta
{
void ShiftFx::Quadrature::process (float in, float& real, float& imaginary) noexcept
{
    // Poles of a well-known half-band Hilbert pair; valid from about 20 Hz up to just below Nyquist
    static constexpr float poles[8] { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f, 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f };
    float out[2];
    for (int row = 0; row < 2; ++row)
    {
        float x = in;
        for (int k = row * 4; k < row * 4 + 4; ++k)
        {
            const float y = poles[k] * poles[k] * (x + y2[k]) - x2[k];
            x2[k] = x1[k]; x1[k] = x;
            y2[k] = y1[k]; y1[k] = y;
            x = y;
        }
        out[row] = x;
    }
    real = delayed; // the first row is one sample behind
    delayed = out[0];
    imaginary = out[1];
}

void ShiftFx::reset (FxType t, float* memory, int size) noexcept
{
    type = t;
    fx::Arena arena { memory, size };
    for (int c = 0; c < 2; ++c)
    {
        split[c] = {};
        arena.give (lines[c], static_cast<int> (0.51 * rate) + 16);
        tone[c] = {};
        carrier[c] = {};
    }
    lfo = {};
}

void ShiftFx::process (const float* a, const float* b, double, float* left, float* right, int n) noexcept
{
    const auto sampleRate = static_cast<float> (rate);
    const float bright = fx::OnePole::coefficient (b[5], rate);
    float* data[] { left, right };
    if (type == FxType::ringModulator)
    {
        const fx::Line octaves (std::log2 (a[0]), std::log2 (b[0]), n);
        const float edge = 1.0f + 12.0f * b[1] * b[1]; // from a sine towards a square
        const float normal = std::sqrt (1.0f + edge * edge) / edge;
        for (int i = 0; i < n; ++i)
        {
            lfo.move (b[2] / sampleRate);
            const float hz = std::exp2 (octaves.at (i) + 2.0f * b[3] * lfo.sine());
            for (int c = 0; c < 2; ++c)
            {
                carrier[c].move (std::min (0.45f, hz * (c == 0 ? 1.0f : 1.0f + 0.5f * b[4]) / sampleRate));
                const float s = carrier[c].sine() * edge;
                data[c][i] = tone[c].low (data[c][i] * normal * s / std::sqrt (1.0f + s * s), bright);
            }
        }
        return;
    }
    const fx::Line shift (a[0] + a[1], b[0] + b[1], n), feedback (a[2], b[2], n), delay (a[3] * sampleRate, b[3] * sampleRate, n);
    for (int i = 0; i < n; ++i)
        for (int c = 0; c < 2; ++c)
        {
            const float back = fx::soften (feedback.at (i) * lines[c].read (delay.at (i)), 0.5f);
            float real, imaginary;
            split[c].process (data[c][i] + back, real, imaginary);
            carrier[c].move (shift.at (i) * (c == 0 ? 1.0f : 1.0f - 2.0f * b[4]) / sampleRate); // SPREAD turns the right side the other way
            const float y = real * carrier[c].sine (0.25f) + imaginary * carrier[c].sine();
            lines[c].write (y);
            data[c][i] = tone[c].low (y, bright);
        }
}
}
