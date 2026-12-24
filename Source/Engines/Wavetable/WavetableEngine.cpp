#include "WavetableEngine.h"

namespace penta
{
float WavetableEngine::Reader::read (std::uint32_t phase, float place01, float upper, float warpAmount) const noexcept
{
    const float place = place01 * static_cast<float> (bank->numFrames() - 1);
    const int frame = static_cast<int> (place);
    float mix = place - static_cast<float> (frame);
    if (stepped) mix = std::clamp ((mix - 0.5f) * 10.0f + 0.5f, 0.0f, 1.0f); // steps, but with a short slope instead of a click

    const auto cycle = [&] (std::uint32_t p)
    {
        const float a = bank->read (level, frame, mix, p);
        return upper <= 0.0f ? a : a + upper * (bank->read (level + 1, frame, mix, p) - a);
    };
    if (warp == Warp::off || warpAmount <= 0.0f) return cycle (phase);

    const float p = static_cast<float> (phase * (1.0 / kTwo32));
    if (warp == Warp::bend) // the first half of the wave is squeezed into an ever shorter time
    {
        const float knee = 0.5f - 0.4f * warpAmount;
        return cycle (toPhase (p < knee ? 0.5f * p / knee : 0.5f + 0.5f * (p - knee) / (1.0f - knee)));
    }
    // Formant: several shorter cycles in one period, faded at the end so the period closes smoothly
    const float window = std::min (1.0f, 6.0f * (1.0f - p));
    const float start = cycle (0);
    return start + window * (cycle (toPhase (static_cast<double> (p) * (1.0 + 7.0 * warpAmount))) - start);
}

void WavetableEngine::limitSpectrum (float spectrum, int nyquistLevel, int& level, float& mix) noexcept
{
    constexpr int top = WavetableBank::kLevels - 1;
    const float wanted = static_cast<float> (top) * (1.0f - spectrum);
    level = std::min (static_cast<int> (wanted), top - 1);
    mix = wanted - static_cast<float> (level);
    if (level < nyquistLevel) { level = nyquistLevel; mix = 0.0f; }
}

void WavetableEngine::beginCycle (const OscillatorBlock& b, double top, float perSample, bool firstBlock) noexcept
{
    now.bank = b.table;
    now.stepped = b.steppedFrames;
    now.warp = static_cast<Warp> (b.warp);
    const int nyquist = WavetableBank::levelFor (top);
    limitSpectrum (b.end.spectrum, nyquist, now.level, endMix);

    // A bank other than these two may have been deleted since this voice last used it.
    if (firstBlock || (last.bank != b.table && last.bank != b.previousTable))
    {
        last = now;
        limitSpectrum (b.start.spectrum, nyquist, last.level, lastMix);
        if (last.level != now.level) { last = now; lastMix = endMix; }
    }
    fading = ! (now == last);
    position.set (b.start.position, b.end.position, perSample);
    amount.set (b.start.warp, b.end.warp, perSample);
    levelMix.set (fading ? endMix : lastMix, endMix, perSample);
    fade.set (0.0f, 1.0f, perSample);
}

void WavetableEngine::renderCycle (const OscillatorInputs& in, float* left, float* right, float* sync, int n) noexcept
{
    const auto inRange = [] (float x) { return std::clamp (x, 0.0f, 1.0f); }; // ramps may overshoot by a rounding error
    if (fading)
        renderAll (in, left, right, sync, n, [&] (std::uint32_t p, int i)
        {
            const float mix = fade.at (i), pos = inRange (position.at (i)), w = amount.at (i);
            return mix * now.read (p, pos, endMix, w) + (1.0f - mix) * last.read (p, pos, lastMix, w);
        });
    else if (now.warp == Warp::off && ! now.stepped && levelMix.silent())
        renderAll (in, left, right, sync, n, [&, frames = static_cast<float> (now.bank->numFrames() - 1)] (std::uint32_t p, int i)
        {
            const float place = inRange (position.at (i)) * frames;
            const int f = static_cast<int> (place);
            return now.bank->read (now.level, f, place - static_cast<float> (f), p);
        });
    else
        renderAll (in, left, right, sync, n, [&] (std::uint32_t p, int i) { return now.read (p, inRange (position.at (i)), std::max (0.0f, levelMix.at (i)), amount.at (i)); });

    for (auto* r : { &position, &amount, &levelMix, &fade }) r->skip (n);
}
}
