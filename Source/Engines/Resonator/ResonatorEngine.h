#pragma once
#include "../OscillatorColour.h"
#include "ModalModel.h"

namespace penta
{
/** Physical modelling by modal synthesis: an exciter sets a bank of decaying resonances in
    motion. Other oscillators can take the exciter's place through the Feed connection. */
class ResonatorEngine final : public OscillatorEngine
{
public:
    void prepare (double rate) override { sampleRate = rate; }
    void noteOn (float startPhase, unsigned seed) noexcept override;
    void beginBlock (const OscillatorBlock&) noexcept override;
    void process (const OscillatorInputs&, float*, float*, float*, int) noexcept override;
    int countModes() const noexcept override { return running; }

private:
    static constexpr int kLanes = 4; // modes are handled in fours, which compilers turn into vector code
    static_assert (kMaxModes % kLanes == 0);
    using Bank = std::array<float, kMaxModes>;

    void strike() noexcept;
    float excitation() noexcept;     // the next sample of a strike, or 0
    void updateModes (const OscillatorBlock&) noexcept;
    void turnModes (float amount) noexcept; // FM: turns every mode a little further, without changing its size
    void advance (size_t modes, const float* gainA, float a, const float* gainB, float b, const float* gainC, float c, float loop) noexcept;
    static float weighted (const float* state, const float* gain, size_t modes) noexcept;
    static float limit (float) noexcept;

    double sampleRate = 44100.0, renderRate = 44100.0;
    OscillatorColour colour;
    ModalModel model;
    ModalModel::Settings settings;
    Exciter exciter = Exciter::strike;

    // One rotating, shrinking pair per mode, and what it needs
    Bank re {}, im {}, cosine {}, sine {}, angle {};
    Bank strikeGain {}, noiseGain {}, audioGain {}, loopGain {};
    Bank outL {}, outR {}, stepL {}, stepR {};
    int running = 0, keep = 0;       // modes being calculated, and how many are to stay; multiples of kLanes
    double lastIncrement = 0.0;
    float lastSpread = -1.0f;
    bool fresh = true, panning = false;

    int strikeLength = 0, strikeAge = 0;
    float strikeScale = 0.0f, bumpStep = 0.0f, hardness = 0.5f, rootSeconds = 0.0f;
    Ramp level, wet, feedback;
    float last = 0.0f;               // output one sample ago, for the feedback
    double phase = 0.0, increment = 0.0, subIncrement = 0.0;
    unsigned rng = 1;
};
}
