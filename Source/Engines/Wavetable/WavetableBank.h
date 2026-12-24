#pragma once
#include <array>
#include <cstdint>
#include "Wavetable.h"

namespace penta
{
/** A wavetable prepared for playback: every frame in half-octave steps of bandwidth, so no
    partial ever passes Nyquist. Immutable, and shared by all voices. */
class WavetableBank
{
public:
    static constexpr int kLevels = 21, kMaxHarmonics = 1024;

    /** Frames that previous already contains are reused, so editing one frame stays fast. */
    WavetableBank (const Wavetable&, const WavetableBank* previous);

    int numFrames() const noexcept { return count; }
    static int levelFor (double increment) noexcept;
    static int harmonicsOf (int level) noexcept;

    /** Reads frames f and f + 1 (mix 0..1 between them) at a 32-bit phase. */
    float read (int level, int f, float mix, std::uint32_t phase) const noexcept
    {
        const auto& l = layout()[static_cast<size_t> (level)];
        const float a = readOne (tables[static_cast<size_t> (f)] + l.offset, l.bits, phase);
        return mix <= 0.0f ? a : a + mix * (readOne (tables[static_cast<size_t> (f + 1)] + l.offset, l.bits, phase) - a);
    }

private:
    struct Level { int harmonics, bits, offset; };
    static const std::array<Level, kLevels>& layout();
    static int totalSize();
    using Mips = std::shared_ptr<const std::vector<float>>;
    static Mips build (const Wavetable::Frame&);

    static float readOne (const float* table, int bits, std::uint32_t phase) noexcept
    {
        const float* p = table + (phase >> (32 - bits));
        const float t = static_cast<float> (static_cast<std::int32_t> ((phase << bits) >> 8)) * (1.0f / 16777216.0f);
        const float a = p[-1], b = p[0], c = p[1], d = p[2];
        const float c1 = 0.5f * (c - a);
        const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
        const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * t + c2) * t + c1) * t + b;
    }

    int count = 0;
    std::array<const float*, Wavetable::kMaxFrames + 1> tables {}; // one extra, so f + 1 is always valid
    std::vector<Wavetable::FramePtr> sources;
    std::vector<Mips> mips;
};
using BankPtr = std::shared_ptr<const WavetableBank>;
}
