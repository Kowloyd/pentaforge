#include "WavetableBank.h"
#include <juce_dsp/juce_dsp.h>
#include <unordered_map>

namespace penta
{
const std::array<WavetableBank::Level, WavetableBank::kLevels>& WavetableBank::layout()
{
    static const auto table = []
    {
        std::array<Level, kLevels> t {};
        int offset = 0;
        for (int l = 0; l < kLevels; ++l)
        {
            const int h = juce::jmax (1, static_cast<int> (std::floor (kMaxHarmonics * std::pow (2.0, -0.5 * l))));
            int bits = 8;
            while (bits < 12 && (1 << bits) < 32 * h) ++bits; // 32 points per cycle of the highest partial keep interpolation errors inaudible
            t[(size_t) l] = { h, bits, offset + 1 }; // one guard sample before and three after, for the interpolator
            offset += (1 << bits) + 4;
        }
        return t;
    }();
    return table;
}

int WavetableBank::totalSize()               { const auto& l = layout().back(); return l.offset + (1 << l.bits) + 3; }
int WavetableBank::harmonicsOf (int l) noexcept { return layout()[(size_t) l].harmonics; }

int WavetableBank::levelFor (double increment) noexcept
{
    for (int l = 0; l < kLevels; ++l)
        if (layout()[(size_t) l].harmonics * increment < 0.5) return l;
    return kLevels - 1;
}

WavetableBank::Mips WavetableBank::build (const Wavetable::Frame& frame)
{
    static const auto transforms = []
    {
        std::array<std::unique_ptr<juce::dsp::FFT>, 13> f;
        for (int b = 8; b <= 12; ++b) f[(size_t) b] = std::make_unique<juce::dsp::FFT> (b);
        return f;
    }();

    const int size = static_cast<int> (frame.size());
    std::vector<float> spectrum ((size_t) size * 2, 0.0f);
    std::copy (frame.begin(), frame.end(), spectrum.begin());
    transforms[(size_t) juce::roundToInt (std::log2 (size))]->performRealOnlyForwardTransform (spectrum.data());

    std::vector<float> data ((size_t) totalSize(), 0.0f), work;
    for (const auto& l : layout())
    {
        const int n = 1 << l.bits;
        work.assign ((size_t) n * 2, 0.0f);
        const float scale = static_cast<float> (n) / static_cast<float> (size);
        for (int h = 1; h <= juce::jmin (l.harmonics, size / 2 - 1, n / 2 - 1); ++h) // DC is left out on purpose
        {
            work[(size_t) (2 * h)] = spectrum[(size_t) (2 * h)] * scale;
            work[(size_t) (2 * h + 1)] = spectrum[(size_t) (2 * h + 1)] * scale;
            work[(size_t) (2 * (n - h))] = work[(size_t) (2 * h)];
            work[(size_t) (2 * (n - h) + 1)] = -work[(size_t) (2 * h + 1)];
        }
        transforms[(size_t) l.bits]->performRealOnlyInverseTransform (work.data());
        for (int i = -1; i < n + 3; ++i) data[(size_t) (l.offset + i)] = work[(size_t) ((i + n) % n)];
    }
    return std::make_shared<const std::vector<float>> (std::move (data));
}

WavetableBank::WavetableBank (const Wavetable& t, const WavetableBank* previous) : count (t.numFrames()), sources (t.frames)
{
    std::unordered_map<const Wavetable::Frame*, Mips> known;
    if (previous != nullptr)
        for (size_t i = 0; i < previous->sources.size(); ++i) known[previous->sources[i].get()] = previous->mips[i];
    for (auto& f : sources)
    {
        auto& m = known[f.get()];
        if (m == nullptr) m = build (*f);
        mips.push_back (m);
    }
    for (int i = 0; i < Wavetable::kMaxFrames + 1; ++i)
        tables[(size_t) i] = mips[(size_t) juce::jmin (i, count - 1)]->data();
}
}
