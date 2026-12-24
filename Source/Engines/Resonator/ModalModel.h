#pragma once
#include <array>
#include "../../Core/Constants.h"

namespace penta
{
/** What a struck object consists of: for every mode its pitch, strength and decay. Plain
    calculation without state, used by the engine and by the display. */
struct ModalModel
{
    struct Settings
    {
        ResonatorModel model = ResonatorModel::string;
        float position = 0.3f, seconds = 3.0f, damping = 0.3f, material = 0.7f, inharmonicity = 0.0f, density = 0.4f;
    };

    int count = 0;
    std::array<float, kMaxModes> ratio {};   // of the fundamental
    std::array<float, kMaxModes> weight {};  // signed: where the object is struck decides what is heard
    std::array<float, kMaxModes> seconds {}; // to fall by 60 dB
    float strongest = 1.0f;                  // the largest weight

    static int modesFor (ResonatorModel, float density) noexcept;
    /** Modes above highestRatio get no weight, since they would lie beyond the audible range. */
    void calculate (const Settings&, float highestRatio) noexcept;
};
}
