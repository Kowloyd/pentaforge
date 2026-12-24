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
    float sub = 0.0f, noise = 0.0f, drift = 0.0f, drive = 0.0f;
    float width = 0.5f;                                    // Virtual Analog
    float position = 0.0f, spectrum = 1.0f, warp = 0.0f;  // Wavetable
    struct Granular
    {
        float position = 0.0f, speed = 1.0f, seconds = 0.08f, density = 25.0f, positionRandom = 0.0f;
        float pitch = 0.0f, pitchRandom = 0.0f, scatter = 0.0f, spread = 0.0f, shape = 0.5f;
    } granular;
};

class WavetableBank;
struct SampleMap;

struct OscillatorBlock
{
    const OscillatorFrame& start;
    const OscillatorFrame& end;
    int wave, shaper, unison, oversampling;
    int numSamples; // total length of the process() calls that follow
    // Wavetable: previousTable is set while a voice may still have to fade out of a replaced table
    const WavetableBank* table = nullptr;
    const WavetableBank* previousTable = nullptr;
    int warp = 0;
    bool steppedFrames = false;
    // Granular: previousSamples is set in the block where the samples were replaced
    const SampleMap* samples = nullptr;
    const SampleMap* previousSamples = nullptr;
    int key = 60;                 // chooses the zone
    double tempo = 120.0;
    int* grainsLeft = nullptr;    // shared by the whole instrument
    GrainMode grainMode = GrainMode::grains;
    GrainWindow grainWindow = GrainWindow::hann;
    GrainStereo grainStereo = GrainStereo::random;
    GrainSync grainSync = GrainSync::off;
    bool freeze = false, reverse = false;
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
    /** Grains sounding now, for the shared limit. */
    virtual int countGrains() const noexcept { return 0; }
    /** Overwrites left and right. syncOut gets the time since a restart (0..1 sample), else -1. */
    virtual void process (const OscillatorInputs&, float* left, float* right, float* syncOut, int numSamples) noexcept = 0;
};

/** Only engines that exist are listed; later phases append, never reorder. */
enum class EngineType { virtualAnalog, wavetable, granular };
constexpr int kNumEngines = 3;

std::unique_ptr<OscillatorEngine> createEngine (EngineType);
}
