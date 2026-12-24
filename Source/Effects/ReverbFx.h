#pragma once
#include "FxTools.h"

namespace penta
{
/** Reverb, Room, Hall, Plate, Shimmer and Warp reverb: eight delay lines that feed each other
    through a matrix which keeps their energy, behind a row of diffusers. */
class ReverbFx final : public FxEffect
{
public:
    void prepare (double r) override { rate = r; }
    void reset (FxType, float*, int) noexcept override;
    void process (const float*, const float*, double, float*, float*, int) noexcept override;

private:
    static constexpr int kLines = 8, kDiffusers = 4;
    double rate = 44100.0;
    FxType type = FxType::reverb;
    float character = 1.0f, density = 0.6f; // length of the lines, strength of the diffusers
    fx::Delay lines[kLines], diffusers[2][kDiffusers], preDelay[2], pitch;
    fx::OnePole damping[kLines], lowCut[2];
    fx::Oscillator movement[2];
    float pitchPhase = 0.0f, pitched = 0.0f;
};
}
