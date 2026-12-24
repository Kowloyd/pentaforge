#include "OscillatorEngine.h"
#include "VirtualAnalog/VirtualAnalogEngine.h"

namespace penta
{
std::unique_ptr<OscillatorEngine> createEngine (EngineType type)
{
    switch (type)
    {
        case EngineType::virtualAnalog: return std::make_unique<VirtualAnalogEngine>();
    }
    return nullptr;
}
}
