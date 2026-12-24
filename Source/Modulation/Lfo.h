#pragma once
#include <cmath>
#include <cstdint>
#include "../Core/Constants.h"

namespace penta
{
/** LFO as a function of elapsed cycles, so it needs no state beyond a counter. Range -1..1. */
inline float lfoValue (LfoShape shape, double cycles, std::uint32_t seed) noexcept
{
    const double whole = std::floor (cycles);
    const auto p = static_cast<float> (cycles - whole);
    switch (shape)
    {
        case LfoShape::sine:     return std::sin (6.2831853f * p);
        case LfoShape::triangle: return p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
        case LfoShape::saw:      return 1.0f - 2.0f * p;
        case LfoShape::square:   return p < 0.5f ? 1.0f : -1.0f;
        case LfoShape::sampleHold:
        {
            auto h = static_cast<std::uint32_t> (static_cast<std::int64_t> (whole)) * 2654435761u ^ seed; // integer hash
            h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
            return static_cast<float> (h) * (2.0f / 4294967295.0f) - 1.0f;
        }
    }
    return 0.0f;
}
}
