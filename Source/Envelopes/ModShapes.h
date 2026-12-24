#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <juce_data_structures/juce_data_structures.h>
#include "../Core/Constants.h"

namespace penta
{
/** An envelope made of up to 16 points. It starts from silence, waits at the sustain point while
    the key is down, and always ends at zero. Everything is a float, so it can be shared as a block. */
struct EnvelopePoints
{
    static constexpr int kMax = 16;
    struct Point { float time = 0.1f, level = 0.0f, curve = 0.0f; }; // seconds from the point before; curve -1..1
    float count = 0.0f, sustain = 0.0f, loop = 0.0f;
    Point point[kMax];

    int numPoints() const noexcept    { return juce::jlimit (2, kMax, static_cast<int> (count)); }
    int sustainPoint() const noexcept { return juce::jlimit (0, numPoints() - 2, static_cast<int> (sustain)); }
    int loopPoint() const noexcept    { return juce::jlimit (0, sustainPoint(), static_cast<int> (loop)); }
    /** 0..1 to 0..1; a positive curve moves early, a negative one late. */
    static float bend (float t, float curve) noexcept
    {
        if (std::abs (curve) < 0.01f) return t;
        const float k = -6.0f * curve;
        return (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);
    }
    static EnvelopePoints initial();
    void repair() noexcept;
    void insert (int index, Point) noexcept;
    void remove (int index) noexcept;
};

/** What is drawn by hand in one layer: a cycle for every LFO and the points of every envelope. */
struct ModShapes
{
    static constexpr int kLfoSteps = 64;
    float lfo[kNumLfos][kLfoSteps] {};
    EnvelopePoints envelope[kNumEnvelopes];

    static constexpr int kNumValues = kNumLfos * kLfoSteps + kNumEnvelopes * (3 + 3 * EnvelopePoints::kMax);
    float* data() noexcept             { return reinterpret_cast<float*> (this); }
    const float* data() const noexcept { return reinterpret_cast<const float*> (this); }
    static ModShapes initial();
    void repair() noexcept;
    bool operator== (const ModShapes&) const noexcept;
};
static_assert (std::is_standard_layout_v<ModShapes> && sizeof (ModShapes) == ModShapes::kNumValues * sizeof (float));

/** The shapes of both layers, readable by the audio thread at any time without locks. */
class ModShapeStore
{
public:
    ModShapeStore();
    ModShapes get (int layer) const;                    // not on the audio thread
    void set (int layer, const ModShapes&);             // not on the audio thread
    int getRevision() const noexcept { return revision.load (std::memory_order_acquire); }
    void read (int layer, ModShapes&) const noexcept;   // any thread

    juce::ValueTree save() const;
    void load (const juce::ValueTree&);
    static constexpr const char* kTreeType = "ModShapes";

private:
    std::array<std::atomic<float>, static_cast<size_t> (ModShapes::kNumValues)> values[kNumLayers];
    std::atomic<int> revision { 0 };
};
}
