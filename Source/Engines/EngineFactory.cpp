#include "OscillatorEngine.h"
#include "FmMatrix/FmMatrixEngine.h"
#include "Granular/GranularEngine.h"
#include "Resonator/ResonatorEngine.h"
#include "VirtualAnalog/VirtualAnalogEngine.h"
#include "Wavetable/WavetableEngine.h"

namespace penta
{
std::unique_ptr<OscillatorEngine> createEngine (EngineType type)
{
    switch (type)
    {
        case EngineType::virtualAnalog: return std::make_unique<VirtualAnalogEngine>();
        case EngineType::wavetable:     return std::make_unique<WavetableEngine>();
        case EngineType::granular:      return std::make_unique<GranularEngine>();
        case EngineType::resonator:     return std::make_unique<ResonatorEngine>();
        case EngineType::fmMatrix:      return std::make_unique<FmMatrixEngine>();
    }
    return nullptr;
}
}
