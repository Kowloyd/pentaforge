#pragma once
#include "Wavetable.h"

namespace penta
{
/** Original tables, calculated from formulas the first time each is used. */
struct FactoryTables
{
    static const juce::StringArray& names(); // saved in projects: append only, never rename
    static WavetablePtr get (int index);
};
}
