#include "VirtualAnalogEngine.h"

namespace penta
{
namespace
{
inline float pulse (const float* saw, std::uint32_t p, float width) noexcept
{
    // The difference of two saws is a pulse without DC at any width.
    return 0.7f * (BandlimitedTables::read (saw, p) - BandlimitedTables::read (saw, p + toPhase (width)));
}
}

float VirtualAnalogEngine::shape (const BandlimitedTables& t, Wave w, int l, std::uint32_t p, float width) noexcept
{
    switch (w)
    {
        case Wave::sine:     return BandlimitedTables::read (t.sine(), p);
        case Wave::triangle: return BandlimitedTables::read (t.triangle (l), p);
        case Wave::saw:      return BandlimitedTables::read (t.saw (l), p);
        case Wave::pulse:    return pulse (t.saw (l), p, width);
    }
    return 0.0f;
}

void VirtualAnalogEngine::beginCycle (const OscillatorBlock& b, double top, float perSample, bool firstBlock) noexcept
{
    wave = static_cast<Wave> (b.wave);
    level = tables.levelFor (top);
    if (firstBlock) endCycle();
    fading = wave != lastWave || level != lastLevel;
    width.set (b.start.width, b.end.width, perSample);
    fade.set (0.0f, 1.0f, perSample);
}

void VirtualAnalogEngine::renderCycle (const OscillatorInputs& in, float* left, float* right, float* sync, int n) noexcept
{
    if (fading)
        renderAll (in, left, right, sync, n, [this] (std::uint32_t p, int i)
        {
            const float mix = fade.at (i), w = width.at (i);
            return mix * shape (tables, wave, level, p, w) + (1.0f - mix) * shape (tables, lastWave, lastLevel, p, w);
        });
    else if (wave == Wave::pulse)
        renderAll (in, left, right, sync, n, [t = tables.saw (level), this] (std::uint32_t p, int i) { return pulse (t, p, width.at (i)); });
    else
    {
        const float* t = wave == Wave::sine ? tables.sine() : wave == Wave::saw ? tables.saw (level) : tables.triangle (level);
        renderAll (in, left, right, sync, n, [t] (std::uint32_t p, int) { return BandlimitedTables::read (t, p); });
    }
    width.skip (n);
    fade.skip (n);
}
}
