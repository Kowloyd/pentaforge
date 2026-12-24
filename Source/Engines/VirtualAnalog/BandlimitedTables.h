#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace penta
{
/** Saw, triangle and sine cycles built by additive synthesis, in third-octave steps of
    bandwidth, so playback never contains a partial above Nyquist. Shared by all voices. */
class BandlimitedTables
{
public:
    static constexpr int kSize = 4096;
    static constexpr int kMaxHarmonics = 1024;
    static constexpr int kLevels = 31;

    static const BandlimitedTables& get();

    /** Richest level whose top partial stays below Nyquist at this increment. */
    int levelFor (double increment) const noexcept;

    const float* saw (int level) const noexcept      { return sawData.data() + offset (level); }
    const float* triangle (int level) const noexcept { return triangleData.data() + offset (level); }
    const float* sine() const noexcept               { return sineData.data() + 1; }

    /** Four-point Hermite read; phase must lie in [0, 1). */
    static float read (const float* table, double phase) noexcept
    {
        const double pos = phase * kSize;
        const int i = static_cast<int> (pos);
        const float t = static_cast<float> (pos - i);
        const float a = table[i - 1], b = table[i], c = table[i + 1], d = table[i + 2];
        const float c1 = 0.5f * (c - a);
        const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
        const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * t + c2) * t + c1) * t + b;
    }

    /** The same with a 32-bit phase, where one cycle is the full integer range and wrapping is free. */
    static float read (const float* table, std::uint32_t phase) noexcept
    {
        const float* p = table + (phase >> 20);
        const float t = static_cast<float> (static_cast<std::int32_t> (phase & 0xfffffu)) * (1.0f / 1048576.0f);
        const float a = p[-1], b = p[0], c = p[1], d = p[2];
        const float c1 = 0.5f * (c - a);
        const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
        const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * t + c2) * t + c1) * t + b;
    }

private:
    BandlimitedTables();
    static constexpr int kStride = kSize + 4;  // guard samples for the interpolator
    static size_t offset (int level) noexcept  { return static_cast<size_t> (level * kStride + 1); }

    std::array<int, kLevels> harmonics {};
    std::vector<float> sawData, triangleData, sineData;
};
}
