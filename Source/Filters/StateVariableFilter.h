#pragma once
#include <algorithm>
#include <cmath>

namespace penta
{
enum class FilterMode { lowPass12, lowPass24, highPass12, bandPass12 };

/** Trapezoidal (zero-delay) state variable filter: stable under fast cutoff changes. */
class StateVariableFilter
{
public:
    struct Coefficients
    {
        float g, k1, k2; // cutoff, damping of stage one, damping of stage two (24 dB only)
    };

    static Coefficients design (float hz, float resonance, FilterMode mode, double sampleRate) noexcept
    {
        const float f = std::clamp (hz, 16.0f, static_cast<float> (0.47 * sampleRate));
        const float damping = std::pow (1.0f - std::clamp (resonance, 0.0f, 1.0f), 1.5f);
        const float g = static_cast<float> (std::tan (3.14159265358979 * f / sampleRate));
        // At zero resonance both slopes are Butterworth; k never reaches 0, so there is no runaway.
        if (mode == FilterMode::lowPass24)
            return { g, 0.7654f * damping + 0.03f, 1.8478f };
        return { g, 1.3842f * damping + 0.03f, 1.0f };
    }

    void reset() noexcept { a = b = {}; }

    float process (float x, const Coefficients& c, FilterMode mode) noexcept
    {
        float band;
        const float low = a.tick (x, c.g, c.k1, band);
        switch (mode)
        {
            case FilterMode::lowPass12:  return low;
            case FilterMode::highPass12: return x - c.k1 * band - low;
            case FilterMode::bandPass12: return c.k1 * band;
            case FilterMode::lowPass24:  break;
        }
        return b.tick (low, c.g, c.k2, band);
    }

    /** Gain at a frequency, used for the response display. */
    static float magnitude (const Coefficients& c, FilterMode mode, float hz, double sampleRate) noexcept
    {
        const float w = static_cast<float> (std::tan (3.14159265358979 * std::min (hz / sampleRate, 0.499))) / c.g;
        const auto section = [w] (float k) { return std::sqrt ((1 - w * w) * (1 - w * w) + k * k * w * w); };
        const float d = section (c.k1);
        switch (mode)
        {
            case FilterMode::lowPass12:  return 1.0f / d;
            case FilterMode::lowPass24:  return 1.0f / (d * section (c.k2));
            case FilterMode::highPass12: return w * w / d;
            case FilterMode::bandPass12: return c.k1 * w / d;
        }
        return 0.0f;
    }

private:
    struct Section
    {
        float s1 = 0.0f, s2 = 0.0f;
        float tick (float x, float g, float k, float& band) noexcept
        {
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float v3 = x - s2;
            band = a1 * (s1 + g * v3);
            const float low = s2 + g * band;
            s1 = 2.0f * band - s1;
            s2 = 2.0f * low - s2;
            return low;
        }
    };
    Section a, b;
};
}
