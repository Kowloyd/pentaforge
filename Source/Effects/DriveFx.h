#pragma once
#include "FxTools.h"

namespace penta
{
/** Distortion, Saturation and Bit crusher. The curves are applied as the slope of their integral
    between two samples, which removes most of the aliasing without delaying the sound. */
class DriveFx final : public FxEffect
{
public:
    void prepare (double r) override { rate = r; }
    void reset (FxType, float*, int) noexcept override;
    void process (const float*, const float*, double, float*, float*, int) noexcept override;

private:
    float shaped (float x, float& before, float hardness) const noexcept;
    void crush (const float*, const float*, float*, float*, int) noexcept;
    double rate = 44100.0;
    FxType type = FxType::distortion;
    fx::OnePole tone[2], lowCut[2], centre[2];
    float before[2] {}, held[2] {}, phase = 1.0f, wait = 1.0f;
    fx::Noise noise;
};
}
