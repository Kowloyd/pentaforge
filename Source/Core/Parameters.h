#pragma once
#include <array>
#include "Constants.h"

/** The parameter set as plain data. IDs built from these names are written into every saved
    project: never rename or reuse one, and append rather than reorder choices. */
namespace penta
{
namespace osc
{
enum { wave, octave, semi, fine, phase, width, level, pan,
       sub, noise, unison, detune, spread, drift, shaper, drive, output,
       engine, position, spectrum, warpMode, warpAmount, frameSteps,
       grMode, grPosition, grSpeed, grFreeze, grReverse, grSize, grDensity, grSync, grPosRandom,
       grPitch, grPitchRandom, grWindow, grShape, grScatter, grSpread, grStereo,
       rsModel, rsExciter, rsExcitation, rsHardness, rsPosition, rsResonance, rsDecay, rsDamping, rsMaterial,
       rsInharmonicity, rsDensity, rsSpread, rsFeedback,
       fmDepth, fmFeedback, fmTime, fmSpread, fmLevel1, fmLevel2, fmLevel3, fmLevel4, fmLevel5, fmLevel6, count };
constexpr const char* names[count] { "wave", "octave", "semi", "fine", "phase", "va_width", "level", "pan",
       "va_sub", "va_noise", "unison", "detune", "spread", "va_drift", "va_shaper", "va_drive", "output",
       "engine", "wt_position", "wt_spectrum", "wt_warp", "wt_warp_amount", "wt_frames",
       "gr_mode", "gr_position", "gr_speed", "gr_freeze", "gr_reverse", "gr_size", "gr_density", "gr_sync", "gr_pos_random",
       "gr_pitch", "gr_pitch_random", "gr_window", "gr_shape", "gr_scatter", "gr_spread", "gr_stereo",
       "rs_model", "rs_exciter", "rs_excitation", "rs_hardness", "rs_position", "rs_resonance", "rs_decay", "rs_damping", "rs_material",
       "rs_inharmonicity", "rs_density", "rs_spread", "rs_feedback",
       "fm_depth", "fm_feedback", "fm_time", "fm_spread", "fm_level1", "fm_level2", "fm_level3", "fm_level4", "fm_level5", "fm_level6" };
}
namespace flt { enum { mode, cutoff, resonance, keyTrack, drive, morph, envAmount, envSource, modAmount, input, output, count };
constexpr const char* names[count] { "mode", "cutoff", "resonance", "keytrack", "drive", "morph", "env_amount", "env_source", "mod_amount", "input", "output" }; }

namespace env { enum { attack, decay, sustain, release, velocity, hold, curve, loop, type, count };
constexpr const char* names[count] { "attack", "decay", "sustain", "release", "velocity", "hold", "curve", "loop", "type" }; }

namespace lfo { enum { shape, rate, retrigger, sync, phase, delay, fade, oneShot, smooth, count };
constexpr const char* names[count] { "shape", "rate", "retrigger", "sync", "phase", "delay", "fade", "oneshot", "smooth" }; }

namespace slot { enum { source, destination, amount, polarity, curve, lag, on, count };
constexpr const char* names[count] { "source", "dest", "amount", "polarity", "curve", "lag", "on" }; }

namespace arp { enum { on, mode, rate, octaves, gate, swing, latch, velocity, length, count };
constexpr const char* names[count] { "on", "mode", "rate", "octaves", "gate", "swing", "latch", "velocity", "length" }; }

namespace seq { enum { mode, start, rate, length, direction, swing, count };
constexpr const char* names[count] { "mode", "start", "rate", "length", "direction", "swing" }; }

namespace clk { enum { source, tempo, count }; // of the arpeggiator and the sequencer
constexpr const char* names[count] { "source", "tempo" }; }

namespace fxp { enum { type, stereo, mix, c1, c2, c3, c4, c5, c6, count };
constexpr const char* names[count] { "type", "stereo", "mix", "c1", "c2", "c3", "c4", "c5", "c6" }; }

namespace layer
{
enum { volume, pan, transpose, octave, detune, keyLow, keyHigh, velocityLow, velocityHigh, channel, count };
constexpr const char* names[count] { "volume", "pan", "transpose", "octave", "detune", "key_low", "key_high", "vel_low", "vel_high", "channel" };
}
namespace global
{
enum { volume, tuning, bendRange, polyphony, bypass, mode, voicesA, balance, mpe, mpeLower, mpeUpper, mpeBend, count };
constexpr const char* names[count] { "volume", "tuning", "bend_range", "polyphony", "bypass", "layer_mode", "voices_a", "layer_balance", "mpe_mode", "mpe_lower", "mpe_upper", "mpe_bend" };
}

/** One layer's parameters in their real units. Choices are stored as their index. */
struct LayerValues
{
    float osc[kNumOscs][osc::count];
    float linkMode[kNumLinks], linkAmount[kNumLinks];
    float filter[kNumFilters][flt::count], filterRouting;
    float env[kNumEnvelopes][env::count];
    float lfo[kNumLfos][lfo::count];
    float mod[kNumModSlots][slot::count];
    float arp[arp::count], seq[seq::count], clock[clk::count];
    float layer[layer::count];
    float fx[kNumFxSlots][fxp::count];
};

struct ParameterValues
{
    LayerValues layers[kNumLayers];
    float global[global::count];
    float masterFx[kNumFxSlots][fxp::count];
    bool dual() const noexcept     { return global[global::mode] > 0.5f; }
    bool bypassed() const noexcept { return global[global::bypass] > 0.5f; }
};
}
