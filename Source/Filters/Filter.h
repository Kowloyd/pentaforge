#pragma once
#include <vector>
#include "../Core/Constants.h"
#include "StateVariableFilter.h"

namespace penta
{
/** Continuous settings of one filter at one moment. */
struct FilterFrame
{
    float hz = 1000.0f, resonance = 0.0f, drive = 0.0f, morph = 0.0f, input = 1.0f, output = 1.0f; // gains are linear
};

/** One stereo filter of any model. Settings move in a straight line from `a` to `b` during a call. */
class Filter
{
public:
    static constexpr int kMaxBlock = kChunkSize * kMaxOversampling;

    void prepare (double highestRate); // allocates the comb's delay line
    void reset() noexcept;
    void process (FilterModel, const FilterFrame& a, const FilterFrame& b, double rate, float* left, float* right, int n) noexcept;

    /** These create new partials by themselves, even without drive. */
    static bool isNonlinear (FilterModel m) noexcept { return m == FilterModel::ladder || m == FilterModel::sem || m == FilterModel::diode; }
    static bool usesMorph (FilterModel m) noexcept
    {
        return m == FilterModel::comb || m == FilterModel::formant || m == FilterModel::stateVariable || m == FilterModel::sem;
    }
    /** A soft limit at 1 / k that leaves small signals alone. */
    static float soften (float x, float k) noexcept { return x / std::sqrt (1.0f + (k * x) * (k * x)); }

private:
    struct Channel
    {
        StateVariableFilter classic;
        StateVariableFilter::Section section[3];
        float pole[4] {};
        std::vector<float> delay;
        float damped = 0.0f;
    };
    template <typename Fn> void each (float* left, float* right, int n, Fn&&) noexcept;

    Channel channels[2];
    int writePosition = 0;
    bool delayUsed = false;
};

/** The three filters of a layer and the way the signal takes through them. */
class FilterBank
{
public:
    void prepare (double highestRate) { for (auto& f : filters) f.prepare (highestRate); }
    void reset() noexcept             { for (auto& f : filters) f.reset(); }
    void process (const FilterModel* models, FilterRouting, const FilterFrame* a, const FilterFrame* b, double rate, float* left, float* right, int n) noexcept;

private:
    void parallel (int first, int last, const FilterModel*, const FilterFrame* a, const FilterFrame* b, double rate, float* left, float* right, int n) noexcept;
    Filter filters[kNumFilters];
};
}
