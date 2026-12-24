#pragma once
#include "FxTools.h"

namespace penta
{
/** Stereo imager, Compressor and EQ. */
class ToolFx final : public FxEffect
{
public:
    void prepare (double r) override { rate = r; }
    void reset (FxType, float*, int) noexcept override;
    void process (const float*, const float*, double, float*, float*, int) noexcept override;

private:
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, s1[2] {}, s2[2] {};
        enum class Shape { low, peak, high };
        void design (Shape, float hz, float gainDb, float q, double rate) noexcept;
        float process (float x, int c) noexcept
        {
            const float y = b0 * x + s1[c];
            s1[c] = b1 * x - a1 * y + s2[c];
            s2[c] = b2 * x - a2 * y;
            return y;
        }
    };
    void imager (const float*, const float*, float*, float*, int) noexcept;
    void compressor (const float*, const float*, float*, float*, int) noexcept;
    double rate = 44100.0;
    FxType type = FxType::eq;
    Biquad bands[3];
    fx::Delay haas;
    fx::OnePole bass;
    float reduction = 0.0f; // dB, 0 or below
};
}
