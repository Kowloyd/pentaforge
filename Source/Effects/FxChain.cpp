#include "FxChain.h"
#include "DelayFx.h"
#include "DriveFx.h"
#include "ReverbFx.h"
#include "ShiftFx.h"
#include "SpectralFx.h"
#include "SweepFx.h"
#include "ToolFx.h"

namespace penta
{
namespace { constexpr int kDryLength = 2048; } // longer than the latency of any effect

FxSlot::FxSlot()
{
    const auto put = [this] (Family f, std::unique_ptr<FxEffect> e) { effects[static_cast<size_t> (f)] = std::move (e); };
    put (Family::reverb, std::make_unique<ReverbFx>());
    put (Family::delay, std::make_unique<DelayFx>());
    put (Family::grains, std::make_unique<GrainDelayFx>());
    put (Family::sweep, std::make_unique<SweepFx>());
    put (Family::drive, std::make_unique<DriveFx>());
    put (Family::shift, std::make_unique<ShiftFx>());
    put (Family::spectral, std::make_unique<SpectralFx>());
    put (Family::tool, std::make_unique<ToolFx>());
}

FxSlot::Family FxSlot::familyOf (FxType t) noexcept
{
    switch (t)
    {
        case FxType::reverb: case FxType::room: case FxType::hall: case FxType::plate: case FxType::shimmer: case FxType::warpReverb: return Family::reverb;
        case FxType::stereoDelay: case FxType::pingPong: case FxType::tapeDelay: return Family::delay;
        case FxType::grainDelay: return Family::grains;
        case FxType::chorus: case FxType::phaser: case FxType::flanger: case FxType::comb: return Family::sweep;
        case FxType::distortion: case FxType::saturation: case FxType::bitCrusher: return Family::drive;
        case FxType::frequencyShifter: case FxType::ringModulator: return Family::shift;
        case FxType::spectral: return Family::spectral;
        case FxType::imager: case FxType::compressor: case FxType::eq: case FxType::off: break;
    }
    return Family::tool;
}

void FxSlot::prepare (double r)
{
    rate = r;
    memory.assign (static_cast<size_t> (4.1 * r) + 64, 0.0f); // two channels of two seconds
    for (auto& d : dry) d.assign (kDryLength, 0.0f);
    for (auto& e : effects) e->prepare (r);
    reset();
}

void FxSlot::reset() noexcept
{
    active = coming = FxType::off;
    fade = 0.0f;
    cleared = 0;
    dryPosition = filling = 0;
    fresh = true;
    for (auto& d : dry) std::fill (d.begin(), d.end(), 0.0f);
}

void FxSlot::process (const FxSettings& wanted, double tempo, float* left, float* right, int n) noexcept
{
    if (active == FxType::off && wanted.type == FxType::off) { fresh = true; return; }

    // Change of effect: fade out, clean the memory over several blocks, fade in.
    if (wanted.type != active && fade <= 0.0f)
    {
        if (coming != wanted.type) { coming = wanted.type; cleared = 0; }
        if (coming == FxType::off) active = FxType::off;
        else
        {
            const int part = std::min (32768, static_cast<int> (memory.size()) - cleared);
            std::fill_n (memory.begin() + cleared, part, 0.0f);
            cleared += part;
            if (cleared >= static_cast<int> (memory.size()))
            {
                active = coming;
                effect().reset (active, memory.data(), static_cast<int> (memory.size()));
                for (auto& d : dry) std::fill (d.begin(), d.end(), 0.0f);
                cleared = 0;
                filling = effect().latency();
                fresh = true;
            }
        }
        if (wanted.type != active || active == FxType::off) return;
    }

    const FxSettings before = fresh ? wanted : now;
    if (fresh) now = wanted;
    fresh = false;
    const auto follow = static_cast<float> (1.0 - std::exp (-static_cast<double> (n) / (0.02 * rate)));
    const auto glide = [follow] (float& x, float to) { x += follow * (to - x); if (std::abs (to - x) < 1.0e-5f) x = to; };
    glide (now.mix, wanted.mix);
    now.stereo = wanted.stereo;
    if (wanted.type == active) for (int k = 0; k < kNumFxControls; ++k) glide (now.control[k], wanted.control[k]);

    const auto& info = fxInfo (active);
    float from[kNumFxControls], to[kNumFxControls];
    for (int k = 0; k < kNumFxControls; ++k)
    {
        const auto& c = info.control[k];
        const bool steps = c.unit == FxUnit::sync || c.unit == FxUnit::onOff || c.unit == FxUnit::number; // these must not pass through the values between
        from[k] = c.valueAt (steps ? wanted.control[k] : before.control[k]);
        to[k] = c.valueAt (steps ? wanted.control[k] : now.control[k]);
    }

    float wetL[FxEffect::kMaxBlock], wetR[FxEffect::kMaxBlock];
    for (int i = 0; i < n; ++i)
    {
        const float mid = 0.5f * (left[i] + right[i]), side = 0.5f * (left[i] - right[i]);
        switch (now.stereo)
        {
            case FxStereo::middle: wetL[i] = wetR[i] = mid; break;
            case FxStereo::sides:  wetL[i] = wetR[i] = side; break;
            case FxStereo::stereo: case FxStereo::left: case FxStereo::right: wetL[i] = left[i]; wetR[i] = right[i]; break;
        }
    }
    effect().process (from, to, tempo, wetL, wetR, n);

    const int late = effect().latency();
    const fx::Line mix (before.mix, now.mix, n);
    const float direction = (wanted.type == active ? 1.0f : -1.0f) / static_cast<float> (0.012 * rate);
    for (int i = 0; i < n; ++i)
    {
        float l = left[i], r = right[i];
        if (late > 0)
        {
            const auto w = static_cast<size_t> (dryPosition), p = static_cast<size_t> ((dryPosition - late + kDryLength) & (kDryLength - 1));
            dry[0][w] = l;
            dry[1][w] = r;
            // The dry sound must not jump when the effect comes in, so it slides over with the fade.
            l += fade * (dry[0][p] - l);
            r += fade * (dry[1][p] - r);
            dryPosition = (dryPosition + 1) & (kDryLength - 1);
        }
        if (filling > 0) --filling;
        else fade = std::clamp (fade + direction, 0.0f, 1.0f);
        const float m = mix.at (i) * fade;
        const float mid = 0.5f * (l + r), side = 0.5f * (l - r);
        float outL = l, outR = r;
        switch (now.stereo)
        {
            case FxStereo::stereo: outL = l + m * (wetL[i] - l); outR = r + m * (wetR[i] - r); break;
            case FxStereo::middle: outL = side + mid + m * (wetL[i] - mid); outR = mid - side + m * (wetR[i] - mid); break;
            case FxStereo::sides:  { const float s = side + m * (0.5f * (wetL[i] + wetR[i]) - side); outL = mid + s; outR = mid - s; break; }
            case FxStereo::left:   outL = l + m * (wetL[i] - l); break;
            case FxStereo::right:  outR = r + m * (wetR[i] - r); break;
        }
        left[i] = outL;
        right[i] = outR;
    }
}

//==============================================================================
void FxChain::prepare (double r)
{
    rate = r;
    for (auto& s : slots) s.prepare (r);
    quiet = 0;
}
void FxChain::reset() noexcept
{
    for (auto& s : slots) s.reset();
    quiet = 0;
}

void FxChain::process (const FxSettings (&settings)[kNumFxSlots], double tempo, float* left, float* right, int n) noexcept
{
    const auto silent = [&] { for (int i = 0; i < n; ++i) if (std::abs (left[i]) > 1.0e-7f || std::abs (right[i]) > 1.0e-7f) return false; return true; };
    const bool nothingIn = silent();
    if (nothingIn && quiet > static_cast<int> (2.6 * rate)) return; // longer than the longest delay line can hold back an echo
    for (int k = 0; k < kNumFxSlots; ++k) slots[k].process (settings[k], tempo, left, right, n);
    quiet = nothingIn && silent() ? quiet + n : 0;
}
}
