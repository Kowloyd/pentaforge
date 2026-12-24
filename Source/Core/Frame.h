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
enum FilterItem { cutoff, resonance, keyTrack, filterDrive, morph, envAmount, modAmount, input, output, filterItems }; // cutoff as log2 of Hz, gains in dB
constexpr int filters   = link + kNumLinks;
constexpr int filter (int f, int item) { return filters + f * filterItems + item; }
constexpr int volume    = filters + kNumFilters * filterItems; // layer volume, linear
constexpr int layerPan  = volume + 1;
constexpr int lfoRate   = volume + 2;        // one for each LFO: octaves up or down
enum FxItem { fxMix, fxControl1, fxItems = 1 + kNumFxControls };
constexpr int effects   = lfoRate + kNumLfos; // positions 0..1
constexpr int fx (int slot, int item) { return effects + slot * fxItems + item; }
constexpr int size      = effects + kNumFxSlots * fxItems;
}
using Frame = std::array<float, fr::size>;
}
