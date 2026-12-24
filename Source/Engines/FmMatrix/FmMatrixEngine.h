#pragma once
#include "../CyclicEngine.h"
#include "../../Envelopes/Envelope.h"
#include "../../SampleManager/Sample.h"
#include "FmPatch.h"

namespace penta
{
/** Six operators that modulate each other in any combination. Operator 6 is calculated first,
    so a chain from high to low has no delay. Connections the other way, which can close a loop,
    are kLate oversampled samples late (0.02 ms), which lets loops be calculated in short runs. */
class FmMatrixEngine final : public OscillatorEngine
{
public:
    void prepare (double rate) override;
    void noteOn (float startPhase, unsigned seed) noexcept override;
    void beginBlock (const OscillatorBlock&) noexcept override;
    void process (const OscillatorInputs&, float*, float*, float*, int) noexcept override;

    /** Two cycles of the sound at full envelopes, for displays. Not for the audio thread. */
    static void preview (const FmPatch&, const OscillatorFrame::Fm&, float position, const WavetableBank*, const SampleMap*, float* out, int length);

private:
    struct Operator
    {
        std::uint32_t phase = 0;
        double increment = 0.0;
        double samplePosition = 0.0, period = 0.0; // Sample wave: frames, and frames per cycle
        Envelope envelope;
        float before = 0.0f;                       // the output two samples ago, for feedback
        Ramp gain, heardL, heardR;
        float reached = 0.0f;                      // gain at the end of the last block, calculated or not
        float heard = 0.0f;                        // smoothed share of the output
        FmWave wave = FmWave::sine;
        int level = 0;                             // of the band-limited tables
        bool used = false;
    };
    struct Connection { int from; FmLink type; Ramp amount; };

    static constexpr int kLate = 4;
    static constexpr int kMaxBlock = kChunkSize * kMaxOversampling;

    /** Finds operators that wait for each other, and an order for everything else. */
    void findOrder() noexcept;
    /** Calculates one operator for n samples from `begin`. Fixed is n where the compiler knows it, else 0. */
    template <int Fixed>
    void run (int index, const OscillatorInputs&, int begin, int n) noexcept;
    template <int Fixed, typename Wave>
    void runWave (Operator&, float* out, const OscillatorInputs&, int begin, int n, const Ramp* feedback, bool bent, bool strong, Wave) noexcept;
    void chooseMedia (const OscillatorBlock&) noexcept;

    double sampleRate = 44100.0;
    OscillatorColour colour;
    Operator ops[kNumOperators];
    float amounts[kNumOperators][kNumOperators] {};    // smoothed
    FmLink types[kNumOperators][kNumOperators] {};     // a type changes only while its amount is near zero
    Connection connections[kNumOperators][kNumOperators];
    int numConnections[kNumOperators] {};
    bool fresh = true;
    int order[kNumOperators] {}, groupEnd[kNumOperators] {}, numGroups = 0; // groups of operators in a loop, in the order of calculation
    float signal[kNumOperators][kMaxBlock + kLate] {}; // outputs, after the last kLate values of the block before
    float offsets[kMaxBlock] {}, bends[kMaxBlock] {}, strengths[kMaxBlock] {};
    float startPhase = 0.0f, normal = 1.0f;
    std::uint32_t basePhase = 0;
    double baseIncrement = 0.0, subIncrement = 0.0;
    unsigned rng = 1;
    int blockLeft = 0;

    // The oscillator's table and sample, which operators can use as waves
    const WavetableBank* table = nullptr;
    const WavetableBank* nextTable = nullptr;
    const SampleMap* nextMap = nullptr;
    std::uint64_t mapID = 0;
    const SampleZone* zone = nullptr;
    int key = 60;
    bool changeAfterBlock = false;
    float mediaLevel = 1.0f;
    Ramp media, position;
};
}
