#pragma once
#include "../CyclicEngine.h"
#include "WavetableBank.h"

namespace penta
{
/** Scans a wavetable, with a continuous limit on its spectrum and a phase warp. */
class WavetableEngine final : public CyclicEngine
{
public:
    /** What a voice reads at one moment. The GUI uses the same function for its displays. */
    struct Reader
    {
        const WavetableBank* bank = nullptr;
        int level = 0;        // richest set of partials in use
        bool stepped = false;
        Warp warp = Warp::off;

        float read (std::uint32_t phase, float position, float levelMix, float amount) const noexcept;
        bool operator== (const Reader& o) const noexcept { return bank == o.bank && level == o.level && stepped == o.stepped && warp == o.warp; }
    };
    /** spectrum 1 keeps every partial; each step down removes the highest ones, to a sine at 0. */
    static void limitSpectrum (float spectrum, int nyquistLevel, int& level, float& levelMix) noexcept;

private:
    void beginCycle (const OscillatorBlock&, double, float, bool) noexcept override;
    void renderCycle (const OscillatorInputs&, float*, float*, float*, int) noexcept override;
    void endCycle() noexcept override { last = now; lastMix = endMix; }

    Reader now, last;
    bool fading = false;
    float endMix = 0.0f, lastMix = 0.0f;
    Ramp position, amount, levelMix, fade;
};
}
