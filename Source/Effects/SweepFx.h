#pragma once
#include "FxTools.h"

namespace penta
{
/** Chorus, Flanger, Phaser and Comb filter: short delays and all-passes that move. */
class SweepFx final : public FxEffect
{
public:
    void prepare (double r) override { rate = r; }
    void reset (FxType, float*, int) noexcept override;
    void process (const float*, const float*, double, float*, float*, int) noexcept override;

private:
    void phaser (const float*, const float*, float*, float*, int) noexcept;
    void comb (const float*, const float*, float*, float*, int) noexcept;
    static constexpr int kMaxStages = 12;
    double rate = 44100.0;
    FxType type = FxType::chorus;
    fx::Delay lines[2];
    fx::OnePole tone[2];
    fx::Oscillator lfo;
    float stages[2][kMaxStages] {}, last[2] {};
};
}
