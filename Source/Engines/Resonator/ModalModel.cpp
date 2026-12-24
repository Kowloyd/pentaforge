#include "ModalModel.h"
#include <algorithm>
#include <cmath>

namespace penta
{
namespace
{
constexpr float kPi = 3.14159265f;

// Zeros of the Bessel functions relative to the first, with the number of nodal lines
struct DrumMode { float ratio; int lines; };
constexpr DrumMode kDrum[kMaxModes] {
        { 1.0000f, 0 }, { 1.5933f, 1 }, { 2.1355f, 2 }, { 2.2954f, 0 }, { 2.6531f, 3 }, { 2.9173f, 1 }, { 3.1555f, 4 }, { 3.5001f, 2 },
        { 3.5985f, 0 }, { 3.6475f, 5 }, { 4.0589f, 3 }, { 4.1317f, 6 }, { 4.2304f, 1 }, { 4.6010f, 4 }, { 4.6101f, 7 }, { 4.8319f, 2 },
        { 4.9033f, 0 }, { 5.0836f, 8 }, { 5.1308f, 5 }, { 5.4121f, 3 }, { 5.5404f, 1 }, { 5.5531f, 9 }, { 5.6508f, 6 }, { 5.9765f, 4 },
        { 6.0194f, 10 }, { 6.1526f, 2 }, { 6.1631f, 7 }, { 6.2087f, 0 }, { 6.4827f, 11 }, { 6.5286f, 5 }, { 6.6690f, 8 }, { 6.7462f, 3 },
        { 6.8490f, 1 }, { 6.9436f, 12 }, { 7.0707f, 6 }, { 7.1694f, 9 }, { 7.3253f, 4 }, { 7.4024f, 13 }, { 7.4682f, 2 }, { 7.5145f, 0 },
        { 7.6045f, 7 }, { 7.6652f, 10 }, { 7.8592f, 14 }, { 7.8925f, 5 }, { 8.0710f, 3 }, { 8.1314f, 8 }, { 8.1569f, 1 }, { 8.1569f, 11 } };

// Half waves along both sides of a plate with proportions 1 : 1.17, sorted by pitch
struct PlateMode { int m, n; };
constexpr PlateMode kPlate[kMaxModes] {
        { 1, 1 }, { 2, 1 }, { 1, 2 }, { 3, 1 }, { 2, 2 }, { 3, 2 }, { 4, 1 }, { 1, 3 }, { 2, 3 }, { 4, 2 }, { 3, 3 }, { 5, 1 },
        { 1, 4 }, { 5, 2 }, { 4, 3 }, { 2, 4 }, { 6, 1 }, { 3, 4 }, { 5, 3 }, { 6, 2 }, { 4, 4 }, { 1, 5 }, { 7, 1 }, { 2, 5 },
        { 6, 3 }, { 5, 4 }, { 3, 5 }, { 7, 2 }, { 4, 5 }, { 8, 1 }, { 7, 3 }, { 6, 4 }, { 1, 6 }, { 8, 2 }, { 2, 6 }, { 5, 5 },
        { 3, 6 }, { 7, 4 }, { 8, 3 }, { 9, 1 }, { 6, 5 }, { 4, 6 }, { 9, 2 }, { 5, 6 }, { 1, 7 }, { 8, 4 }, { 7, 5 }, { 2, 7 } };

// Free bar, from the zeros of cos(x) cosh(x) = 1
constexpr float kBar[] { 1.0f, 2.756f, 5.404f, 8.933f, 13.344f, 18.638f };
// Church bell: hum, prime, tierce, quint, nominal and upwards
constexpr float kBell[] { 0.5f, 1.0f, 1.183f, 1.506f, 2.0f, 2.514f, 2.662f, 3.011f, 4.166f, 5.433f, 6.796f, 8.215f, 9.66f, 11.2f, 12.8f };

float ratioOf (ResonatorModel model, int k, float inharmonicity) noexcept
{
    const auto n = static_cast<float> (k + 1);
    float r = n;
    switch (model)
    {
        case ResonatorModel::string:
        {
            const float stiffness = 0.02f * inharmonicity * inharmonicity;
            return n * std::sqrt ((1.0f + stiffness * n * n) / (1.0f + stiffness));
        }
        case ResonatorModel::bar:
        {
            const float x = (2.0f * n + 1.0f) / 3.0112f;
            r = k < 6 ? kBar[k] : x * x;
            break;
        }
        case ResonatorModel::plate:
        {
            constexpr float side = 1.37f * 1.37f;
            const auto m = static_cast<float> (kPlate[k].m), j = static_cast<float> (kPlate[k].n);
            r = (m * m + side * j * j) / (1.0f + side);
            break;
        }
        case ResonatorModel::membrane: r = kDrum[k].ratio; break;
        case ResonatorModel::bell: // every partial is a pair, very slightly apart: this is what makes a bell beat
        {
            const int pair = k / 2;
            r = (pair < 15 ? kBell[pair] : 12.8f + 1.7f * static_cast<float> (pair - 14)) * (k % 2 ? 1.0017f : 1.0f);
            break;
        }
        case ResonatorModel::modal: return std::pow (n, 1.0f + inharmonicity);
    }
    return inharmonicity > 0.0f ? std::pow (r, 1.0f + 0.4f * inharmonicity) : r;
}

/** How strongly a mode moves at the place where it is struck. */
float shapeOf (ResonatorModel model, int k, float position) noexcept
{
    const float p = 0.02f + 0.96f * position;
    const auto n = static_cast<float> (k);
    switch (model)
    {
        case ResonatorModel::string:   return std::sin ((n + 1.0f) * kPi * p);
        case ResonatorModel::bar:      return std::cos ((n + 1.5f) * kPi * p);
        case ResonatorModel::plate:    return std::sin (static_cast<float> (kPlate[k].m) * kPi * p) * std::sin (static_cast<float> (kPlate[k].n) * kPi * 0.43f);
        case ResonatorModel::membrane: // from the centre outwards; only round modes move in the centre
        {
            const float x = kDrum[k].ratio * 2.4048f * 0.9f * p;
            if (kDrum[k].lines == 0) return std::cos (x) / (1.0f + 0.5f * x);
            return std::sin (std::min (1.6f * x / static_cast<float> (kDrum[k].lines + 1), 20.0f)) / (1.0f + 0.25f * x);
        }
        case ResonatorModel::bell:     return (k < 2 ? 0.35f : 1.0f) * std::cos (static_cast<float> (k / 2) * 0.5f * kPi * p);
        case ResonatorModel::modal:    return std::cos (n * 0.5f * kPi * p);
    }
    return 1.0f;
}
}

int ModalModel::modesFor (ResonatorModel, float density) noexcept
{
    return std::clamp (4 + static_cast<int> (density * static_cast<float> (kMaxModes - 4) + 0.5f), 4, kMaxModes);
}

void ModalModel::calculate (const Settings& s, float highestRatio) noexcept
{
    count = modesFor (s.model, s.density);
    const float exponent = 2.0f - 1.6f * s.material, amount = s.damping * s.damping; // wood loses its top quickly, metal hardly
    float power = 1.0e-9f;
    for (int k = 0; k < count; ++k)
    {
        const auto i = static_cast<size_t> (k);
        const float r = ratioOf (s.model, k, s.inharmonicity);
        ratio[i] = r;
        weight[i] = r < highestRatio ? shapeOf (s.model, k, s.position) * std::pow (r, -0.7f) : 0.0f;
        seconds[i] = s.seconds / std::max (0.3f, 1.0f + amount * (std::pow (r, exponent) - 1.0f));
        power += weight[i] * weight[i];
    }
    const float scale = 1.0f / std::sqrt (power); // the same loudness for every model and place
    strongest = 1.0e-3f;
    for (int k = 0; k < count; ++k)
    {
        const auto i = static_cast<size_t> (k);
        weight[i] *= scale;
        strongest = std::max (strongest, std::abs (weight[i]));
    }
    for (int k = count; k < kMaxModes; ++k) weight[static_cast<size_t> (k)] = 0.0f;
}
}
