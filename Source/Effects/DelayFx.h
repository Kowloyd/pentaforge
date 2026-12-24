#pragma once
#include "FxTools.h"

namespace penta
{
/** Stereo delay, ping pong and tape delay. A new time is approached gradually, as if a tape
    changed its speed. */
class DelayFx final : public FxEffect
{
public:
    void prepare (double r) override { rate = r; }
    void reset (FxType, float*, int) noexcept override;
    void process (const float*, const float*, double, float*, float*, int) noexcept override;

private:
    double rate = 44100.0;
    FxType type = FxType::stereoDelay;
    fx::Delay lines[2];
    fx::OnePole tone[2], lowCut[2];
    fx::Oscillator wow, flutter;
    float time[2] {};
    bool fresh = true;
};

/** A delay that is read by overlapping grains, each at its own pitch and place. */
class GrainDelayFx final : public FxEffect
{
public:
    void prepare (double r) override { rate = r; }
    void reset (FxType, float*, int) noexcept override;
    void process (const float*, const float*, double, float*, float*, int) noexcept override;

private:
    struct Grain { bool on = false; float delay = 0.0f, drift = 0.0f, age = 0.0f, length = 1.0f, left = 0.0f, right = 0.0f; };
    static constexpr int kGrains = 12;
    double rate = 44100.0;
    fx::Delay lines[2];
    Grain grains[kGrains];
    fx::Noise noise;
    float untilNext = 0.0f;
};
}
