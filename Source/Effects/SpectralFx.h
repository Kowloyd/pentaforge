#pragma once
#include <vector>
#include "FxTools.h"

namespace penta
{
/** Works on the spectrum: smears it in time, holds it, moves it, and removes what is weak. */
class SpectralFx final : public FxEffect
{
public:
    void prepare (double) override;
    void reset (FxType, float*, int) noexcept override;
    void process (const float*, const float*, double, float*, float*, int) noexcept override;
    int latency() const noexcept override { return kSize; }

private:
    static constexpr int kOrder = 10, kSize = 1 << kOrder, kHop = kSize / 4, kBins = kSize / 2 + 1;
    struct Channel
    {
        std::vector<float> input, output, level, phase; // rings of kSize, and one value per bin
    };
    void frame (Channel&, const float* values) noexcept;
    void transform (bool back) noexcept;

    Channel channels[2];
    std::vector<float> window, real, imaginary, turnReal, turnImaginary, newLevel, newPhase;
    std::vector<int> reversed;
    fx::Noise noise;
    int position = 0;
};
}
