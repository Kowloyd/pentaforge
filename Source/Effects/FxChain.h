#pragma once
#include <memory>
#include <vector>
#include "FxTools.h"

namespace penta
{
/** The settings of one slot at one moment: positions 0..1, so they can be modulated and smoothed alike. */
struct FxSettings
{
    FxType type = FxType::off;
    FxStereo stereo = FxStereo::stereo;
    float mix = 0.5f, control[kNumFxControls] {};
};

/** One place in a chain. It can become any effect; a change is hidden behind a short fade. */
class FxSlot
{
public:
    FxSlot();
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (const FxSettings&, double tempo, float* left, float* right, int n) noexcept;

private:
    enum class Family { reverb, delay, grains, sweep, drive, shift, spectral, tool, count };
    static Family familyOf (FxType) noexcept;
    FxEffect& effect() noexcept { return *effects[static_cast<size_t> (familyOf (active))]; }

    std::unique_ptr<FxEffect> effects[static_cast<size_t> (Family::count)];
    std::vector<float> memory;   // belongs to whichever effect is in use
    std::vector<float> dry[2];   // waits for effects that are late
    double rate = 44100.0;
    FxType active = FxType::off, coming = FxType::off;
    int cleared = 0;             // how much of the memory is clean, while an effect is being changed
    int dryPosition = 0, filling = 0; // filling: samples until the dry ring holds only sound
    float fade = 0.0f;           // 0: only the dry sound
    FxSettings now;              // smoothed
    bool fresh = true;
};

/** Slots in a row. It rests while nothing comes in and nothing is ringing. */
class FxChain
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (const FxSettings (&)[kNumFxSlots], double tempo, float* left, float* right, int n) noexcept;

private:
    FxSlot slots[kNumFxSlots];
    double rate = 44100.0;
    int quiet = 0; // samples of silence
};
}
