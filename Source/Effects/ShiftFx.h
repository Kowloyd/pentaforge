#pragma once
#include "FxTools.h"

namespace penta
{
/** Frequency shifter and Ring modulator. */
class ShiftFx final : public FxEffect
{
public:
    void prepare (double r) override { rate = r; }
    void reset (FxType, float*, int) noexcept override;
    void process (const float*, const float*, double, float*, float*, int) noexcept override;

private:
    /** Two rows of all-passes whose outputs are a quarter cycle apart at every frequency. */
    struct Quadrature
    {
        float x1[8] {}, x2[8] {}, y1[8] {}, y2[8] {}, delayed = 0.0f;
        void process (float in, float& real, float& imaginary) noexcept;
    };
    double rate = 44100.0;
    FxType type = FxType::frequencyShifter;
    Quadrature split[2];
    fx::Delay lines[2];
    fx::OnePole tone[2];
    fx::Oscillator carrier[2], lfo;
};
}
