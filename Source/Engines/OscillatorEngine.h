#pragma once
#include <memory>
#include "../Core/Constants.h"

namespace penta
{
/** One oscillator's settings at a control point, in the units an engine works with. */
struct OscillatorFrame
{
    double increment = 0.0; // cycles per rendered (oversampled) sample
    float detune = 0.0f, spread = 0.0f;
    // Virtual Analog; each new engine adds its own values here
    float width = 0.5f, sub = 0.0f, noise = 0.0f, drift = 0.0f, drive = 0.0f;
};

struct OscillatorBlock
{
    const OscillatorFrame& start;
    const OscillatorFrame& end;
    int wave, shaper, unison, oversampling;
    int numSamples; // total length of the process() calls that follow
};

/** Audio-rate connections from other oscillators. Null means not connected. */
struct OscillatorInputs
{
    const float* phase = nullptr;     // added to the phase, in cycles
    const float* frequency = nullptr; // relative change of the increment
    const float* sync = nullptr;      // >= 0 where the driving oscillator restarts
};

/** One sound source inside a voice. All methods except prepare() run on the audio thread:
    no allocation, locks or file access. */
class OscillatorEngine
{
public:
    virtual ~OscillatorEngine() = default;
    virtual void prepare (double sampleRate) = 0;
    virtual void noteOn (float startPhase, unsigned seed) noexcept = 0;
    /** Sets up the ramps for the next numSamples; process() may then deliver them in pieces. */
    virtual void beginBlock (const OscillatorBlock&) noexcept = 0;
    /** Overwrites left and right. syncOut gets the time since a restart (0..1 sample), else -1. */
    virtual void process (const OscillatorInputs&, float* left, float* right, float* syncOut, int numSamples) noexcept = 0;
};

/** Only engines that exist are listed; later phases append, never reorder. */
enum class EngineType { virtualAnalog };

std::unique_ptr<OscillatorEngine> createEngine (EngineType);
}
