#pragma once
#include <array>
#include "Constants.h"

namespace penta
{
/** Every continuous value a voice needs at one control point. The layer smooths a frame,
    then each voice adds its own modulation; destinations are simply positions in here. */
namespace fr
{
enum OscItem { pitch, width, level, pan, sub, noise, detune, spread, drift, drive, position, spectrum, warp,
               grPosition, grSpeed, grSize, grDensity, grPosRandom, grPitch, grPitchRandom, grScatter, grSpread, grShape, // size and density as log2
               rsExcitation, rsHardness, rsPosition, rsResonance, rsDecay, rsDamping, rsMaterial, rsInharmonicity, rsDensity, rsSpread, rsFeedback, // decay as log2
               fmDepth, fmFeedback, fmTime, fmSpread, fmLevel1, fmLevel2, fmLevel3, fmLevel4, fmLevel5, fmLevel6, // time as log2
               oscItems };
constexpr int oscItem (int o, int item) { return o * oscItems + item; }
constexpr int link      = kNumOscs * oscItems;
constexpr int cutoff    = link + kNumLinks;  // octaves: log2 of Hz
constexpr int resonance = cutoff + 1;
constexpr int keyTrack  = cutoff + 2;
constexpr int volume    = cutoff + 3;        // layer volume, linear
constexpr int layerPan  = cutoff + 4;
constexpr int size      = cutoff + 5;
}
using Frame = std::array<float, fr::size>;
}
