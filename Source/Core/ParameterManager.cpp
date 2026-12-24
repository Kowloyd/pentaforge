#include "ParameterManager.h"
#include "../Effects/FxInfo.h"
#include "../Modulation/ModMatrix.h"

namespace penta
{
using namespace juce;

namespace
{
constexpr int kPhase1 = 1, kPhase2 = 2, kPhase3 = 3, kPhase4 = 4, kPhase5 = 5, kPhase6 = 6, kPhase7 = 7, kPhase8 = 8, kPhase9 = 9; // version hints: hosts sort by them, so each phase gets a higher one

NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float a, float b, float t) { return a * std::pow (b / a, t); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             [] (float a, float b, float v) { return jlimit (a, b, v); } };
}

using Attr = AudioParameterFloatAttributes;
template <typename To, typename From> Attr format (To to, From from)
{
    return Attr().withStringFromValueFunction ([to] (float v, int) { return String (to (v)); }).withValueFromStringFunction (from);
}
float number (const String& t) { return t.getFloatValue(); }
String withUnit (float v, int decimals, const char* unit) { return (decimals > 0 ? String (v, decimals) : String (roundToInt (v))) + unit; } // String prints everything it has for 0 decimals

const Attr percent = format ([] (float v) { return String (roundToInt (v * 100.0f)) + " %"; }, [] (const String& t) { return t.getFloatValue() * 0.01f; });
const Attr seconds = format ([] (float s) { return s < 1.0f ? withUnit (s * 1000.0f, s < 0.1f ? 1 : 0, " ms") : withUnit (s, 2, " s"); },
                             [] (const String& t) { return t.getFloatValue() * (t.containsIgnoreCase ("ms") ? 0.001f : 1.0f); });
const Attr hertz   = format ([] (float f) { return f < 1000.0f ? withUnit (f, 0, " Hz") : withUnit (f / 1000.0f, 2, " kHz"); },
                             [] (const String& t) { return t.getFloatValue() * (t.containsIgnoreCase ("k") ? 1000.0f : 1.0f); });
const Attr slowHz  = format ([] (float f) { return withUnit (f, 2, " Hz"); }, number);
const Attr cents   = format ([] (float v) { return withUnit (v, 1, " ct"); }, number);
const Attr degrees = format ([] (float v) { return String (roundToInt (v * 360.0f)) + String::fromUTF8 ("\xc2\xb0"); }, [] (const String& t) { return t.getFloatValue() / 360.0f; });
const Attr decibels = format ([] (float v) { return v <= kSilenceDb ? String ("-inf dB") : withUnit (v, 1, " dB"); },
                              [] (const String& t) { return t.containsIgnoreCase ("inf") ? kSilenceDb : t.getFloatValue(); });

Attr sided (const char* low, const char* high, const char* centre)
{
    return format ([=] (float v) { const int p = roundToInt (v * 100.0f); return p == 0 ? String (centre) : (p < 0 ? low : high) + String (" ") + String (std::abs (p)); },
                   [=] (const String& t)
                   {
                       const auto n = t.retainCharacters ("0123456789.").getFloatValue() * 0.01f;
                       return t.startsWithIgnoreCase (low) || t.contains ("-") ? -n : n;
                   });
}
const Attr signedPercent = format ([] (float v) { const int p = roundToInt (v * 100.0f); return (p > 0 ? "+" : "") + String (p) + " %"; },
                                   [] (const String& t) { return t.getFloatValue() * 0.01f; });

String noteText (int n, int) { return MidiMessage::getMidiNoteName (n, true, true, 4); }
int noteValue (const String& t)
{
    if (t.containsOnly ("0123456789 ")) return t.getIntValue();
    for (int n = 0; n < 128; ++n) if (t.trim().equalsIgnoreCase (noteText (n, 0))) return n;
    return 60;
}

struct Builder
{
    AudioProcessorParameterGroup& group;

    void real (const String& id, const String& name, NormalisableRange<float> r, float def, const Attr& a, int hint = kPhase2)
    {
        group.addChild (std::make_unique<AudioParameterFloat> (ParameterID { id, hint }, name, std::move (r), def, a));
    }
    void whole (const String& id, const String& name, int lo, int hi, int def, int hint = kPhase2, AudioParameterIntAttributes a = {})
    {
        group.addChild (std::make_unique<AudioParameterInt> (ParameterID { id, hint }, name, lo, hi, def, a));
    }
    void choice (const String& id, const String& name, const StringArray& c, int def, int hint = kPhase2, bool automatable = true)
    {
        group.addChild (std::make_unique<AudioParameterChoice> (ParameterID { id, hint }, name, c, def, AudioParameterChoiceAttributes().withAutomatable (automatable)));
    }
};

template <typename Fn> std::unique_ptr<AudioProcessorParameterGroup> makeGroup (const String& id, const String& name, Fn&& fill)
{
    auto g = std::make_unique<AudioProcessorParameterGroup> (id, name, "|");
    fill (Builder { *g });
    return g;
}

const NormalisableRange<float> unit { 0.0f, 1.0f }, bipolar { -1.0f, 1.0f };

void addEffects (AudioProcessorValueTreeState::ParameterLayout& layout, int rack)
{
    const String owner (rack == 0 ? "A" : rack == 1 ? "B" : "Master");
    layout.add (makeGroup (rack == 2 ? "m_fx" : ids::layerPrefix (rack) + "fx", rack == 2 ? String ("Master Effects") : "Layer " + owner + " Effects", [&] (Builder b)
    {
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            const auto n = owner + " FX" + String (s + 1);
            b.choice (ids::fx (rack, s, fxp::type), n + " Type", fxNames(), 0, kPhase9);
            b.choice (ids::fx (rack, s, fxp::stereo), n + " Stereo", { "Stereo", "Middle", "Sides", "Left", "Right" }, 0, kPhase9);
            b.real (ids::fx (rack, s, fxp::mix), n + " Mix", unit, 0.5f, percent, kPhase9);
            for (int k = 0; k < kNumFxControls; ++k) b.real (ids::fx (rack, s, fxp::c1 + k), n + " Control " + String (k + 1), unit, 0.5f, percent, kPhase9);
        }
    }));
}

void addLayer (AudioProcessorValueTreeState::ParameterLayout& layout, int l)
{
    const String letter (l == 0 ? "A" : "B"), prefix (ids::layerPrefix (l));
    const auto old = [l] (bool existed) { return l == 0 && existed ? kPhase1 : kPhase2; };

    for (int o = 0; o < kNumOscs; ++o)
        layout.add (makeGroup (prefix + "osc" + String (o + 1), "Layer " + letter + " Osc " + String (o + 1), [&] (Builder b)
        {
            const auto n = [&] (const char* t) { return letter + " Osc" + String (o + 1) + " " + t; };
            const auto id = [&] (int p) { return ids::osc (l, o, p); };
            const int h = old (o == 0);
            b.choice (id (osc::wave), n ("Wave"), { "Sine", "Triangle", "Saw", "Pulse" }, 2, h);
            b.whole (id (osc::octave), n ("Octave"), -3, 3, 0, h);
            b.whole (id (osc::semi), n ("Semitone"), -12, 12, 0, h);
            b.real (id (osc::fine), n ("Fine"), { -100.0f, 100.0f, 0.1f }, 0.0f, cents, h);
            b.real (id (osc::phase), n ("Start Phase"), unit, 0.0f, degrees, h);
            b.real (id (osc::width), n ("Pulse Width"), { 0.05f, 0.95f }, 0.5f, percent, h);
            b.real (id (osc::level), n ("Level"), unit, o == 0 ? 0.8f : 0.0f, percent, h);
            b.real (id (osc::pan), n ("Pan"), bipolar, 0.0f, sided ("L", "R", "C"), h);
            b.real (id (osc::sub), n ("Sub"), unit, 0.0f, percent);
            b.real (id (osc::noise), n ("Noise"), unit, 0.0f, percent);
            b.whole (id (osc::unison), n ("Unison"), 1, kMaxUnison, 1);
            b.real (id (osc::detune), n ("Unison Detune"), unit, 0.25f, percent);
            b.real (id (osc::spread), n ("Unison Spread"), unit, 0.6f, percent);
            b.real (id (osc::drift), n ("Drift"), unit, 0.0f, percent);
            b.choice (id (osc::shaper), n ("Shaper"), { "Off", "Fold", "Saturate", "Clip" }, 0);
            b.real (id (osc::drive), n ("Drive"), unit, 0.3f, percent);
            b.choice (id (osc::output), n ("Output"), { "Filter", "Direct" }, 0);
            b.choice (id (osc::engine), n ("Engine"), { "Analog", "Wavetable", "Granular", "Resonator", "FM Matrix" }, 0, kPhase3);
            b.real (id (osc::position), n ("Position"), unit, 0.0f, percent, kPhase3);
            b.real (id (osc::spectrum), n ("Spectrum"), unit, 1.0f, percent, kPhase3);
            b.choice (id (osc::warpMode), n ("Warp"), { "Off", "Bend", "Formant" }, 0, kPhase3);
            b.real (id (osc::warpAmount), n ("Warp Amount"), unit, 0.3f, percent, kPhase3);
            b.choice (id (osc::frameSteps), n ("Frames"), { "Smooth", "Steps" }, 0, kPhase3);
            b.choice (id (osc::grMode), n ("Granular Mode"), { "Grains", "Sampler" }, 0, kPhase4);
            b.real (id (osc::grPosition), n ("Grain Position"), unit, 0.0f, percent, kPhase4);
            b.real (id (osc::grSpeed), n ("Stretch Speed"), { 0.0f, 4.0f, 0.0f, 0.5f }, 1.0f, percent, kPhase4);
            b.choice (id (osc::grFreeze), n ("Freeze"), { "Moving", "Frozen" }, 0, kPhase4);
            b.choice (id (osc::grReverse), n ("Reverse"), { "Forward", "Reverse" }, 0, kPhase4);
            b.real (id (osc::grSize), n ("Grain Size"), logRange (0.005f, 0.5f), 0.08f, seconds, kPhase4);
            b.real (id (osc::grDensity), n ("Grain Density"), logRange (1.0f, 100.0f), 25.0f, format ([] (float v) { return withUnit (v, 1, " /s"); }, number), kPhase4);
            b.choice (id (osc::grSync), n ("Grain Sync"), { "Free", "1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32" }, 0, kPhase4);
            b.real (id (osc::grPosRandom), n ("Position Random"), unit, 0.02f, percent, kPhase4);
            b.real (id (osc::grPitch), n ("Grain Pitch"), { -24.0f, 24.0f, 0.01f }, 0.0f, format ([] (float v) { return withUnit (v, 2, " st"); }, number), kPhase4);
            b.real (id (osc::grPitchRandom), n ("Pitch Random"), unit, 0.0f, percent, kPhase4);
            b.choice (id (osc::grWindow), n ("Grain Window"), { "Hann", "Triangle", "Gauss", "Flat" }, 0, kPhase4);
            b.real (id (osc::grShape), n ("Grain Shape"), unit, 0.5f, percent, kPhase4);
            b.real (id (osc::grScatter), n ("Scatter"), unit, 0.3f, percent, kPhase4);
            b.real (id (osc::grSpread), n ("Grain Spread"), unit, 0.4f, percent, kPhase4);
            b.choice (id (osc::grStereo), n ("Grain Stereo"), { "Random", "Alternate" }, 0, kPhase4);
            b.choice (id (osc::rsModel), n ("Resonator Model"), { "String", "Bar", "Plate", "Membrane", "Bell", "Modal" }, 0, kPhase5);
            b.choice (id (osc::rsExciter), n ("Exciter"), { "Strike", "Pluck", "Mallet", "Noise", "Bow", "Input only" }, 0, kPhase5);
            b.real (id (osc::rsExcitation), n ("Excitation"), unit, 0.7f, percent, kPhase5);
            b.real (id (osc::rsHardness), n ("Hardness"), unit, 0.6f, percent, kPhase5);
            b.real (id (osc::rsPosition), n ("Excitation Position"), unit, 0.3f, percent, kPhase5);
            b.real (id (osc::rsResonance), n ("Resonance"), unit, 1.0f, percent, kPhase5);
            b.real (id (osc::rsDecay), n ("Decay"), logRange (0.05f, 30.0f), 3.0f, seconds, kPhase5);
            b.real (id (osc::rsDamping), n ("Damping"), unit, 0.3f, percent, kPhase5);
            b.real (id (osc::rsMaterial), n ("Material"), unit, 0.7f, percent, kPhase5);
            b.real (id (osc::rsInharmonicity), n ("Inharmonicity"), unit, 0.0f, percent, kPhase5);
            b.real (id (osc::rsDensity), n ("Modal Density"), unit, 0.4f, percent, kPhase5);
            b.real (id (osc::rsSpread), n ("Resonance Spread"), unit, 0.4f, percent, kPhase5);
            b.real (id (osc::rsFeedback), n ("Resonator Feedback"), unit, 0.0f, percent, kPhase5);
            b.real (id (osc::fmDepth), n ("FM Depth"), { 0.0f, 2.0f }, 1.0f, percent, kPhase6);
            b.real (id (osc::fmFeedback), n ("FM Feedback"), { 0.0f, 2.0f }, 1.0f, percent, kPhase6);
            b.real (id (osc::fmTime), n ("FM Envelope Time"), logRange (0.1f, 10.0f), 1.0f, percent, kPhase6);
            b.real (id (osc::fmSpread), n ("FM Spread"), unit, 0.0f, percent, kPhase6);
            for (int k = 0; k < kNumOperators; ++k)
                b.real (id (osc::fmLevel1 + k), n ("Operator ") + String (k + 1) + " Level", unit, 1.0f, percent, kPhase6);
        }));

    layout.add (makeGroup (prefix + "links", "Layer " + letter + " Routing", [&] (Builder b)
    {
        for (int k = 0; k < kNumLinks; ++k)
        {
            const auto n = letter + " Link " + String (kLinks[k].from + 1) + ">" + String (kLinks[k].to + 1);
            b.choice (ids::link (l, k, false), n + " Mode", { "Off", "FM", "PM", "Ring", "Sync", "Cross", "Feed" }, 0);
            b.real (ids::link (l, k, true), n + " Amount", unit, 0.3f, percent);
        }
    }));

    const Attr gainText = format ([] (float v) { return withUnit (v, 1, " dB"); }, number);
    for (int f = 0; f < kNumFilters; ++f)
        layout.add (makeGroup (prefix + "flt" + String (f + 1), "Layer " + letter + " Filter " + String (f + 1), [&] (Builder b)
        {
            const int h = f == 0 ? old (true) : kPhase7;
            const auto n = [&] (const char* t) { return letter + " Filter" + String (f + 1) + " " + t; };
            const auto id = [&] (int p) { return ids::filter (l, f, p); };
            b.choice (id (flt::mode), n ("Mode"), { "LP 12", "LP 24", "HP 12", "BP 12", "LP 36", "HP 24", "Notch", "Comb", "Formant", "Ladder", "State variable", "SEM", "Diode ladder", "Off" },
                      f == 0 ? 1 : static_cast<int> (FilterModel::off), h);
            b.real (id (flt::cutoff), n ("Cutoff"), logRange (kMinCutoffHz, kMaxCutoffHz), 6000.0f, hertz, h);
            b.real (id (flt::resonance), n ("Resonance"), unit, 0.1f, percent, h);
            b.real (id (flt::keyTrack), n ("Key Tracking"), unit, f == 0 ? 0.3f : 0.0f, percent, h);
            b.real (id (flt::drive), n ("Drive"), unit, 0.0f, percent, kPhase7);
            b.real (id (flt::morph), n ("Morph"), unit, 0.0f, percent, kPhase7);
            b.real (id (flt::envAmount), n ("Envelope Amount"), bipolar, 0.0f, signedPercent, kPhase7);
            b.choice (id (flt::envSource), n ("Envelope"), { "Envelope 1", "Envelope 2", "Envelope 3", "Envelope 4", "Envelope 5", "Envelope 6" }, 1, kPhase7);
            b.real (id (flt::modAmount), n ("Modulation Amount"), { 0.0f, 2.0f }, 1.0f, percent, kPhase7);
            b.real (id (flt::input), n ("Input Gain"), { -24.0f, 24.0f, 0.1f }, 0.0f, gainText, kPhase7);
            b.real (id (flt::output), n ("Output Gain"), { -24.0f, 24.0f, 0.1f }, 0.0f, gainText, kPhase7);
        }));
    layout.add (makeGroup (prefix + "flt", "Layer " + letter + " Filter Routing", [&] (Builder b)
    {
        b.choice (ids::filterRouting (l), letter + " Filter Routing", { "Serial", "Parallel", "1 > 2+3", "1+2 > 3" }, 0, kPhase7);
    }));

    for (int e = 0; e < kNumEnvelopes; ++e)
        layout.add (makeGroup (prefix + "env" + String (e + 1), "Layer " + letter + (e == 0 ? String (" Amp Envelope") : " Envelope " + String (e + 1)), [&] (Builder b)
        {
            const int h = e == 0 ? old (true) : e == 1 ? kPhase2 : kPhase7;
            const auto n = [&] (const char* t) { return letter + " Env" + String (e + 1) + " " + t; };
            const auto id = [&] (int p) { return ids::env (l, e, p); };
            b.real (id (env::attack), n ("Attack"), logRange (0.001f, 10.0f), 0.005f, seconds, h);
            b.real (id (env::decay), n ("Decay"), logRange (0.005f, 20.0f), e == 0 ? 0.6f : 0.4f, seconds, h);
            b.real (id (env::sustain), n ("Sustain"), unit, e == 0 ? 0.7f : 0.0f, percent, h);
            b.real (id (env::release), n ("Release"), logRange (0.005f, 20.0f), e == 0 ? 0.35f : 0.3f, seconds, h);
            b.real (id (env::velocity), n ("Velocity"), unit, e == 0 ? 0.6f : 0.0f, percent, e == 0 ? h : kPhase7);
            b.real (id (env::hold), n ("Hold"), { 0.0f, 10.0f, 0.0f, 0.3f }, 0.0f, seconds, kPhase7);
            b.real (id (env::curve), n ("Curve"), bipolar, 0.0f, signedPercent, kPhase7);
            b.choice (id (env::loop), n ("Loop"), { "Off", "Loop" }, 0, kPhase7);
            b.choice (id (env::type), n ("Type"), { "AHDSR", "Points" }, 0, kPhase7);
        }));

    for (int i = 0; i < kNumLfos; ++i)
        layout.add (makeGroup (prefix + "lfo" + String (i + 1), "Layer " + letter + " LFO " + String (i + 1), [&] (Builder b)
        {
            const int h = i == 0 ? kPhase2 : kPhase7;
            const auto n = [&] (const char* t) { return letter + " LFO" + String (i + 1) + " " + t; };
            const auto id = [&] (int p) { return ids::lfo (l, i, p); };
            b.choice (id (lfo::shape), n ("Shape"), { "Sine", "Triangle", "Saw", "Square", "S&H", "Reverse saw", "Random", "Smooth random", "Drawn" }, 0, h);
            b.real (id (lfo::rate), n ("Rate"), logRange (0.02f, 40.0f), 4.0f, slowHz, h);
            b.choice (id (lfo::retrigger), n ("Start"), { "Free", "Each note" }, 1, h);
            b.choice (id (lfo::sync), n ("Sync"), { "Off", "4 bars", "2 bars", "1 bar", "1/2 dot", "1/2", "1/2 T", "1/4 dot", "1/4", "1/4 T", "1/8 dot", "1/8", "1/8 T", "1/16 dot", "1/16", "1/16 T", "1/32" }, 0, kPhase7);
            b.real (id (lfo::phase), n ("Phase"), unit, 0.0f, degrees, kPhase7);
            b.real (id (lfo::delay), n ("Delay"), { 0.0f, 10.0f, 0.0f, 0.3f }, 0.0f, seconds, kPhase7);
            b.real (id (lfo::fade), n ("Fade In"), { 0.0f, 10.0f, 0.0f, 0.3f }, 0.0f, seconds, kPhase7);
            b.choice (id (lfo::oneShot), n ("Run"), { "Repeat", "One shot" }, 0, kPhase7);
            b.real (id (lfo::smooth), n ("Smoothing"), unit, 0.0f, percent, kPhase7);
        }));

    layout.add (makeGroup (prefix + "mod", "Layer " + letter + " Modulation", [&] (Builder b)
    {
        for (int s = 0; s < kNumModSlots; ++s)
        {
            const int h = s < 8 ? kPhase2 : kPhase7;
            const auto n = letter + " Mod" + String (s + 1);
            const auto id = [&] (int p) { return ids::mod (l, s, p); };
            b.choice (id (slot::source), n + " Source", mod::sourceNames(), 0, h, false);
            b.choice (id (slot::destination), n + " Destination", mod::destinationNames(), 0, h, false);
            b.real (id (slot::amount), n + " Amount", bipolar, 0.0f, signedPercent, h);
            b.choice (id (slot::polarity), n + " Polarity", { "Source", "Unipolar", "Bipolar" }, 0, kPhase7, false);
            b.real (id (slot::curve), n + " Curve", bipolar, 0.0f, signedPercent, kPhase7);
            b.real (id (slot::lag), n + " Lag", { 0.0f, 5.0f, 0.0f, 0.3f }, 0.0f, seconds, kPhase7);
            b.choice (id (slot::on), n + " On", { "Off", "On" }, 1, kPhase7);
        }
    }));
    const StringArray lengths { "1 bar", "1/2", "1/4", "1/4 T", "1/8 dot", "1/8", "1/8 T", "1/16 dot", "1/16", "1/16 T", "1/32", "1/32 T" };
    jassert (lengths.size() == kNumStepLengths);
    layout.add (makeGroup (prefix + "arp", "Layer " + letter + " Arpeggiator", [&] (Builder b)
    {
        const auto n = [&] (const char* t) { return letter + " Arp " + t; };
        const auto id = [&] (int p) { return ids::arp (l, p); };
        auto written = lengths;
        written.insert (0, "Step");
        b.choice (id (arp::on), n ("On"), { "Off", "On" }, 0, kPhase8);
        b.choice (id (arp::mode), n ("Mode"), { "Up", "Down", "Up/Down", "Random", "As played", "Chord" }, 0, kPhase8);
        b.choice (id (arp::rate), n ("Rate"), lengths, 8, kPhase8);
        b.whole (id (arp::octaves), n ("Octaves"), 1, 4, 1, kPhase8);
        b.real (id (arp::gate), n ("Gate"), { 0.05f, 1.0f }, 0.6f, percent, kPhase8);
        b.real (id (arp::swing), n ("Swing"), unit, 0.0f, percent, kPhase8);
        b.choice (id (arp::latch), n ("Keys"), { "Off", "Hold", "Latch" }, 0, kPhase8);
        b.choice (id (arp::velocity), n ("Velocity"), { "As played", "Accent 2", "Accent 3", "Accent 4", "Rising", "Falling", "Random" }, 0, kPhase8);
        b.choice (id (arp::length), n ("Note Length"), written, 0, kPhase8);
    }));
    layout.add (makeGroup (prefix + "seq", "Layer " + letter + " Sequencer", [&] (Builder b)
    {
        const auto n = [&] (const char* t) { return letter + " Seq " + t; };
        const auto id = [&] (int p) { return ids::seq (l, p); };
        b.choice (id (seq::mode), n ("Mode"), { "Off", "Lanes", "Notes" }, 0, kPhase8);
        b.choice (id (seq::start), n ("Start"), { "Keys", "Song" }, 0, kPhase8);
        b.choice (id (seq::rate), n ("Rate"), lengths, 8, kPhase8);
        b.whole (id (seq::length), n ("Steps"), 1, kNumSteps, 16, kPhase8);
        b.choice (id (seq::direction), n ("Direction"), { "Forward", "Backward", "Ping-pong", "Random" }, 0, kPhase8);
        b.real (id (seq::swing), n ("Swing"), unit, 0.0f, percent, kPhase8);
    }));
    layout.add (makeGroup (prefix + "clock", "Layer " + letter + " Clock", [&] (Builder b)
    {
        b.choice (ids::clock (l, clk::source), letter + " Clock", { "Host", "Internal" }, 0, kPhase8);
        b.real (ids::clock (l, clk::tempo), letter + " Tempo", { 20.0f, 300.0f, 0.1f }, 120.0f, format ([] (float v) { return withUnit (v, 1, " bpm"); }, number), kPhase8);
    }));
    layout.add (makeGroup (prefix + "layer", "Layer " + letter, [&] (Builder b)
    {
        const auto n = [&] (const char* t) { return "Layer " + letter + " " + t; };
        const auto id = [&] (int p) { return ids::layer (l, p); };
        const auto key = AudioParameterIntAttributes().withStringFromValueFunction (noteText).withValueFromStringFunction (noteValue);
        const auto midi = AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v == 0 ? String ("All") : String (v); });
        b.real (id (layer::volume), n ("Volume"), { kSilenceDb, 6.0f, 0.1f, 2.5f }, 0.0f, decibels);
        b.real (id (layer::pan), n ("Pan"), bipolar, 0.0f, sided ("L", "R", "C"));
        b.whole (id (layer::transpose), n ("Transpose"), -24, 24, 0);
        b.whole (id (layer::octave), n ("Octave"), -3, 3, 0);
        b.real (id (layer::detune), n ("Detune"), { -50.0f, 50.0f, 0.1f }, 0.0f, cents);
        b.whole (id (layer::keyLow), n ("Lowest Key"), 0, 127, 0, kPhase2, key);
        b.whole (id (layer::keyHigh), n ("Highest Key"), 0, 127, 127, kPhase2, key);
        b.whole (id (layer::velocityLow), n ("Lowest Velocity"), 1, 127, 1);
        b.whole (id (layer::velocityHigh), n ("Highest Velocity"), 1, 127, 127);
        b.whole (id (layer::channel), n ("MIDI Channel"), 0, kNumMidiChannels, 0, kPhase2, midi);
    }));
}
} // namespace

AudioProcessorValueTreeState::ParameterLayout ParameterManager::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (int l = 0; l < kNumLayers; ++l) addLayer (layout, l);
    for (int rack = 0; rack <= kNumLayers; ++rack) addEffects (layout, rack);

    layout.add (makeGroup ("g", "Global", [] (Builder b)
    {
        b.real (ids::global (global::volume), "Master Volume", { kSilenceDb, 6.0f, 0.1f, 2.5f }, -6.0f, decibels, kPhase1);
        b.real (ids::global (global::tuning), "Master Tuning", { 415.0f, 466.0f, 0.1f }, 440.0f, format ([] (float v) { return withUnit (v, 1, " Hz"); }, number), kPhase1);
        b.whole (ids::global (global::bendRange), "Pitch Bend Range", 0, 24, 2, kPhase1);
        b.whole (ids::global (global::polyphony), "Polyphony", 1, kMaxVoices, kMaxVoices, kPhase1);
        b.group.addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::global (global::bypass), kPhase1 }, "Bypass", false));
        b.choice (ids::global (global::mode), "Layer Mode", { "Single", "Dual" }, 0);
        b.whole (ids::global (global::voicesA), "Voices for Layer A", 1, kMaxVoices - 1, kMaxVoices / 2);
        b.real (ids::global (global::balance), "Layer Balance", bipolar, 0.0f, sided ("A", "B", "A = B"));
        b.choice (ids::global (global::mpe), "MPE", { "Off", "Lower zone", "Upper zone", "Both zones" }, 0, kPhase8, false);
        b.whole (ids::global (global::mpeLower), "MPE Lower Channels", 1, 15, 15, kPhase8);
        b.whole (ids::global (global::mpeUpper), "MPE Upper Channels", 1, 15, 7, kPhase8);
        b.whole (ids::global (global::mpeBend), "MPE Bend Range", 0, 96, 48, kPhase8);
    }));
    return layout;
}

ParameterManager::ParameterManager (AudioProcessorValueTreeState& s)
{
    static_assert (std::is_standard_layout_v<ParameterValues> && sizeof (ParameterValues) % sizeof (float) == 0);
    static const ParameterValues shape {}; // only its member addresses are used
    const auto* origin = reinterpret_cast<const float*> (&shape);
    const auto bind = [&] (const float& member, const String& id)
    {
        auto* raw = s.getRawParameterValue (id);
        jassert (raw != nullptr);
        entries.push_back ({ raw, static_cast<size_t> (&member - origin) });
    };

    for (int l = 0; l < kNumLayers; ++l)
    {
        const auto& v = shape.layers[l];
        for (int o = 0; o < kNumOscs; ++o)
            for (int p = 0; p < osc::count; ++p) bind (v.osc[o][p], ids::osc (l, o, p));
        for (int k = 0; k < kNumLinks; ++k)
        {
            bind (v.linkMode[k], ids::link (l, k, false));
            bind (v.linkAmount[k], ids::link (l, k, true));
        }
        for (int f = 0; f < kNumFilters; ++f)
            for (int p = 0; p < flt::count; ++p) bind (v.filter[f][p], ids::filter (l, f, p));
        bind (v.filterRouting, ids::filterRouting (l));
        for (int e = 0; e < kNumEnvelopes; ++e)
            for (int p = 0; p < env::count; ++p) bind (v.env[e][p], ids::env (l, e, p));
        for (int i = 0; i < kNumLfos; ++i)
            for (int p = 0; p < lfo::count; ++p) bind (v.lfo[i][p], ids::lfo (l, i, p));
        for (int m = 0; m < kNumModSlots; ++m)
            for (int p = 0; p < slot::count; ++p) bind (v.mod[m][p], ids::mod (l, m, p));
        for (int p = 0; p < arp::count; ++p) bind (v.arp[p], ids::arp (l, p));
        for (int p = 0; p < seq::count; ++p) bind (v.seq[p], ids::seq (l, p));
        for (int p = 0; p < clk::count; ++p) bind (v.clock[p], ids::clock (l, p));
        for (int p = 0; p < layer::count; ++p) bind (v.layer[p], ids::layer (l, p));
        for (int k = 0; k < kNumFxSlots; ++k)
            for (int p = 0; p < fxp::count; ++p) bind (v.fx[k][p], ids::fx (l, k, p));
    }
    for (int p = 0; p < global::count; ++p) bind (shape.global[p], ids::global (p));
    for (int k = 0; k < kNumFxSlots; ++k)
        for (int p = 0; p < fxp::count; ++p) bind (shape.masterFx[k][p], ids::fx (2, k, p));
    jassert (entries.size() == sizeof (ParameterValues) / sizeof (float)); // nothing forgotten
}

void ParameterManager::read (ParameterValues& v) const noexcept
{
    auto* out = reinterpret_cast<float*> (&v);
    for (const auto& e : entries) out[e.offset] = e.source->load (std::memory_order_relaxed);
}
}
