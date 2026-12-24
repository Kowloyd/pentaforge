#pragma once
#include "../CyclicEngine.h"
#include "BandlimitedTables.h"

namespace penta
{
/** Sine, triangle, saw and variable pulse. */
class VirtualAnalogEngine final : public CyclicEngine
{
public:
    /** One sample of a shape. The GUI draws with this, so it shows what is played. */
    static float shape (const BandlimitedTables&, Wave, int level, std::uint32_t phase, float width) noexcept;

private:
    void beginCycle (const OscillatorBlock&, double, float, bool) noexcept override;
    void renderCycle (const OscillatorInputs&, float*, float*, float*, int) noexcept override;
    void endCycle() noexcept override { lastWave = wave; lastLevel = level; }

    const BandlimitedTables& tables = BandlimitedTables::get();
    Wave wave = Wave::saw, lastWave = Wave::saw;
    int level = 0, lastLevel = 0;
    bool fading = false;
    Ramp width, fade;
};
}
