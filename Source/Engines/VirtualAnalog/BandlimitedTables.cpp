#include "BandlimitedTables.h"
#include <algorithm>
#include <cmath>

namespace penta
{
const BandlimitedTables& BandlimitedTables::get()
{
    static const BandlimitedTables instance;
    return instance;
}

BandlimitedTables::BandlimitedTables()
    : sawData (static_cast<size_t> (kLevels * kStride)),
      triangleData (static_cast<size_t> (kLevels * kStride)),
      sineData (static_cast<size_t> (kStride))
{
    constexpr double pi = 3.14159265358979323846;
    std::vector<double> sine (kSize), saw (kSize, 0.0), tri (kSize, 0.0);
    for (int i = 0; i < kSize; ++i)
        sine[static_cast<size_t> (i)] = std::sin (2.0 * pi * i / kSize);

    const auto store = [] (const std::vector<double>& src, float* dst) // dst has one guard before, three after
    {
        for (int i = -1; i < kSize + 3; ++i)
            dst[i] = static_cast<float> (src[static_cast<size_t> ((i + kSize) % kSize)]);
    };

    for (int l = 0; l < kLevels; ++l)
        harmonics[static_cast<size_t> (l)] = std::max (1, static_cast<int> (std::floor (kMaxHarmonics * std::pow (2.0, -l / 3.0))));

    // Build from the darkest level up, adding only the partials each level gains.
    int done = 0;
    for (int l = kLevels - 1; l >= 0; --l)
    {
        for (int h = done + 1; h <= harmonics[static_cast<size_t> (l)]; ++h)
        {
            const double sawAmp = (2.0 / pi) / h;
            const double triAmp = (h % 2 == 0) ? 0.0 : (8.0 / (pi * pi)) / (double (h) * h) * ((h / 2) % 2 == 0 ? 1.0 : -1.0);
            for (int i = 0; i < kSize; ++i)
            {
                const double s = sine[static_cast<size_t> ((static_cast<long long> (h) * i) % kSize)];
                saw[static_cast<size_t> (i)] += sawAmp * s;
                tri[static_cast<size_t> (i)] += triAmp * s;
            }
        }
        done = std::max (done, harmonics[static_cast<size_t> (l)]);
        store (saw, sawData.data() + offset (l));
        store (tri, triangleData.data() + offset (l));
    }
    store (sine, sineData.data() + 1);
}

int BandlimitedTables::levelFor (double increment) const noexcept
{
    for (int l = 0; l < kLevels; ++l)
        if (harmonics[static_cast<size_t> (l)] * increment < 0.5)
            return l;
    return kLevels - 1;
}
}
