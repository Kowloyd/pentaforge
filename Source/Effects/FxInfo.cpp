#include "FxInfo.h"
#include <algorithm>
#include <cmath>

namespace penta
{
using namespace juce;
namespace
{
using U = FxUnit;
constexpr FxControl kNone { nullptr, U::percent, 0.0f, 1.0f, 0.0f };
constexpr FxControl kSync { "SYNC", U::sync, 0.0f, 12.0f, 0.0f };
constexpr FxControl tone (float standard) { return { "TONE", U::hertz, 500.0f, 20000.0f, standard }; }
constexpr FxControl decay (float standard) { return { "DECAY", U::seconds, 0.1f, 30.0f, standard }; }
constexpr FxControl size (float standard) { return { "SIZE", U::percent, 0.0f, 1.0f, standard }; }
constexpr FxControl lowCut (float standard) { return { "LOW CUT", U::hertz, 20.0f, 2000.0f, standard }; }
constexpr FxControl output { "OUTPUT", U::decibels, -24.0f, 12.0f, 0.0f };

constexpr FxInfo kEffects[kNumFxTypes] {
    { "Off", { kNone, kNone, kNone, kNone, kNone, kNone }, 0.5f },
    { "Reverb", { size (0.5f), decay (2.5f), tone (7000.0f), { "PRE-DELAY", U::secondsLinear, 0.0f, 0.25f, 0.015f }, lowCut (120.0f), { "MOVEMENT", U::percent, 0.0f, 1.0f, 0.3f } }, 0.25f },
    { "Room", { size (0.4f), decay (0.6f), tone (6000.0f), { "PRE-DELAY", U::secondsLinear, 0.0f, 0.25f, 0.0f }, lowCut (150.0f), { "MOVEMENT", U::percent, 0.0f, 1.0f, 0.1f } }, 0.25f },
    { "Hall", { size (0.7f), decay (4.5f), tone (5500.0f), { "PRE-DELAY", U::secondsLinear, 0.0f, 0.25f, 0.03f }, lowCut (150.0f), { "MOVEMENT", U::percent, 0.0f, 1.0f, 0.35f } }, 0.3f },
    { "Plate", { size (0.5f), decay (2.0f), tone (12000.0f), { "PRE-DELAY", U::secondsLinear, 0.0f, 0.25f, 0.0f }, lowCut (200.0f), { "MOVEMENT", U::percent, 0.0f, 1.0f, 0.2f } }, 0.25f },
    { "Shimmer", { size (0.7f), decay (6.0f), tone (8000.0f), { "SHIMMER", U::percent, 0.0f, 1.0f, 0.5f }, { "INTERVAL", U::semitones, -12.0f, 24.0f, 12.0f }, { "MOVEMENT", U::percent, 0.0f, 1.0f, 0.3f } }, 0.35f },
    { "Warp reverb", { size (0.6f), decay (5.0f), tone (9000.0f), { "FREEZE", U::onOff, 0.0f, 1.0f, 0.0f }, { "WARP", U::percent, 0.0f, 1.0f, 0.5f }, { "GRIT", U::percent, 0.0f, 1.0f, 0.3f } }, 0.35f },
    { "Stereo delay", { { "TIME", U::seconds, 0.001f, 2.0f, 0.35f }, { "FEEDBACK", U::percent, 0.0f, 0.98f, 0.4f }, tone (7000.0f), { "OFFSET", U::percent, 0.0f, 1.0f, 0.25f }, lowCut (100.0f), kSync }, 0.3f },
    { "Ping pong", { { "TIME", U::seconds, 0.001f, 2.0f, 0.3f }, { "FEEDBACK", U::percent, 0.0f, 0.98f, 0.45f }, tone (7000.0f), { "WIDTH", U::percent, 0.0f, 1.0f, 1.0f }, lowCut (100.0f), kSync }, 0.3f },
    { "Tape delay", { { "TIME", U::seconds, 0.001f, 2.0f, 0.4f }, { "FEEDBACK", U::percent, 0.0f, 1.1f, 0.5f }, tone (3500.0f), { "WOW", U::percent, 0.0f, 1.0f, 0.3f }, { "DRIVE", U::percent, 0.0f, 1.0f, 0.3f }, kSync }, 0.3f },
    { "Grain delay", { { "TIME", U::seconds, 0.001f, 2.0f, 0.3f }, { "FEEDBACK", U::percent, 0.0f, 0.95f, 0.4f }, { "GRAIN", U::seconds, 0.02f, 0.3f, 0.12f }, { "PITCH", U::semitones, -24.0f, 24.0f, 12.0f }, { "SCATTER", U::percent, 0.0f, 1.0f, 0.3f }, kSync }, 0.35f },
    { "Chorus", { { "RATE", U::hertz, 0.02f, 10.0f, 0.6f }, { "DEPTH", U::percent, 0.0f, 1.0f, 0.4f }, { "DELAY", U::seconds, 0.001f, 0.04f, 0.012f }, { "FEEDBACK", U::percent, 0.0f, 0.9f, 0.0f }, { "WIDTH", U::percent, 0.0f, 1.0f, 0.8f }, tone (12000.0f) }, 0.5f },
    { "Phaser", { { "RATE", U::hertz, 0.02f, 10.0f, 0.3f }, { "DEPTH", U::percent, 0.0f, 1.0f, 0.6f }, { "CENTRE", U::hertz, 100.0f, 8000.0f, 900.0f }, { "FEEDBACK", U::percent, 0.0f, 0.95f, 0.4f }, { "STAGES", U::number, 2.0f, 12.0f, 6.0f }, { "WIDTH", U::percent, 0.0f, 1.0f, 0.5f } }, 0.5f },
    { "Flanger", { { "RATE", U::hertz, 0.02f, 10.0f, 0.2f }, { "DEPTH", U::percent, 0.0f, 1.0f, 0.7f }, { "DELAY", U::seconds, 0.0005f, 0.01f, 0.002f }, { "FEEDBACK", U::signedPercent, -0.95f, 0.95f, 0.6f }, { "WIDTH", U::percent, 0.0f, 1.0f, 0.4f }, tone (16000.0f) }, 0.5f },
    { "Distortion", { { "DRIVE", U::decibels, 0.0f, 48.0f, 18.0f }, tone (6000.0f), { "HARDNESS", U::percent, 0.0f, 1.0f, 0.5f }, { "BIAS", U::percent, 0.0f, 1.0f, 0.1f }, lowCut (60.0f), output }, 1.0f },
    { "Saturation", { { "DRIVE", U::decibels, 0.0f, 24.0f, 8.0f }, tone (12000.0f), { "WARMTH", U::percent, 0.0f, 1.0f, 0.4f }, lowCut (20.0f), output, kNone }, 1.0f },
    { "Bit crusher", { { "BITS", U::number, 1.0f, 16.0f, 8.0f }, { "RATE", U::hertz, 200.0f, 48000.0f, 12000.0f }, { "JITTER", U::percent, 0.0f, 1.0f, 0.0f }, tone (16000.0f), { "DRIVE", U::decibels, 0.0f, 24.0f, 0.0f }, output }, 1.0f },
    { "Frequency shifter", { { "SHIFT", U::hertzLinear, -1000.0f, 1000.0f, 40.0f }, { "FINE", U::hertzLinear, -10.0f, 10.0f, 0.0f }, { "FEEDBACK", U::percent, 0.0f, 0.9f, 0.0f }, { "DELAY", U::seconds, 0.001f, 0.5f, 0.05f }, { "SPREAD", U::percent, 0.0f, 1.0f, 0.0f }, tone (16000.0f) }, 0.5f },
    { "Ring modulator", { { "FREQUENCY", U::hertz, 1.0f, 5000.0f, 220.0f }, { "SHAPE", U::percent, 0.0f, 1.0f, 0.0f }, { "LFO RATE", U::hertz, 0.02f, 10.0f, 0.5f }, { "LFO DEPTH", U::percent, 0.0f, 1.0f, 0.0f }, { "SPREAD", U::percent, 0.0f, 1.0f, 0.0f }, tone (16000.0f) }, 0.5f },
    { "Spectral", { { "SMEAR", U::percent, 0.0f, 1.0f, 0.5f }, { "FREEZE", U::onOff, 0.0f, 1.0f, 0.0f }, { "SHIFT", U::semitones, -12.0f, 12.0f, 0.0f }, { "GATE", U::percent, 0.0f, 1.0f, 0.0f }, { "TILT", U::signedPercent, -1.0f, 1.0f, 0.0f }, { "ROBOT", U::percent, 0.0f, 1.0f, 0.0f } }, 0.6f },
    { "Comb filter", { { "FREQUENCY", U::hertz, 20.0f, 5000.0f, 220.0f }, { "FEEDBACK", U::signedPercent, -0.98f, 0.98f, 0.8f }, { "DAMPING", U::percent, 0.0f, 1.0f, 0.3f }, { "DETUNE", U::cents, 0.0f, 50.0f, 8.0f }, { "RATE", U::hertz, 0.02f, 10.0f, 0.2f }, { "MOVEMENT", U::percent, 0.0f, 1.0f, 0.0f } }, 0.4f },
    { "Stereo imager", { { "WIDTH", U::percent, 0.0f, 2.0f, 1.3f }, { "MONO BELOW", U::hertz, 20.0f, 500.0f, 120.0f }, { "HAAS", U::secondsLinear, 0.0f, 0.03f, 0.0f }, { "BALANCE", U::signedPercent, -1.0f, 1.0f, 0.0f }, { "MIDDLE", U::decibels, -12.0f, 12.0f, 0.0f }, { "SIDES", U::decibels, -12.0f, 12.0f, 0.0f } }, 1.0f },
    { "Compressor", { { "THRESHOLD", U::decibels, -60.0f, 0.0f, -20.0f }, { "RATIO", U::ratio, 1.0f, 20.0f, 3.0f }, { "ATTACK", U::seconds, 0.0001f, 0.2f, 0.01f }, { "RELEASE", U::seconds, 0.01f, 2.0f, 0.15f }, { "KNEE", U::decibels, 0.0f, 24.0f, 6.0f }, { "MAKEUP", U::decibels, 0.0f, 24.0f, 4.0f } }, 1.0f },
    { "EQ", { { "LOW", U::decibels, -18.0f, 18.0f, 0.0f }, { "LOW FREQ", U::hertz, 30.0f, 600.0f, 150.0f }, { "MID", U::decibels, -18.0f, 18.0f, 0.0f }, { "MID FREQ", U::hertz, 100.0f, 10000.0f, 1200.0f }, { "MID WIDTH", U::ratio, 0.3f, 8.0f, 1.0f }, { "HIGH", U::decibels, -18.0f, 18.0f, 0.0f } }, 1.0f } };

bool isLogarithmic (FxUnit u) noexcept { return u == U::hertz || u == U::seconds || u == U::ratio; }
bool isWhole (FxUnit u) noexcept { return u == U::number || u == U::sync || u == U::onOff; }
constexpr const char* kSyncNames[kNumStepLengths + 1] { "Off", "1 bar", "1/2", "1/4", "1/4 T", "1/8 dot", "1/8", "1/8 T", "1/16 dot", "1/16", "1/16 T", "1/32", "1/32 T" };
}

float FxControl::valueAt (float position) const noexcept
{
    position = std::clamp (position, 0.0f, 1.0f);
    const float v = isLogarithmic (unit) ? low * std::pow (high / low, position) : low + position * (high - low);
    return isWhole (unit) ? std::round (v) : v;
}
float FxControl::positionOf (float v) const noexcept
{
    v = std::clamp (v, low, high);
    return isLogarithmic (unit) ? std::log (v / low) / std::log (high / low) : (v - low) / (high - low);
}
String FxControl::textAt (float position) const
{
    const float v = valueAt (position);
    switch (unit)
    {
        case U::percent:       return String (roundToInt (v * 100.0f)) + " %";
        case U::signedPercent: { const int p = roundToInt (v * 100.0f); return (p > 0 ? "+" : "") + String (p) + " %"; }
        case U::hertz:         return v < 20.0f ? String (v, 2) + " Hz" : v < 1000.0f ? String (roundToInt (v)) + " Hz" : String (v * 0.001f, 2) + " kHz";
        case U::hertzLinear:   return String (v, 1) + " Hz";
        case U::seconds:
        case U::secondsLinear: return v < 1.0f ? (v < 0.1f ? String (v * 1000.0f, 1) : String (roundToInt (v * 1000.0f))) + " ms" : String (v, 2) + " s";
        case U::decibels:      return String (v, 1) + " dB";
        case U::semitones:     return String (v, 1) + " st";
        case U::cents:         return String (v, 1) + " ct";
        case U::number:        return String (roundToInt (v));
        case U::ratio:         return String (v, 2);
        case U::sync:          return kSyncNames[jlimit (0, kNumStepLengths, roundToInt (v))];
        case U::onOff:         return v > 0.5f ? "On" : "Off";
    }
    return {};
}

const FxInfo& fxInfo (FxType t) noexcept { return kEffects[jlimit (0, kNumFxTypes - 1, static_cast<int> (t))]; }

StringArray fxNames()
{
    StringArray n;
    for (const auto& e : kEffects) n.add (e.name);
    return n;
}

double fxSyncBeats (float v) noexcept
{
    const int i = static_cast<int> (v + 0.5f);
    return i <= 0 ? 0.0 : kStepBeats[std::min (i, kNumStepLengths) - 1];
}
}
