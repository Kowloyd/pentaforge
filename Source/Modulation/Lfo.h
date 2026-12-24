#pragma once
#include <cmath>
#include <cstdint>
#include "../Core/Constants.h"

namespace penta
{
/** A repeatable random number, -1..1, for one step of one LFO. */
inline float lfoNoise (std::int64_t step, std::uint32_t seed) noexcept
{
    auto h = static_cast<std::uint32_t> (step) * 2654435761u ^ seed; // integer hash
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
    return static_cast<float> (h) * (2.0f / 4294967295.0f) - 1.0f;
}

/** LFO as a function of elapsed cycles, so it needs no state beyond a counter. Range -1..1.
    drawn: one cycle of numDrawn values, for the user's own shape. */
inline float lfoValue (LfoShape shape, double cycles, std::uint32_t seed, const float* drawn = nullptr, int numDrawn = 0) noexcept
{
    const double whole = std::floor (cycles);
    const auto step = static_cast<std::int64_t> (whole);
    const auto p = static_cast<float> (cycles - whole);
    switch (shape)
    {
        case LfoShape::sine:       return std::sin (6.2831853f * p);
        case LfoShape::triangle:   return p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
        case LfoShape::saw:        return 1.0f - 2.0f * p;
        case LfoShape::reverseSaw: return 2.0f * p - 1.0f;
        case LfoShape::square:     return p < 0.5f ? 1.0f : -1.0f;
        case LfoShape::sampleHold: return lfoNoise (step, seed);
        case LfoShape::random: // steps of uneven length: each cycle changes its value once more at a random moment
        {
            const float change = 0.5f + 0.4f * lfoNoise (step, seed ^ 0x5bd1e995u);
            return lfoNoise (2 * step + (p < change ? 0 : 1), seed ^ 0x1b873593u);
        }
        case LfoShape::smoothRandom:
        {
            const float a = lfoNoise (step, seed), b = lfoNoise (step + 1, seed);
            return a + (b - a) * p * p * (3.0f - 2.0f * p);
        }
        case LfoShape::drawn:
        {
            if (drawn == nullptr || numDrawn <= 0) return 0.0f;
            const float place = p * static_cast<float> (numDrawn);
            const int i = std::min (numDrawn - 1, static_cast<int> (place));
            const float a = drawn[i], b = drawn[(i + 1) % numDrawn];
            return a + (b - a) * (place - static_cast<float> (i));
        }
    }
    return 0.0f;
}
}
