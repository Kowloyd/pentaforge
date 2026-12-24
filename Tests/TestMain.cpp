// Unit, audio-quality and performance tests. Exit code 0 means every check passed.
//   PentaforgeTests [folder]   with a folder, screenshots of each page are saved there
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <iostream>
#include <complex>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include "AllocationGuard.h"
#include "Core/Constants.h"
#include "Engines/FmMatrix/FmMatrixEngine.h"
#include "Envelopes/Envelope.h"
#include "Effects/FxChain.h"
#include "Filters/Filter.h"
#include "GUI/ShapeEditors.h"
#include "Modulation/Lfo.h"
#include "Mpe/MpeZones.h"
#include "Presets/FactoryPresets.h"
#include "Randomize/ParameterLocks.h"
#include "SampleManager/FactorySamples.h"
#include "Sequencer/LayerSequencer.h"
#include "Engines/Wavetable/FactoryTables.h"
#include "GUI/Pages/WavetablePage.h"
#include "GUI/Pages/GranularPage.h"
#include "Plugin/PluginEditor.h"
#include "SampleManager/SampleLibrary.h"
#include "WavetableEditor/WavetableTools.h"
#include <thread>

using namespace juce;
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal") // exact silence is meant literally here
namespace ids
{
using namespace penta::ids;
const String oscWave = osc (0, 0, penta::osc::wave), oscOctave = osc (0, 0, penta::osc::octave), oscWidth = osc (0, 0, penta::osc::width), oscLevel = osc (0, 0, penta::osc::level),
             oscPan = osc (0, 0, penta::osc::pan), filterMode = filter (0, 0, penta::flt::mode), cutoff = filter (0, 0, penta::flt::cutoff), resonance = filter (0, 0, penta::flt::resonance),
             keyTrack = filter (0, 0, penta::flt::keyTrack), attack = env (0, 0, penta::env::attack), decay = env (0, 0, penta::env::decay), sustain = env (0, 0, penta::env::sustain),
             release = env (0, 0, penta::env::release), velocityAmount = env (0, 0, penta::env::velocity), volume = global (penta::global::volume), tuning = global (penta::global::tuning),
             bendRange = global (penta::global::bendRange), polyphony = global (penta::global::polyphony), bypass = global (penta::global::bypass), mode = global (penta::global::mode);
}
using penta::Shaper; using penta::LinkMode; using penta::FactoryTables; using penta::Wavetable;
namespace tools = penta::tools;

namespace
{
int failures = 0, checks = 0;
void check (bool ok, const String& what)
{
    ++checks;
    if (! ok) ++failures;
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
}
void section (const char* name) { std::cout << "\n" << name << std::endl; }

struct Rig
{
    Rig (double sampleRate = 48000.0, int blockSize = 512) : rate (sampleRate), block (blockSize)
    {
        p.setPlayConfigDetails (0, 2, rate, block);
        p.prepareToPlay (rate, block);
    }
    void set (const String& id, float value)
    {
        auto* q = p.state.getParameter (id);
        q->setValueNotifyingHost (q->convertTo0to1 (value));
    }
    void plain() // a bare, steady tone for measurements
    {
        set (ids::cutoff, 20000); set (ids::resonance, 0); set (ids::keyTrack, 0); set (ids::sustain, 1);
        set (ids::velocityAmount, 0); set (ids::volume, 0); set (ids::attack, 0.001f); set (ids::release, 0.01f); set (ids::oscLevel, 1);
    }
    /** Renders with events given in absolute samples. */
    AudioBuffer<float> run (int samples, const MidiBuffer& events = {})
    {
        AudioBuffer<float> all (2, samples);
        for (int pos = 0; pos < samples; pos += block)
        {
            const int n = jmin (block, samples - pos);
            AudioBuffer<float> b (all.getArrayOfWritePointers(), 2, pos, n);
            MidiBuffer m;
            m.addEvents (events, pos, n, -pos);
            p.processBlock (b, m);
        }
        return all;
    }
private:
    std::unique_ptr<PentaforgeProcessor> owner { std::make_unique<PentaforgeProcessor>() }; // too large for the 1 MB stack on Windows
public:
    PentaforgeProcessor& p { *owner };
    double rate;
    int block;
};

MidiBuffer note (int n, int on = 0, int off = -1, float vel = 1.0f)
{
    MidiBuffer m;
    m.addEvent (MidiMessage::noteOn (1, n, vel), on);
    if (off >= 0) m.addEvent (MidiMessage::noteOff (1, n), off);
    return m;
}

float peak (const AudioBuffer<float>& b, int from = 0) { return b.getMagnitude (from, b.getNumSamples() - from); }
bool finite (const AudioBuffer<float>& b)
{
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}
/** A test recording: a sine with its first overtone, slightly different on the right. */
File writeTone (const File& folder, const String& name, double hz, double seconds, double rate = 44100.0, bool stereo = true, double glide = 0)
{
    const int n = (int) (seconds * rate); AudioBuffer<float> b (stereo ? 2 : 1, n);
    for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < n; ++i)
        b.setSample (c, i, (float) (0.5 * std::sin (MathConstants<double>::twoPi * hz * i / rate * (1 + glide * i / n)) + (c ? 0.1 : 0.15) * std::sin (MathConstants<double>::twoPi * 2 * hz * i / rate)));
    const auto f = folder.getChildFile (name); f.deleteFile(); std::unique_ptr<OutputStream> out = f.createOutputStream();
    auto w = WavAudioFormat().createWriterFor (out, AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (b.getNumChannels()).withBitsPerSample (24));
    if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, n);
    return f;
}
struct ScratchFolder { ScratchFolder() : dir (File::createTempFile ("pentaforge")) { dir.createDirectory(); } ~ScratchFolder() { dir.deleteRecursively(); } File dir; };

/** A sound that differs everywhere, so that every change of position is audible. */
penta::SampleMapPtr glideMap()
{
    static ScratchFolder scratch; String problem;
    return std::make_shared<const penta::SampleMap> (std::vector<penta::SampleZone> { penta::SampleLibrary::wholeZone (penta::SampleLibrary::load (writeTone (scratch.dir, "glide.wav", 220, 2.0, 44100, true, 1.0), problem)) });
}

penta::SampleMapPtr toneMap (double hz = 220.0, int root = 57)
{
    static ScratchFolder scratch; String problem;
    const auto file = writeTone (scratch.dir, "tone" + String (hz, 0) + ".wav", hz, 2.0);
    auto z = penta::SampleLibrary::wholeZone (penta::SampleLibrary::load (file, problem)); z.root = root; z.loop = true;
    z.loopStart = roundToInt (100 * 44100.0 / hz); z.loopEnd = roundToInt (300 * 44100.0 / hz); z.repair();
    return std::make_shared<const penta::SampleMap> (std::vector<penta::SampleZone> { z });
}

float difference (const AudioBuffer<float>& a, const AudioBuffer<float>& b)
{
    float d = 0;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < jmin (a.getNumSamples(), b.getNumSamples()); ++i)
        d = jmax (d, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return d;
}

constexpr int kOrder = 16, kFft = 1 << kOrder;
std::vector<float> spectrum (const AudioBuffer<float>& b, int from)
{
    std::vector<float> d (kFft * 2, 0.0f);
    std::copy_n (b.getReadPointer (0, from), kFft, d.begin());
    dsp::WindowingFunction<float> w (kFft, dsp::WindowingFunction<float>::blackmanHarris);
    w.multiplyWithWindowingTable (d.data(), kFft);
    dsp::FFT (kOrder).performFrequencyOnlyForwardTransform (d.data());
    d.resize (kFft / 2);
    return d;
}
double strongestHz (const std::vector<float>& s, double rate)
{
    const auto k = std::max_element (s.begin() + 2, s.end() - 2) - s.begin();
    const double a = std::log (s[(size_t) k - 1] + 1e-12), b = std::log (s[(size_t) k] + 1e-12), c = std::log (s[(size_t) k + 1] + 1e-12);
    return (double (k) + 0.5 * (a - c) / (a - 2 * b + c)) * rate / kFft;
}

//==============================================================================
void testTuning()
{
    section ("Tuning at every sample rate");
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        double worst = 0;
        for (int n : { 45, 69, 93, 105 })
        {
            Rig r (rate);
            r.plain(); r.set (ids::oscWave, 0);
            const auto a = r.run (8192 + kFft, note (n));
            worst = jmax (worst, std::abs (1200.0 * std::log2 (strongestHz (spectrum (a, 8192), rate) / MidiMessage::getMidiNoteInHertz (n))));
        }
        check (worst < 0.1, String (rate, 0) + " Hz: largest error " + String (worst, 4) + " cents");
    }
}

void testAliasing()
{
    section ("Aliasing: energy outside the harmonic series");
    for (double rate : { 44100.0, 96000.0 })
        for (int wave : { 1, 2, 3 })
        {
            double worst = -300; int worstNote = 0;
            for (int n : { 60, 84, 96, 103, 108 })
            {
                Rig r (rate);
                r.plain(); r.set (ids::oscWave, (float) wave); r.set (ids::oscWidth, 0.3f);
                const auto s = spectrum (r.run (8192 + kFft, note (n)), 8192);
                const double bin = MidiMessage::getMidiNoteInHertz (n) / rate * kFft;
                float top = 0, stray = 0;
                for (size_t k = 8; k < s.size(); ++k)
                {
                    const double h = double (k) / bin, away = std::abs (h - std::round (h)) * bin;
                    if (away < 6 && std::round (h) > 0) top = jmax (top, s[k]); else if (away > 12 || std::round (h) < 1) stray = jmax (stray, s[k]);
                }
                const double db = Decibels::gainToDecibels (stray / top, -300.0f);
                if (db > worst) { worst = db; worstNote = n; }
            }
            const char* names[] { "sine", "triangle", "saw", "pulse" };
            check (worst < -80, String (names[wave]) + " at " + String (rate, 0) + " Hz: worst stray component "
                                    + String (worst, 1) + " dB (note " + String (worstNote) + ")");
        }
}

void testBlockSizes()
{
    section ("Same sound at every buffer size");
    MidiBuffer m = note (52, 100, 20000);
    m.addEvents (note (59, 1777, 30001, 0.6f), 0, -1, 0);
    Rig ref (48000, 32);
    const auto expected = ref.run (48000, m);
    for (int size : { 1, 17, 64, 333, 512, 2048 })
    {
        Rig r (48000, size);
        const float d = difference (expected, r.run (48000, m));
        check (d < 0.002f && peak (expected) > 0.05f, "buffer " + String (size) + ": largest difference " + String (d, 6));
    }
}

void testBlockSizesRich()
{
    const auto rich = [] (int size)
    {
        Rig r (48000, size); r.set (ids::mode, 1);
        for (int l = 0; l < 2; ++l) for (int o = 0; o < 3; ++o) { r.set (ids::osc (l, o, penta::osc::level), 0.5f); r.set (ids::osc (l, o, penta::osc::unison), 3); r.set (ids::osc (l, o, penta::osc::octave), (float) (o - 1)); }
        r.set (ids::link (0, 0, false), 5); r.set (ids::link (0, 1, false), 4); r.set (ids::link (1, 2, false), 2);
        r.set (ids::mod (0, 0, penta::slot::source), 1); r.set (ids::mod (0, 0, penta::slot::destination), 2); r.set (ids::mod (0, 0, penta::slot::amount), 0.5f);
        MidiBuffer m = note (52, 100, 20000); m.addEvents (note (59, 1777, 30001, 0.6f), 0, -1, 0);
        return r.run (36000, m);
    };
    const auto expected = rich (32);
    for (int size : { 64, 512, 2048 })
    {
        const float d = difference (expected, rich (size));
        check (d < 0.01f, "full patch, buffer " + String (size) + ": largest difference " + String (d, 6) + " at a peak of " + String (peak (expected), 2));
    }
}

void testNotes()
{
    section ("Notes, pedal and voice limits");
    {
        Rig r; MidiBuffer m; Random rnd (7); std::set<int> down; int most = 0;
        for (int i = 0; i < 48000 * 20; i += 211)
        {
            const int n = 24 + rnd.nextInt (80), ch = 1 + rnd.nextInt (3), at = i;
            const int act = rnd.nextInt (12);
            if (act < 6)       m.addEvent (MidiMessage::noteOn (ch, n, 0.1f + 0.9f * rnd.nextFloat()), at);
            else if (act < 10) m.addEvent (MidiMessage::noteOff (ch, n), at);
            else if (act < 11) m.addEvent (MidiMessage::controllerEvent (ch, 64, rnd.nextInt (128)), at);
            else               m.addEvent (MidiMessage::pitchWheel (ch, rnd.nextInt (16384)), at);
        }
        AudioBuffer<float> b (2, 512); bool ok = true;
        for (int pos = 0; pos < 48000 * 20; pos += 512)
        {
            MidiBuffer part; part.addEvents (m, pos, 512, -pos);
            r.p.processBlock (b, part);
            most = jmax (most, r.p.toGui.activeVoices.load()); ok = ok && finite (b) && peak (b) < 8;
        }
        MidiBuffer off;
        for (int ch = 1; ch <= 3; ++ch) { off.addEvent (MidiMessage::controllerEvent (ch, 64, 0), 0);
            for (int n = 0; n < 128; ++n) off.addEvent (MidiMessage::noteOff (ch, n), 0); }
        r.run (512, off);
        const auto tail = r.run (48000 * 2);
        check (ok, "20 s of random playing stays finite and bounded");
        check (most == penta::kMaxVoices, "never more than 16 voices (peak " + String (most) + ")");
        check (peak (tail, 48000) == 0.0f && r.p.toGui.activeVoices == 0, "no stuck notes after all keys are released");
    }
    {
        Rig r; r.plain();
        MidiBuffer m = note (60, 10, 5000);
        m.addEvent (MidiMessage::controllerEvent (1, 64, 127), 0);
        const float held = peak (r.run (24000, m), 20000);
        MidiBuffer up; up.addEvent (MidiMessage::controllerEvent (1, 64, 0), 0);
        check (held > 0.05f && peak (r.run (24000, up), 12000) == 0.0f, "sustain pedal holds, then releases");
    }
    {
        Rig r; r.set (ids::polyphony, 3);
        MidiBuffer m; for (int i = 0; i < 8; ++i) m.addEvent (MidiMessage::noteOn (1, 50 + i, 1.0f), i * 1000);
        r.run (10240, m);
        check (r.p.toGui.activeVoices == 3, "polyphony limit of 3 is respected");
    }
    {
        Rig r; r.plain(); r.set (ids::oscWave, 0); r.set (ids::bendRange, 12);
        MidiBuffer m; m.addEvent (MidiMessage::pitchWheel (1, 16383), 0); m.addEvent (MidiMessage::noteOn (1, 57, 1.0f), 1);
        const double hz = strongestHz (spectrum (r.run (8192 + kFft, m), 8192), r.rate);
        check (std::abs (1200 * std::log2 (hz / 440.0)) < 1.0, "full bend with range 12 raises A3 to " + String (hz, 2) + " Hz");
    }
}

float sharpest (const AudioBuffer<float>& a) // largest jump in slope: a click is a spike here
{
    float worst = 0; const auto* d = a.getReadPointer (0);
    for (int i = 2; i < a.getNumSamples(); ++i) worst = jmax (worst, std::abs (d[i] - 2 * d[i - 1] + d[i - 2]));
    return worst;
}

void testClicks()
{
    section ("Clicks and DC");
    MidiBuffer m; for (int i = 0; i < 60; ++i) m.addEvent (MidiMessage::noteOn (1, 57 + i % 12, 1.0f), i * 1501);
    Rig one; one.plain(); one.set (ids::oscWave, 0); one.set (ids::polyphony, 1); one.set (ids::attack, 0.005f);
    const auto stolen = one.run (96000, m);
    // A hard cut of this signal would jump by up to its peak in one sample.
    const float ratio = sharpest (stolen) / peak (stolen);
    check (ratio < 0.03f, "voice stealing: sharpest step is " + String (ratio * 100, 2) + " % of the peak");

    Rig q; q.plain(); q.set (ids::oscWave, 0); q.run (4800, note (57));
    float worst = 0;
    for (int i = 0; i < 40; ++i)
    {
        q.set (ids::cutoff, i % 2 ? 20000.0f : 200.0f); q.set (ids::oscPan, i % 2 ? -1.0f : 1.0f); q.set (ids::volume, i % 2 ? 0.0f : -20.0f);
        worst = jmax (worst, sharpest (q.run (2048)));
    }
    check (worst < 0.01f, "sudden cutoff, pan and volume jumps: sharpest step " + String (worst, 5));

    float dc = 0;
    for (int w = 0; w < 4; ++w)
    {
        Rig r; r.plain(); r.set (ids::oscWave, (float) w); r.set (ids::oscWidth, 0.1f);
        const auto a = r.run (8192 + kFft, note (69));
        dsp::WindowingFunction<float> win (kFft, dsp::WindowingFunction<float>::blackmanHarris);
        std::vector<float> d (a.getReadPointer (0, 8192), a.getReadPointer (0, 8192) + kFft);
        win.multiplyWithWindowingTable (d.data(), kFft);
        dc = jmax (dc, std::abs (std::accumulate (d.begin(), d.end(), 0.0f) / (float) kFft) / peak (a));
    }
    check (dc < 0.001f, "DC offset below 0.1 % of the peak in every waveform (" + String (dc * 100, 4) + " %)");
}

void testStructure()
{
    section ("Switching settings while a note sounds");
    Rig r; r.plain(); r.set (ids::oscWave, 0); r.set (ids::osc (0, 1, penta::osc::wave), 0); r.set (ids::osc (0, 1, penta::osc::level), 0.7f);
    r.run (9600, note (45)); const float steady = sharpest (r.run (4800)), top = peak (r.run (4800));
    const auto switching = [&] (const String& id, std::initializer_list<int> values, const char* name)
    {
        float worst = 0;
        for (int v : values) { r.set (id, (float) v); worst = jmax (worst, sharpest (r.run (4800))); }
        check (worst < 0.02f * top + 3 * steady, String (name) + ": sharpest step " + String (100 * worst / top, 2) + " % of the peak");
    };
    switching (ids::filterMode, { 0, 1, 3, 1, 0, 1, 9, 12, 7, 8, 13, 11, 4, 1 }, "filter mode");
    switching (ids::link (0, 0, false), { 3, 0, 2, 0 }, "routing (ring, PM)");
    switching (ids::osc (0, 0, penta::osc::shaper), { 2, 0, 2, 0 }, "waveshaper");
    switching (ids::osc (0, 0, penta::osc::unison), { 5, 1, 8, 1 }, "unison");
    switching (ids::osc (0, 0, penta::osc::output), { 1, 0 }, "output");
}

double stray (Rig& r, int n, double extra = 1.0) // strongest component outside the harmonics of the note, in dB
{
    const auto s = spectrum (r.run (8192 + kFft, note (n)), 8192);
    const double bin = extra * MidiMessage::getMidiNoteInHertz (n) / r.rate * kFft;
    float top = 0, off = 0;
    for (size_t k = 8; k < s.size(); ++k)
    {
        const double h = double (k) / bin, away = std::abs (h - std::round (h)) * bin;
        if (away < 6 && std::round (h) > 0) top = jmax (top, s[k]); else if (away > 12 || std::round (h) < 1) off = jmax (off, s[k]);
    }
    return Decibels::gainToDecibels (off / top, -300.0f);
}

void testNonlinearAliasing()
{
    section ("Aliasing of the processes that create new partials (48 kHz)");
    // The limits leave room for a busy machine; the printed numbers are what counts.
    struct Case { const char* name; LinkMode link; Shaper shaper; float amount; int carrier, driver; float limit; };
    for (const auto& c : { Case { "hard sync, saw", LinkMode::sync, Shaper::off, 1.0f, 2, 2, -55 }, Case { "PM, sine by sine", LinkMode::pm, Shaper::off, 0.7f, 0, 0, -75 },
                           Case { "FM, sine by sine", LinkMode::fm, Shaper::off, 0.5f, 0, 0, -75 }, Case { "ring, saw by saw", LinkMode::ring, Shaper::off, 1.0f, 2, 2, -70 },
                           Case { "fold, sine", LinkMode::off, Shaper::fold, 0.6f, 0, 0, -75 }, Case { "saturate, saw", LinkMode::off, Shaper::saturate, 0.6f, 2, 2, -55 },
                           Case { "clip, sine", LinkMode::off, Shaper::clip, 0.6f, 0, 0, -60 } })
    {
        double worst = -300; int worstNote = 0;
        for (int n : { 48, 60, 72, 84, 91 })
        {
            Rig r; r.plain(); r.set (ids::oscLevel, 0); r.set (ids::oscWave, (float) c.driver);
            r.set (ids::osc (0, 1, penta::osc::level), 1); r.set (ids::osc (0, 1, penta::osc::wave), (float) c.carrier);
            if (c.link == LinkMode::sync) r.set (ids::osc (0, 1, penta::osc::semi), 7);
            r.set (ids::link (0, 0, false), (float) (int) c.link); r.set (ids::link (0, 0, true), c.amount);
            r.set (ids::osc (0, 1, penta::osc::shaper), (float) (int) c.shaper); r.set (ids::osc (0, 1, penta::osc::drive), c.amount);
            const double db = stray (r, n);
            if (db > worst) { worst = db; worstNote = n; }
        }
        check (worst < c.limit, String (c.name) + ": worst stray component " + String (worst, 1) + " dB (note " + String (worstNote) + ")");
    }
}

void testLayers()
{
    section ("Layers");
    const auto loud = [] (Rig& r, int key, int ch, float vel)
    {
        MidiBuffer m; m.addEvent (MidiMessage::noteOn (ch, key, vel), 0);
        const float p = peak (r.run (9600, m)); r.p.reset(); return p > 0.005f;
    };
    // Layer A silent, Layer B audible: so any sound proves B is playing.
    Rig r; r.set (ids::mode, 1); r.set (ids::layer (0, penta::layer::volume), -60);
    check (loud (r, 60, 1, 0.8f), "Dual mode adds Layer B");
    r.set (ids::mode, 0); check (! loud (r, 60, 1, 0.8f), "Single mode leaves it out"); r.set (ids::mode, 1);
    r.set (ids::layer (1, penta::layer::keyLow), 60); r.set (ids::layer (1, penta::layer::keyHigh), 72);
    check (! loud (r, 59, 1, 0.8f) && loud (r, 60, 1, 0.8f) && loud (r, 72, 1, 0.8f) && ! loud (r, 73, 1, 0.8f), "keyboard split");
    r.set (ids::layer (1, penta::layer::velocityLow), 64);
    check (! loud (r, 65, 1, 0.4f) && loud (r, 65, 1, 0.9f), "velocity split");
    r.set (ids::layer (1, penta::layer::channel), 5);
    check (! loud (r, 65, 1, 0.9f) && loud (r, 65, 5, 0.9f), "separate MIDI channel");

    for (int a : { 8, 12, 4, 15 })
    {
        Rig v; v.set (ids::mode, 1); v.set (ids::global (penta::global::voicesA), (float) a); v.set (ids::layer (1, penta::layer::keyHigh), 30);
        MidiBuffer m; for (int i = 0; i < 20; ++i) m.addEvent (MidiMessage::noteOn (1, 40 + i, 0.8f), i * 10);
        v.run (2048, m); const int only = v.p.toGui.activeVoices;
        v.set (ids::layer (1, penta::layer::keyHigh), 127); v.p.reset(); v.run (2048, m);
        check (only == a && v.p.toGui.activeVoices == 16, "voice split " + String (a) + " + " + String (16 - a));
    }
    Rig t; t.plain(); t.set (ids::oscWave, 0); t.set (ids::layer (0, penta::layer::octave), 1); t.set (ids::layer (0, penta::layer::transpose), -5);
    const double hz = strongestHz (spectrum (t.run (8192 + kFft, note (62)), 8192), t.rate);
    check (std::abs (1200 * std::log2 (hz / 440.0)) < 0.1, "layer octave and transpose: D4 sounds at " + String (hz, 2) + " Hz");
}

void testModulation()
{
    section ("Modulation: every source and every destination");
    const auto render = [] (int source, int destination, float amount)
    {
        Rig r; r.set (ids::cutoff, 1500); r.set (ids::resonance, 0.4f);
        for (int o = 0; o < 3; ++o)
        {
            const auto s = [&] (int p, float v) { r.set (ids::osc (0, o, p), v); };
            s (penta::osc::wave, 3); s (penta::osc::level, 0.5f); s (penta::osc::unison, 3); s (penta::osc::shaper, 2); s (penta::osc::semi, (float) (o * 5));
            s (penta::osc::sub, 0.3f); s (penta::osc::noise, 0.1f); s (penta::osc::drift, 0.3f);
        }
        if (destination > 165) for (int f = 0; f < 5; ++f) // an effect in every slot that uses all six controls
        {
            static constexpr int types[] { 1, 7, 13, 14, 20 }; r.set (ids::fx (0, f, penta::fxp::type), (float) types[f]); r.set (ids::fx (0, f, penta::fxp::mix), 0.6f);
            const auto& info = penta::fxInfo ((penta::FxType) types[f]); for (int k = 0; k < 6; ++k) r.set (ids::fx (0, f, penta::fxp::c1 + k), info.control[k].unit == penta::FxUnit::sync ? 0.3f : jlimit (0.25f, 0.6f, info.control[k].positionOf (info.control[k].standard)));
            r.set (ids::osc (0, f % 3, penta::osc::level), 1); r.set (ids::layer (0, penta::layer::volume), 6); r.set (ids::global (penta::global::volume), 6); r.set (ids::cutoff, 9000); if (f == 1) { r.set (ids::fx (0, f, penta::fxp::c1), info.control[0].positionOf (0.03f)); r.set (ids::fx (0, f, penta::fxp::c1 + 5), 0); }
            if (f == 4) r.set (ids::fx (0, f, penta::fxp::c1 + 1), 0.95f); // damping needs a comb that rings
        }
        else if (destination > 140)
        {
            for (int f = 0; f < 3; ++f) { r.set (ids::filter (0, f, penta::flt::mode), 10); r.set (ids::filter (0, f, penta::flt::cutoff), 2500); r.set (ids::filter (0, f, penta::flt::input), 6); r.set (ids::filter (0, f, penta::flt::morph), 0.2f); r.set (ids::filter (0, f, penta::flt::envAmount), 0.3f); }
            r.set (ids::env (0, 1, penta::env::sustain), 0.5f);
            for (int i = 0; i < 6; ++i) { r.set (ids::mod (0, 10 + i, penta::slot::source), (float) penta::mod::kLfoSource[i]); r.set (ids::mod (0, 10 + i, penta::slot::destination), 1); r.set (ids::mod (0, 10 + i, penta::slot::amount), 0.2f); }
        }
        else if (destination > 110) for (int o = 0; o < 3; ++o) { auto p = penta::FmPatch::initial(); p.useAlgorithm (2); for (auto& x : p.op) { x.output = 0.4f; x.decay = 0.1f; x.sustain = 0.3f; } for (int k = 0; k < 6; ++k) p.amount[k][k] = 0.4f; r.set (ids::osc (0, o, penta::osc::engine), 4); r.p.patches.set (0, o, p); r.set (ids::osc (0, o, penta::osc::level), 1); r.set (ids::cutoff, 9000); }
        else if (destination > 77) for (int o = 0; o < 3; ++o) { r.set (ids::osc (0, o, penta::osc::engine), 3); r.set (ids::osc (0, o, penta::osc::rsDecay), 0.3f); r.set (ids::osc (0, o, penta::osc::rsHardness), 0.95f); r.set (ids::cutoff, 9000); }
        else if (destination > 47) for (int o = 0; o < 3; ++o) { static const auto tone = glideMap(); r.p.samples.set (0, o, tone); r.set (ids::osc (0, o, penta::osc::engine), 2); r.set (ids::osc (0, o, penta::osc::grPosition), 0.4f); }
        else if (destination > 38) for (int o = 0; o < 3; ++o) { r.set (ids::osc (0, o, penta::osc::engine), 1); r.set (ids::osc (0, o, penta::osc::warpMode), 1); r.set (ids::osc (0, o, penta::osc::position), 0.4f); r.set (ids::osc (0, o, penta::osc::spectrum), 0.6f); }
        r.set (ids::link (0, 0, false), 2); r.set (ids::link (0, 1, false), 3); r.set (ids::link (0, 2, false), 1);
        r.set (ids::mod (0, 0, penta::slot::source), (float) source); r.set (ids::mod (0, 0, penta::slot::destination), (float) destination); r.set (ids::mod (0, 0, penta::slot::amount), amount);
        const bool mpe = source == penta::mod::mpePitch; const int channel = mpe ? 2 : 1; if (mpe) r.set (ids::global (penta::global::mpe), 1);
        if (source >= penta::mod::lane1) { r.set (ids::seq (0, penta::seq::mode), 1); auto q = penta::SeqPattern::empty(); for (auto& row : q.lane) for (auto& x : row) x = 0.8f; r.p.sequences.set (0, q); }
        MidiBuffer m; m.addEvent (MidiMessage::noteOn (channel, 50, 0.7f), 5);
        m.addEvent (MidiMessage::controllerEvent (channel, 74, 110), 0); m.addEvent (MidiMessage::controllerEvent (channel, 11, 70), 0); m.addEvent (MidiMessage::aftertouchChange (channel, 50, 100), 2000); if (mpe) m.addEvent (MidiMessage::pitchWheel (2, 12000), 0);
        m.addEvent (MidiMessage::controllerEvent (1, 1, 100), 0); m.addEvent (MidiMessage::channelPressureChange (1, 90), 0); m.addEvent (MidiMessage::pitchWheel (1, 11000), 0);
        return r.run (12000, m);
    };
    const auto plain = render (0, 0, 0), plainTable = render (0, 39, 0), plainGrains = render (0, 48, 0), plainModes = render (0, 78, 0), plainFm = render (0, 111, 0), plainFilters = render (0, 141, 0), plainEffects = render (0, 166, 0);
    const auto test = [&] (int s, int d, StringArray& dead) { if (const float change = difference (d > 165 ? plainEffects : d > 140 ? plainFilters : d > 110 ? plainFm : d > 77 ? plainModes : d > 47 ? plainGrains : d > 38 ? plainTable : plain, render (s, d, d > 77 && ! penta::mod::destinationNames()[d].contains ("spread") && ! penta::mod::destinationNames()[d].contains ("nharmonicity") && ! penta::mod::destinationNames()[d].contains ("feedback") && penta::mod::destinationNames()[d] != "FX 2 control 6" ? -0.8f : 0.6f)); change < 0.003f) dead.add (penta::mod::sourceNames()[s] + " > " + penta::mod::destinationNames()[d] + " (" + String (change, 5) + ")"); };
    StringArray dead;
    for (int s = 1; s < penta::mod::sourceCount; ++s) test (s, 2, dead);
    check (dead.isEmpty(), "all " + String (penta::mod::sourceCount - 1) + " sources move the filter " + dead.joinIntoString (", "));
    dead.clear();
    for (int d = 1; d < penta::mod::numDestinations(); ++d) test (d > 47 ? penta::mod::velocity : penta::mod::lfo1, d, dead); // a strike is over before the LFO has moved
    check (dead.isEmpty(), "all " + String (penta::mod::numDestinations() - 1) + " destinations respond " + dead.joinIntoString (", "));
    Rig p; p.plain(); p.set (ids::oscWave, 0); p.set (ids::mod (0, 0, penta::slot::source), penta::mod::modWheel); p.set (ids::mod (0, 0, penta::slot::destination), 1); p.set (ids::mod (0, 0, penta::slot::amount), 1);
    MidiBuffer m; m.addEvent (MidiMessage::controllerEvent (1, 1, 127), 0); m.addEvent (MidiMessage::noteOn (1, 45, 1.0f), 1);
    const double hz = strongestHz (spectrum (p.run (8192 + kFft, m), 8192), p.rate);
    check (std::abs (1200 * std::log2 (hz / 440.0)) < 0.5, "full pitch amount is exactly two octaves (" + String (hz, 2) + " Hz)");
}

void testPhase1()
{
    section ("Projects saved with phase 1");
    const File folder (PENTAFORGE_TEST_DATA); MemoryBlock saved, audio;
    folder.getChildFile ("phase1.state").loadFileAsData (saved); folder.getChildFile ("phase1.f32").loadFileAsData (audio);
    Rig r; for (auto* q : r.p.getParameters()) if (q != r.p.getBypassParameter()) q->setValueNotifyingHost (0.7f); // must all be replaced on load
    r.p.setStateInformation (saved.getData(), (int) saved.getSize()); r.p.reset();
    MidiBuffer m = note (48, 0, 12000, 0.8f); m.addEvents (note (55, 3000, 13000, 0.5f), 0, -1, 0); m.addEvents (note (64, 6000, 14000), 0, -1, 0);
    const auto a = r.run (20000, m); const auto* old = static_cast<const float*> (audio.getData()); float d = 0, top = 0;
    for (int i = 0; i < 20000; ++i) { d = jmax (d, std::abs (a.getSample (0, i) - old[i])); top = jmax (top, std::abs (old[i])); }
    check (audio.getSize() == 80000 && top > 0.05f && d < 0.001f, "sound the same: largest difference " + String (d, 6) + " at a peak of " + String (top, 3));
}

void testPhase2()
{
    section ("Projects saved with phase 2");
    const File folder (PENTAFORGE_TEST_DATA); MemoryBlock saved, audio;
    folder.getChildFile ("phase2.state").loadFileAsData (saved); folder.getChildFile ("phase2.f32").loadFileAsData (audio);
    Rig r; for (auto* q : r.p.getParameters()) if (q != r.p.getBypassParameter()) q->setValueNotifyingHost (0.7f);
    r.p.setStateInformation (saved.getData(), (int) saved.getSize()); r.p.reset();
    MidiBuffer m = note (48, 0, 12000, 0.8f); m.addEvents (note (55, 3000, 13000, 0.5f), 0, -1, 0); m.addEvents (note (64, 6000, 14000), 0, -1, 0);
    const auto a = r.run (20000, m); const auto* old = static_cast<const float*> (audio.getData()); float d = 0, top = 0, low = 0;
    // Since phase 4 the waveshaper has no DC offset any more, so only what lies above 40 Hz has to agree.
    IIRFilter now[2], then[2]; for (auto* f : { &now[0], &now[1], &then[0], &then[1] }) f->setCoefficients (IIRCoefficients::makeHighPass (48000, 40));
    for (int i = 0; i < 20000; ++i)
    {
        const float x = a.getSample (0, i), y = old[i]; low = jmax (low, std::abs (x - y)); top = jmax (top, std::abs (y));
        d = jmax (d, std::abs (now[1].processSingleSampleRaw (now[0].processSingleSampleRaw (x)) - then[1].processSingleSampleRaw (then[0].processSingleSampleRaw (y))));
    }
    std::cout << "        (including the removed offset the difference is " << low << ")" << std::endl;
    check (audio.getSize() == 80000 && top > 0.05f && d < 0.02f, "sound the same: largest difference " + String (d, 6) + " at a peak of " + String (top, 3));
}

float frameDifference (const Wavetable::Frame& a, const Wavetable::Frame& b) { float d = 0; for (size_t i = 0; i < jmin (a.size(), b.size()); ++i) d = jmax (d, std::abs (a[i] - b[i])); return d; }

void useTable (Rig& r, int o, int factory, float position)
{
    r.p.wavetables.set (0, o, FactoryTables::get (factory)); r.set (ids::osc (0, o, penta::osc::engine), 1); r.set (ids::osc (0, o, penta::osc::position), position);
}

void testWavetableSound()
{
    section ("Wavetable engine");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        double worst = -300; String where;
        for (int table : { 0, 6, 7, 10, 12 }) for (int n : { 36, 48, 72, 96, 108 })
        {
            Rig r (rate); r.plain(); useTable (r, 0, table, 0.77f);
            const double db = stray (r, n); if (db > worst) { worst = db; where = FactoryTables::names()[table] + ", note " + String (n); }
        }
        check (worst < -75, String (rate, 0) + " Hz: worst stray component " + String (worst, 1) + " dB (" + where + ")");
    }
    for (int warp : { 1, 2 })
    {
        double worst = -300; for (int n : { 48, 72, 84 }) { Rig r; r.plain(); useTable (r, 0, 0, 0.66f); r.set (ids::osc (0, 0, penta::osc::warpMode), (float) warp); r.set (ids::osc (0, 0, penta::osc::warpAmount), 0.6f); worst = jmax (worst, stray (r, n)); }
        check (worst < -50, String (warp == 1 ? "bend" : "formant") + " warp of a saw: worst stray component " + String (worst, 1) + " dB");
    }
    {
        Rig r; r.plain(); useTable (r, 0, 0, 0.0f); const auto s = spectrum (r.run (8192 + kFft, note (69)), 8192); // the first frame is a sine
        check (std::abs (1200 * std::log2 (strongestHz (s, r.rate) / 440.0)) < 0.1, "tuning");
        Rig t; t.plain(); useTable (t, 0, 0, 1.0f); t.set (ids::osc (0, 0, penta::osc::spectrum), 0); const auto q = spectrum (t.run (8192 + kFft, note (45)), 8192);
        const auto at = [&] (double hz) { return q[(size_t) roundToInt (hz * kFft / 48000)]; };
        check (at (330) < at (110) * 0.001f, "spectrum at 0 leaves only the fundamental of a square wave");
    }
    {
        Rig r; r.plain(); useTable (r, 0, 8, 0.1f); r.run (9600, note (45)); const float steady = sharpest (r.run (4800)), top = peak (r.run (4800)); float worst = 0;
        for (int i = 0; i < 12; ++i) { r.p.wavetables.set (0, 0, FactoryTables::get (i % 2 ? 8 : 0)); worst = jmax (worst, sharpest (r.run (2400))); }
        check (worst < 0.05f * top + 3 * steady, "replacing the table while a note sounds: sharpest step " + String (100 * worst / top, 2) + " % of the peak");
        worst = 0; for (int i = 0; i < 20; ++i) { r.set (ids::osc (0, 0, penta::osc::position), i % 2 ? 0.3f : 0.0f); r.set (ids::osc (0, 0, penta::osc::spectrum), i % 3 ? 1.0f : 0.3f); worst = jmax (worst, sharpest (r.run (2400))); }
        check (worst < 0.05f * top + 3 * steady, "position and spectrum jumps: sharpest step " + String (100 * worst / top, 2) + " % of the peak");
        worst = 0; for (int i = 0; i < 6; ++i) { r.set (ids::osc (0, 0, penta::osc::engine), (float) (i % 2)); r.set (ids::oscWave, 0); worst = jmax (worst, sharpest (r.run (4800))); }
        check (worst < 0.05f * top + 3 * steady, "switching engines: sharpest step " + String (100 * worst / top, 2) + " % of the peak");
    }
    StringArray flawed; for (int i = 0; i < FactoryTables::names().size(); ++i)
    {
        const auto t = FactoryTables::get (i); bool ok = t->valid() && t->numFrames() == 64; for (auto& f : t->frames) { float top = 0; for (float x : *f) { ok = ok && std::isfinite (x); top = jmax (top, std::abs (x)); } ok = ok && top > 0.99f && top < 1.01f; }
        for (int j = 0; j < i; ++j) ok = ok && frameDifference (t->frame (40), FactoryTables::get (j)->frame (40)) > 0.05f;
        if (! ok) flawed.add (t->name);
    }
    check (flawed.isEmpty(), String (FactoryTables::names().size()) + " factory tables are complete and different " + flawed.joinIntoString (", "));
}

void testTableExchange (int replacements = 400, int pause = 0) // a memory checker needs fewer, and gaps between blocks
{
    section ("Replacing tables while the audio thread plays");
    Rig r (48000, 64); r.set (ids::mode, 1); for (int o = 0; o < 3; ++o) { useTable (r, o, 0, 0.5f); r.set (ids::osc (0, o, penta::osc::level), 0.5f); r.set (ids::osc (1, o, penta::osc::engine), 1); }
    MidiBuffer m; for (int i = 0; i < 16; ++i) m.addEvent (MidiMessage::noteOn (1, 40 + i, 1.0f), 0);
    std::atomic<bool> stop { false }, ok { true }; std::atomic<int> heap { 0 }, blocks { 0 };
    std::thread audio ([&]
    {
        AudioBuffer<float> b (2, 64); MidiBuffer first (m);
        while (! stop) { { AllocationGuard g; r.p.processBlock (b, first); heap += g.count(); } ok = ok && finite (b); ++blocks; if (pause > 0) Thread::sleep (pause); }
    });
    Random rnd (2);
    for (int i = 0; i < replacements; ++i)
    {
        auto t = tools::edited (*FactoryTables::get (rnd.nextInt (13))); auto f = t->frame (3); f[(size_t) rnd.nextInt (2048)] = 0.5f; t->frames[3] = Wavetable::share (f); t->frames.resize ((size_t) (1 + rnd.nextInt (8)), t->frames[0]);
        r.p.wavetables.set (rnd.nextInt (2), rnd.nextInt (3), t);
        if (pause > 0) for (const int seen = blocks; blocks == seen;) Thread::sleep (1); // let every replacement meet the audio thread
    }
    stop = true; audio.join();
    check (ok && heap == 0 && blocks > 20, String (replacements) + " replacements during " + String (blocks.load()) + " blocks: no bad sample, " + String (heap.load()) + " heap calls");
}

void testWavetableTools()
{
    section ("Wavetable editing, import and export");
    const auto source = FactoryTables::get (10); const auto& f = source->frame (20);
    check (frameDifference (tools::fromSpectrum (tools::toSpectrum (f), 2048), f) < 1e-3f, "a wave survives the way through its harmonics");
    {
        const auto bigger = tools::withFrameCount (*source, 256), back = tools::withFrameCount (*bigger, 64);
        check (bigger->numFrames() == 256 && back->numFrames() == 64 && frameDifference (back->frame (63), source->frame (63)) < 1e-6f, "64, 128 and 256 frames");
        const auto small = tools::withFrameSize (*FactoryTables::get (4), 512); check (small->valid() && small->frameSize == 512 && frameDifference (tools::resized (small->frame (30), 2048), FactoryTables::get (4)->frame (30)) < 1e-3f, "changing the resolution keeps the wave");
    }
    {
        auto t = tools::edited (*FactoryTables::get (0)); const auto shape = [] (float phase) { tools::Spectrum s (1024); s.magnitude[1] = 1; s.phase[1] = phase; return tools::fromSpectrum (s, 2048); };
        t->frames[0] = Wavetable::share (shape (0)); t->frames[10] = Wavetable::share (shape (3.0f));
        const auto cross = tools::withMorph (*t, 0, 10, tools::Morph::crossfade), spectral = tools::withMorph (*t, 0, 10, tools::Morph::spectral);
        const auto level = [] (const Wavetable::Frame& w) { return tools::toSpectrum (w).magnitude[1]; };
        check (level (cross->frame (5)) < 0.2f && std::abs (level (spectral->frame (5)) - 1.0f) < 0.01f, "spectral morph keeps harmonics that a crossfade cancels");
    }
    {
        Wavetable::Frame w (2048); for (size_t i = 0; i < 2048; ++i) w[i] = i < 1024 ? 0.4f : -0.2f; const float edge = sharpest (AudioBuffer<float> (std::array<float*, 1> { w.data() }.data(), 1, 2048));
        tools::removeDC (w); tools::normalise (w); float top = 0; double sum = 0; for (float x : w) { top = jmax (top, std::abs (x)); sum += x; }
        auto smooth = w; for (int i = 0; i < 20; ++i) tools::smooth (smooth);
        check (std::abs (top - 1.0f) < 1e-5f && std::abs (sum / 2048) < 1e-5 && tools::toSpectrum (smooth).magnitude[101] < 0.1f * tools::toSpectrum (w).magnitude[101] && edge > 0, "normalize and smooth");
    }
    {
        penta::Formula q; const auto value = [&] (const char* t, float x, float y) { return q.compile (t).isEmpty() ? q.evaluate (x, y) : -999.0f; };
        check (std::abs (value ("2+3*4^2/(1+1)-1", 0, 0) - 25) < 1e-4f && std::abs (value ("-2^2", 0, 0) + 4) < 1e-4f && std::abs (value ("sin(2*pi*x)*y", 0.25f, 0.5f) - 0.5f) < 1e-5f
               && std::abs (value ("max(min(x,y), mod(7,4)) - saw(0.25)", 0, 1) - 2.5f) < 1e-5f && std::abs (value ("tri(0.25)+square(0.6)", 0, 0)) < 1e-5f && value ("1/0+log(-1)", 0, 0) == 0.0f, "formulas give the right numbers");
        StringArray accepted; for (auto* t : { "", "sin", "sin(", "2+", "(1", "1)", "foo(x)", "x y", "min(1)", "*3", "2**3" }) if (q.compile (t).isEmpty()) accepted.add (t);
        accepted.addArray (q.compile (String::repeatedString ("(", 400)).isEmpty() ? StringArray ("deep") : StringArray());
        check (accepted.isEmpty(), "wrong formulas are refused with a message " + accepted.joinIntoString (" | "));
    }
    const auto folder = File::createTempFile ("pentaforge"); folder.createDirectory();
    {
        const auto file = folder.getChildFile ("table.wav"); const auto problem = tools::writeWav (*source, file); tools::Audio a; String how; const auto read = tools::readAudio (file, a);
        const auto t = tools::importAudio ("table", a, how); float d = 1; if (t != nullptr && t->numFrames() == 64) { d = 0; for (int i = 0; i < 64; ++i) d = jmax (d, frameDifference (t->frame (i), source->frame (i))); }
        check (problem.isEmpty() && read.isEmpty() && a.cycleLength == 2048 && d < 1e-6f, "WAV export and import return the same 64 frames");
        const auto junk = folder.getChildFile ("junk.wav"); junk.replaceWithText ("RIFF nonsense"); check (tools::readAudio (junk, a).isNotEmpty(), "a damaged file gives a message");
        for (int bits : { 16, 24, 32 }) for (bool aiff : { false, true })
        {
            if (aiff && bits == 32) continue;
            const auto g = folder.getChildFile ("pcm" + String (bits) + (aiff ? ".aiff" : ".wav")); AudioBuffer<float> b (2, 4096); for (int c = 0; c < 2; ++c) for (int i = 0; i < 4096; ++i) b.setSample (c, i, 0.5f * std::sin (MathConstants<float>::twoPi * (float) i / 2048));
            std::unique_ptr<AudioFormat> format; if (aiff) format = std::make_unique<AiffAudioFormat>(); else format = std::make_unique<WavAudioFormat>();
            std::unique_ptr<OutputStream> out = g.createOutputStream(); auto w = format->createWriterFor (out, AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (bits));
            if (w != nullptr) { w->writeFromAudioSampleBuffer (b, 0, 4096); w.reset(); }
            const auto err = tools::readAudio (g, a); check (err.isEmpty() && a.samples.size() == 4096 && std::abs (a.samples[512] - 0.5f) < 0.001f, "reads " + String (bits) + "-bit stereo " + (aiff ? "AIFF" : "WAV"));
        }
    }
    {
        std::vector<float> tone (66150); double p = 0; // 1.5 s gliding from 196 to 207 Hz while harmonic 3 fades in
        for (size_t i = 0; i < tone.size(); ++i) { const double t = (double) i / (double) tone.size(); p += (196.0 + 11.0 * t) / 44100.0; tone[i] = (float) (0.5 * std::sin (MathConstants<double>::twoPi * p) + 0.25 * std::sin (MathConstants<double>::twoPi * 2 * p) + 0.4 * t * std::sin (MathConstants<double>::twoPi * 3 * p)); }
        const auto t = tools::resynthesise ("tone", tone, 44100.0, 64); bool ok = t != nullptr; double worst = 0;
        if (ok) for (int i : { 0, 20, 40, 63 }) { const auto s = tools::toSpectrum (t->frame (i)); worst = jmax (worst, (double) std::abs (s.magnitude[2] / s.magnitude[1] - 0.5f), std::abs (s.magnitude[3] / s.magnitude[1] - 0.8 * jlimit (0.01, 0.99, i / 63.0))); }
        check (ok && worst < 0.05, "resynthesis follows pitch and harmonics (largest error " + String (100 * worst, 1) + " %)");
        std::vector<float> hiss (30001); Random rnd (4); for (auto& x : hiss) x = rnd.nextFloat() - 0.5f; String how;
        check (tools::importAudio ("hiss", { hiss, 44100.0, 0 }, how) == nullptr && how.isNotEmpty(), "noise without a pitch is refused with a message");
    }
    folder.deleteRecursively();
}

void testWavetablePage()
{
    section ("Wavetable editor");
    Rig r; std::unique_ptr<AudioProcessorEditor> e (r.p.createEditor()); e->addToDesktop (0); e->setVisible (true);
    penta::EditorContext context { r.p.wavetables, r.p.undo, r.p.toGui, r.p.samples, r.p.patches, r.p.shapes, r.p.sequences, {}, {}, {}, {}, {}, {}, {} }; penta::WavetablePage page (r.p.state, 0, context); e->addAndMakeVisible (page); page.setBounds (0, 0, 1464, 762);
    const auto table = [&] { return r.p.wavetables.get (0, 0); }; const auto before = table();
    std::function<Component* (Component&, bool)> find = [&] (Component& c, bool wave) -> Component* { if (wave ? dynamic_cast<penta::WaveCanvas*> (&c) != nullptr : dynamic_cast<penta::HarmonicCanvas*> (&c) != nullptr) return &c; for (auto* k : c.getChildren()) if (auto* f = find (*k, wave)) return f; return nullptr; };
    const auto drag = [&] (Component& c, Point<float> a, Point<float> b)
    {
        const auto event = [&] (Point<float> p) { return MouseEvent (Desktop::getInstance().getMainMouseSource(), p, ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), a, Time::getCurrentTime(), 1, true); };
        c.mouseDown (event (a)); c.mouseDrag (event (b)); c.mouseUp (event (b));
    };
    auto* wave = find (page, true); const auto size = wave->getLocalBounds().toFloat();
    drag (*wave, { size.getWidth() * 0.25f, 10.0f }, { size.getWidth() * 0.5f, 10.0f });
    check (table()->frame (0)[800] > 0.99f && table()->frame (1) == before->frame (1), "drawing changes the wave of this frame only");
    r.p.undo.undo(); check (table() == before, "one undo step takes the whole stroke back");
    auto* bars = find (page, false); const auto area = bars->getLocalBounds().toFloat().reduced (12.0f, 10.0f); const float x = area.getX() + area.getWidth() * 4.5f / 64.0f;
    drag (*bars, { x, area.getY() }, { x, area.getY() }); const auto s = tools::toSpectrum (table()->frame (0));
    check (std::abs (s.magnitude[5] - 1.0f) < 0.01f && std::abs (s.magnitude[1] - 1.0f) < 0.05f && s.magnitude[7] < 0.01f, "dragging a bar sets that harmonic alone");
    page.formula.setText ("square(x)*y"); page.makeFromFormula(); check (table()->numFrames() == 64 && std::abs (table()->frame (63)[100] - 1.0f) < 0.01f && std::abs (table()->frame (0)[100]) < 0.01f, "a formula fills the table");
    const auto made = table(); page.formula.setText ("square("); page.makeFromFormula(); check (table() == made && page.getStatus().isNotEmpty(), "a wrong formula changes nothing and says why: " + page.getStatus());
    page.import (File (PENTAFORGE_TEST_DATA).getChildFile ("phase1.state"), false); check (table() == made && page.getStatus().isNotEmpty(), "an unreadable file changes nothing and says why: " + page.getStatus());
}

void testWavetableState()
{
    section ("Wavetables in projects");
    Rig a, b; auto own = tools::edited (*FactoryTables::get (3)); own->name = "Mine"; a.p.wavetables.set (0, 1, own); a.p.wavetables.set (1, 2, FactoryTables::get (7));
    MemoryBlock d; a.p.getStateInformation (d); b.p.setStateInformation (d.getData(), (int) d.getSize());
    const auto mine = b.p.wavetables.get (0, 1), factory = b.p.wavetables.get (1, 2); float worst = 0; if (mine->numFrames() == 64) for (int i = 0; i < 64; ++i) worst = jmax (worst, frameDifference (mine->frame (i), own->frame (i))); else worst = 9;
    check (worst == 0.0f && mine->name == "Mine" && factory->factoryIndex == 7 && b.p.wavetables.get (0, 0)->factoryIndex == 0, "own and factory tables return exactly (project size " + String (d.getSize() / 1024) + " kB)");
    auto tree = a.p.wavetables.save(); tree.getChild (0).setProperty ("data", MemoryBlock ("broken", 6), nullptr); penta::WavetableStore s;
    check (s.load (tree).size() == 1 && s.get (0, 1)->factoryIndex == 0, "a damaged table gives a message and falls back to a factory table");
    a.p.undo.changeTable (a.p.wavetables, 0, 0, a.p.wavetables.get (0, 0), FactoryTables::get (5)); a.p.undo.undo(); const int undone = a.p.wavetables.get (0, 0)->factoryIndex; a.p.undo.redo();
    check (undone == 0 && a.p.wavetables.get (0, 0)->factoryIndex == 5, "table changes can be undone and redone");
}

void useSample (Rig& r, int o, penta::SampleMapPtr m, int mode)
{
    r.p.samples.set (0, o, std::move (m)); r.set (ids::osc (0, o, penta::osc::engine), 2); r.set (ids::osc (0, o, penta::osc::grMode), (float) mode);
    r.set (ids::osc (0, o, penta::osc::grPosRandom), 0); r.set (ids::osc (0, o, penta::osc::grScatter), 0); r.set (ids::osc (0, o, penta::osc::grSpread), 0);
}

void testGranularSound()
{
    section ("Granular engine");
    const auto tone = toneMap();
    const auto pitch = [&] (int mode, int key, float speed, double rate)
    {
        Rig r (rate); r.plain(); useSample (r, 0, tone, mode); r.set (ids::osc (0, 0, penta::osc::grSpeed), speed); r.set (ids::osc (0, 0, penta::osc::grSize), 0.2f); r.set (ids::osc (0, 0, penta::osc::grScatter), 0.8f); // regular grains would add a comb of their own
        const auto s = spectrum (r.run (8192 + kFft, note (key)), 8192); return strongestHz (s, rate);
    };
    for (double rate : { 44100.0, 96000.0 })
        check (std::abs (1200 * std::log2 (pitch (1, 69, 1, rate) / 440.0)) < 1.0, "sampler plays in tune at " + String (rate, 0) + " Hz");
    double worst = 0; for (float speed : { 0.0f, 0.25f, 1.0f, 3.0f }) worst = jmax (worst, std::abs (1200 * std::log2 (pitch (0, 69, speed, 48000) / 440.0)));
    check (worst < 35, "stretching leaves the pitch alone (largest error " + String (worst, 1) + " cents)");
    {
        Rig r; r.plain(); useSample (r, 0, tone, 1); const auto a = r.run (48000 * 6, note (57)); // three times the length of the file
        check (peak (a, 48000 * 5) > 0.02f && sharpest (a) < 0.02f * peak (a), "the loop holds a note without clicks: sharpest step " + String (100 * sharpest (a) / peak (a), 2) + " % of the peak");
    }
    {
        Rig r; r.plain(); useSample (r, 0, toneMap (9000.0, 60), 1); const float up = peak (r.run (24000, note (84)), 4800); // 36 kHz: above what can be played
        Rig q; q.plain(); useSample (q, 0, toneMap (9000.0, 60), 1); const float normal = peak (q.run (24000, note (60)), 4800);
        check (up < 0.03f * normal, "sounds pushed above Nyquist disappear instead of aliasing (" + String (100 * up / normal, 2) + " %)");
    }
    {
        Rig r; r.set (ids::cutoff, 20000); useSample (r, 0, tone, 0); r.set (ids::osc (0, 0, penta::osc::grSize), 0.5f); r.set (ids::osc (0, 0, penta::osc::grDensity), 100); r.set (ids::osc (0, 0, penta::osc::grPitchRandom), 1); r.set (ids::osc (0, 0, penta::osc::grPosRandom), 1);
        MidiBuffer m; for (int i = 0; i < 16; ++i) m.addEvent (MidiMessage::noteOn (1, 40 + i * 2, 1.0f), 0);
        const auto a = r.run (96000, m); check (finite (a) && peak (a) > 0.01f && peak (a) < 4, "the densest cloud with 16 notes stays under control (peak " + String (peak (a), 2) + ")");
    }
    {
        Rig r; r.plain(); useSample (r, 0, tone, 1); r.run (9600, note (57)); const float top = peak (r.run (4800)); float worstStep = 0; const auto other = toneMap (330.0, 57);
        for (int i = 0; i < 8; ++i) { r.p.samples.set (0, 0, i % 2 ? tone : other); worstStep = jmax (worstStep, sharpest (r.run (4800))); }
        r.p.samples.set (0, 0, nullptr); worstStep = jmax (worstStep, sharpest (r.run (4800)));
        check (worstStep < 0.1f * top, "replacing or removing the sample while a note sounds: sharpest step " + String (100 * worstStep / top, 2) + " % of the peak");
        check (peak (r.run (4800)) == 0.0f, "an empty slot is silent");
    }
}

void useResonator (Rig& r, int o, penta::ResonatorModel m, penta::Exciter e, float decay = 4)
{
    const auto s = [&] (int p, float v) { r.set (ids::osc (0, o, p), v); };
    s (penta::osc::engine, 3); s (penta::osc::rsModel, (float) (int) m); s (penta::osc::rsExciter, (float) (int) e); s (penta::osc::rsDecay, decay); s (penta::osc::rsSpread, 0);
}

void testResonator()
{
    section ("Resonator engine");
    using Model = penta::ResonatorModel; using Exc = penta::Exciter;
    const char* names[] { "string", "bar", "plate", "membrane", "bell", "modal" };
    for (int m = 0; m < 6; ++m)
    {
        Rig r; r.plain(); useResonator (r, 0, (Model) m, Exc::strike, 20); r.set (ids::osc (0, 0, penta::osc::rsPosition), 0.13f);
        const auto a = r.run (4096 + kFft, note (57)); const auto s = spectrum (a, 4096);
        // The mode at the note's own pitch must be there, exactly in tune.
        const size_t at = (size_t) roundToInt (220.0 * kFft / 48000); float near = 0; size_t best = 0; for (size_t k = at - 6; k <= at + 6; ++k) if (s[k] > near) { near = s[k]; best = k; }
        check (near > 0.02f * *std::max_element (s.begin(), s.end()) && std::abs ((double) best - 220.0 * kFft / 48000) < 1.5 && peak (a) > 0.03f && peak (a) < 0.45f, String (names[m]) + " rings at its note (peak " + String (peak (a), 2) + ")");
    }
    {
        const auto level = [] (double rate, int block) { Rig r (rate, block); r.plain(); useResonator (r, 0, Model::string, Exc::strike, 3); const auto a = r.run ((int) (rate * 3), note (57)); return std::pair<float, float> { peak (a), a.getMagnitude ((int) (rate * 2.9), (int) (rate * 0.1)) }; };
        const auto a = level (48000, 512), b = level (96000, 512), c = level (44100, 64);
        check (std::abs (b.first / a.first - 1) < 0.15f && std::abs (c.first / a.first - 1) < 0.15f, "equally loud at every sample rate");
        const float fall = Decibels::gainToDecibels (a.second / a.first); check (fall < -45 && fall > -75, "a decay of 3 s falls by 60 dB in 3 s (measured " + String (fall, 1) + " dB)");
    }
    {
        Rig r; r.plain(); useResonator (r, 0, Model::string, Exc::strike, 1); r.set (ids::osc (0, 0, penta::osc::rsFeedback), 1); r.run (48000, note (45)); const float held = peak (r.run (48000 * 4), 48000 * 3);
        Rig q; q.plain(); useResonator (q, 0, Model::string, Exc::strike, 1); q.run (48000, note (45)); const float gone = peak (q.run (48000 * 4), 48000 * 3);
        check (held > 0.05f && held < 0.6f && gone < 0.01f * held, "feedback keeps a string sounding, within limits (" + String (held, 2) + ")");
    }
    {
        const auto fed = [] (bool connected) { Rig r; r.plain(); r.set (ids::oscLevel, 0); useResonator (r, 1, Model::string, Exc::input, 2); r.set (ids::osc (0, 1, penta::osc::level), 1); r.set (ids::link (0, 0, false), connected ? 6.0f : 0.0f); r.set (ids::link (0, 0, true), 1); return peak (r.run (24000, note (57))); };
        check (fed (true) > 0.05f && fed (false) == 0.0f, "another oscillator can excite it through Feed");
        for (auto e : { Exc::pluck, Exc::mallet, Exc::noise, Exc::bow }) { Rig r; r.plain(); useResonator (r, 0, Model::plate, e); const float p = peak (r.run (24000, note (57))); check (p > 0.02f && p < 0.45f, "exciter " + String ((int) e) + " (peak " + String (p, 2) + ")"); }
    }
    {
        Rig r; r.plain(); useResonator (r, 0, Model::bell, Exc::strike, 30); r.run (24000, note (57)); const float steady = sharpest (r.run (4800)), top = peak (r.run (4800)); float worst = 0; Random rnd (6);
        for (int i = 0; i < 40; ++i) { for (int p : { penta::osc::rsDensity, penta::osc::rsDamping, penta::osc::rsMaterial, penta::osc::rsInharmonicity, penta::osc::rsPosition, penta::osc::rsSpread }) r.set (ids::osc (0, 0, p), rnd.nextFloat()); worst = jmax (worst, sharpest (r.run (1200))); }
        check (worst < 3 * steady + 0.1f * top, "changing the body while it rings: sharpest step " + String (100 * worst / top, 2) + " % of the peak");
    }
    {
        bool ok = true; float top = 0; Random rnd (8);
        for (int t = 0; t < 60; ++t)
        {
            Rig r (t % 2 ? 44100.0 : 96000.0, 256); for (auto* q : r.p.getParameters()) { const auto id = dynamic_cast<RangedAudioParameter*> (q)->getParameterID(); if (id.contains ("_rs_") || id.contains ("link")) q->setValueNotifyingHost (rnd.nextFloat()); }
            for (int o = 0; o < 3; ++o) { r.set (ids::osc (0, o, penta::osc::engine), 3); r.set (ids::osc (0, o, penta::osc::level), 1); }
            MidiBuffer m; for (int i = 0; i < 6; ++i) m.addEvent (MidiMessage::noteOn (1, 20 + rnd.nextInt (100), 1.0f), i * 200);
            const auto a = r.run (24000, m); ok = ok && finite (a); top = jmax (top, peak (a));
        }
        check (ok && top < 12, "60 random bodies with random connections stay finite and bounded (" + String (top, 1) + ")");
    }
}

void testGranularPage (const File& shots)
{
    section ("Granular page");
    ScratchFolder scratch; Rig r; std::unique_ptr<AudioProcessorEditor> e (r.p.createEditor()); e->addToDesktop (0); e->setVisible (true);
    r.set (ids::osc (0, 0, penta::osc::engine), 2); r.set (ids::osc (0, 0, penta::osc::grPosition), 0.4f); r.set (ids::osc (0, 0, penta::osc::grPosRandom), 0.2f);
    penta::EditorContext context { r.p.wavetables, r.p.undo, r.p.toGui, r.p.samples, r.p.patches, r.p.shapes, r.p.sequences, {}, {}, {}, {}, {}, {}, {} }; penta::GranularPage page (r.p.state, 0, context); e->addAndMakeVisible (page); page.setBounds (0, 0, 1464, 762);
    const auto map = [&] { return r.p.samples.get (0, 0); };
    const auto one = writeTone (scratch.dir, "Low glide.wav", 110, 2.0, 44100, true, 1.0), two = writeTone (scratch.dir, "High.wav", 440, 0.5);
    page.addFiles ({ one }, true); check (map() != nullptr && map()->zones.size() == 1, "loading a file: " + page.getStatus());
    page.addFiles ({ two }, false); check (map()->zones.size() == 2, "adding a second zone");
    page.addFiles ({ scratch.dir.getChildFile ("nothing.wav") }, false); check (map()->zones.size() == 2 && page.getStatus().contains ("nothing.wav"), "a file that is not there changes nothing: " + page.getStatus());
    page.addFiles ({ one }, true); page.slice (8); check (map()->zones.size() == 8 && map()->zones[7].root == 43, "slicing: " + page.getStatus());
    MessageManager::getInstance()->runDispatchLoopUntil (200);
    if (shots != File()) { const auto f = shots.getChildFile ("granular.png"); f.deleteFile(); FileOutputStream out (f); PNGImageFormat().writeImageToStream (page.createComponentSnapshot (page.getLocalBounds()), out); }
    r.p.undo.undo(); check (map()->zones.size() == 1, "slicing can be undone");
}

void testFmMatrix()
{
    section ("FM Matrix engine");
    using penta::FmPatch; using penta::FmLink; using penta::FmWave;
    const auto clear = [] { auto p = FmPatch::initial(); p.useAlgorithm (7); for (auto& o : p.op) { o.output = 0; o.sustain = 1; o.decay = 1; } return p; };
    const auto play = [] (const FmPatch& p, int key, int samples = 8192 + kFft, double rate = 48000) { Rig r (rate); r.plain(); r.set (ids::osc (0, 0, penta::osc::engine), 4); r.p.patches.set (0, 0, p); return r.run (samples, note (key)); };
    {
        auto p = clear(); p.op[0].output = 1; p.op[0].ratio = 2; const auto s = spectrum (play (p, 57), 8192);
        check (std::abs (1200 * std::log2 (strongestHz (s, 48000) / 440.0)) < 0.1, "one operator with ratio 2 is an octave above the note");
    }
    {
        // Phase modulation of a sine by a sine: the partials must follow the Bessel functions.
        auto p = clear(); p.op[0].output = 1; p.amount[1][0] = 0.5f; p.op[1].ratio = 3; const auto s = spectrum (play (p, 57), 8192); // a quarter of 2 cycles: index pi
        const auto at = [&] (double hz) { double sum = 0; const int k = roundToInt (hz * kFft / 48000); for (int i = k - 6; i <= k + 6; ++i) sum += square ((double) s[(size_t) i]); return std::sqrt (sum); };
        const double carrier = at (220) / 0.3042, first = at (880) / 0.2846, second = at (1540) / 0.4854; // |J0|, J1, J2 of pi
        check (std::abs (first / carrier - 1) < 0.03 && std::abs (second / carrier - 1) < 0.03, "PM partials match theory (" + String (first / carrier, 3) + ", " + String (second / carrier, 3) + ")");
    }
    for (auto type : { FmLink::am, FmLink::ring })
    {
        auto p = clear(); p.op[0].output = 1; p.op[0].ratio = 4; p.amount[1][0] = 1; p.type[1][0] = (float) (int) type; const auto s = spectrum (play (p, 57), 8192);
        const auto at = [&] (double hz) { return (double) s[(size_t) roundToInt (hz * kFft / 48000)]; };
        const bool sides = at (660) > 100 * at (770) && at (1100) > 100 * at (990); const bool middle = at (880) > 0.5 * at (660);
        check (sides && middle == (type == FmLink::am), type == FmLink::am ? "AM keeps the carrier and adds sidebands" : "ring modulation leaves only the sidebands");
    }
    for (int n : { 48, 72, 91 })
    {
        auto p = FmPatch::initial(); p.useAlgorithm (1); for (auto& o : p.op) { o.sustain = 1; o.decay = 0.01f; } p.op[1].ratio = 2; p.amount[2][1] = 0.3f; p.amount[1][0] = 0.35f;
        Rig r; r.plain(); r.set (ids::osc (0, 0, penta::osc::engine), 4); r.p.patches.set (0, 0, p); const double db = stray (r, n); check (db < -60, "three operators in a row, note " + String (n) + ": worst stray component " + String (db, 1) + " dB");
    }
    {
        // A chain from high to low must not depend on the sample rate: no hidden delays.
        auto p = clear(); p.useAlgorithm (0); p.op[1].sustain = 1; const auto a = spectrum (play (p, 57), 8192); const auto b = spectrum (play (p, 57, 16384 + kFft, 96000), 16384);
        const auto x = [&] (const std::vector<float>& s, double hz, double rate) { double t = 0; const int k = roundToInt (hz * kFft / rate); for (int i = k - 6; i <= k + 6; ++i) t += square ((double) s[(size_t) i]); return std::sqrt (t); };
        double worst = 0; const double ref = x (b, 220, 96000) / x (a, 220, 48000); for (int h = 2; h < 6; ++h) worst = jmax (worst, std::abs (x (b, 220 * h, 96000) / x (a, 220 * h, 48000) / ref - 1)); check (worst < 0.03, "the same spectrum at 48 and 96 kHz (" + String (100 * worst, 2) + " %)");
    }
    {
        // Loops between operators: the host's buffer size must not change the sound.
        auto p = clear(); p.op[0].output = 1; p.amount[1][0] = 0.4f; p.amount[0][2] = 0.5f; p.amount[2][1] = 0.4f; p.op[1].ratio = 2; const auto render = [&] (int block) { Rig r (48000, block); r.plain(); r.set (ids::osc (0, 0, penta::osc::engine), 4); r.p.patches.set (0, 0, p); return r.run (12000, note (57)); };
        const auto a = render (512); check (peak (a) > 0.05f && difference (a, render (64)) < 0.001f, "operators in a closed loop sound the same with every buffer size");
    }
    {
        auto p = clear(); p.op[0].output = 1; p.op[0].attack = 0.5f; const auto slow = play (p, 57, 48000); check (slow.getMagnitude (0, 2400) < 0.4f * slow.getMagnitude (30000, 2400), "operators have envelopes of their own");
        auto q = clear(); q.op[0].output = 1; q.op[0].release = 0.02f; Rig r; r.plain(); r.set (ids::release, 5); r.set (ids::osc (0, 0, penta::osc::engine), 4); r.p.patches.set (0, 0, q); r.run (9600, note (57, 0, 4800)); check (peak (r.run (4800)) < 0.001f, "and hear when the key is released");
    }
    {
        auto p = clear(); p.op[0].output = 1; p.op[0].wave = (float) (int) FmWave::sample; Rig r; r.plain(); r.p.samples.set (0, 0, toneMap()); r.set (ids::osc (0, 0, penta::osc::engine), 4); r.p.patches.set (0, 0, p); const auto s = spectrum (r.run (8192 + kFft, note (69)), 8192);
        check (std::abs (1200 * std::log2 (strongestHz (s, 48000) / 440.0)) < 1, "a sample can be an operator, in tune");
        p.op[0].wave = (float) (int) FmWave::wavetable; r.p.patches.set (0, 0, p); r.p.wavetables.set (0, 0, FactoryTables::get (6)); r.set (ids::osc (0, 0, penta::osc::position), 0.7f); r.run (9600); const auto t = spectrum (r.run (kFft), 0); float rich = 0; for (size_t k = 4000; k < 20000; ++k) rich = jmax (rich, t[k]);
        check (rich > 0.02f * *std::max_element (t.begin(), t.end()), "and so can a wavetable");
    }
    {
        // With every operator but one silent, preview and engine have to agree on the basic wave.
        float out[256]; auto p = clear(); p.op[0].output = 1; penta::FmMatrixEngine::preview (p, {}, 0, nullptr, nullptr, out, 256); float worst = 0; for (int i = 0; i < 256; ++i) worst = jmax (worst, std::abs (out[i] - std::sin (MathConstants<float>::twoPi * (float) i / 128.0f))); check (worst < 0.01f, "the display shows the real wave");
    }
    {
        Rig r; r.plain(); r.set (ids::osc (0, 0, penta::osc::engine), 4); auto p = clear(); p.op[0].output = 1; r.p.patches.set (0, 0, p); r.p.samples.set (0, 0, toneMap()); r.run (9600, note (45)); const float steady = sharpest (r.run (4800)), top = peak (r.run (4800)); float worst = 0;
        for (int i = 0; i < 24; ++i) { auto q = p; if (i % 4 == 1) q.amount[1][0] = 0.25f; if (i % 4 == 2) { q.amount[1][0] = 0.4f; q.type[1][0] = 3; } if (i % 4 == 3) q.op[0].wave = (float) (i / 4 % 2 ? 7 : 1); r.p.patches.set (0, 0, q); worst = jmax (worst, sharpest (r.run (2400))); }
        check (worst < 0.08f * top + 3 * steady, "changing connections, types and waves while it sounds: sharpest step " + String (100 * worst / top, 2) + " % of the peak");
    }
    {
        bool ok = true; float top = 0; Random rnd (12);
        for (int t = 0; t < 60; ++t)
        {
            Rig r (t % 2 ? 44100.0 : 96000.0, 256); r.p.samples.set (0, 1, toneMap()); FmPatch p; for (int i = 0; i < FmPatch::kNumValues; ++i) p.data()[i] = rnd.nextInt (3) ? rnd.nextFloat() * (rnd.nextInt (4) ? 1.0f : 10.0f) : 0.0f;
            for (int o = 0; o < 3; ++o) { r.set (ids::osc (0, o, penta::osc::engine), 4); r.set (ids::osc (0, o, penta::osc::level), 1); r.p.patches.set (0, o, p); r.set (ids::link (0, o, false), (float) rnd.nextInt (7)); r.set (ids::link (0, o, true), rnd.nextFloat()); r.set (ids::osc (0, o, penta::osc::fmDepth), 2 * rnd.nextFloat()); r.set (ids::osc (0, o, penta::osc::fmFeedback), 2 * rnd.nextFloat()); }
            MidiBuffer m; for (int i = 0; i < 6; ++i) m.addEvent (MidiMessage::noteOn (1, 20 + rnd.nextInt (100), 1.0f), i * 200); const auto a = r.run (12000, m); ok = ok && finite (a); top = jmax (top, peak (a));
        }
        check (ok && top < 12, "60 random patches with random connections stay finite and bounded (" + String (top, 1) + ")");
    }
    {
        Rig a, b; FmPatch p = FmPatch::initial(); p.useAlgorithm (4); p.op[3].ratio = 7.03f; p.op[5].wave = 6; a.p.patches.set (1, 2, p); MemoryBlock d; a.p.getStateInformation (d); b.p.setStateInformation (d.getData(), (int) d.getSize());
        check (b.p.patches.get (1, 2) == p && b.p.patches.get (0, 0) == FmPatch::initial(), "patches are saved with the project");
        const auto old = a.p.patches.get (0, 0); auto next = old; next.op[0].ratio = 3; a.p.undo.changePatch (a.p.patches, 0, 0, old, next); a.p.undo.undo(); const bool back = a.p.patches.get (0, 0) == old; a.p.undo.redo(); check (back && a.p.patches.get (0, 0) == next, "and can be undone and redone");
    }
}

#include "ModulationTests.h"
#include "PlayingTests.h"
#include "EffectTests.h"

void testSampleLibrary()
{
    section ("Samples: files, zones, slices and packages");
    using penta::SampleLibrary; ScratchFolder scratch; String problem;
    {
        const auto file = writeTone (scratch.dir, "e.wav", 329.63 * std::exp2 (12.0 / 1200.0), 1.0); auto z = SampleLibrary::wholeZone (SampleLibrary::load (file, problem));
        check (problem.isEmpty() && z.audio->length == 44100 && z.audio->numChannels == 2 && z.audio->levels.size() == 5, "loads a stereo file");
        check (SampleLibrary::load (file, problem) == z.audio, "the same file is kept in memory once");
        const bool detected = SampleLibrary::detectRoot (z); check (detected && z.root == 64 && std::abs (z.tune + 12.0f) < 3.0f, "finds the root note E4 and corrects its tuning by " + String (z.tune, 1) + " cents");
        const auto pieces = SampleLibrary::slicedEvenly (z, 8, 36); bool joined = pieces.size() == 8 && pieces.front().start == z.start && pieces.back().end == z.end;
        for (size_t i = 1; i < pieces.size(); ++i) joined = joined && pieces[i].start == pieces[i - 1].end && pieces[i].low == 36 + (int) i && pieces[i].root == pieces[i].low;
        check (joined, "eight slices follow each other without gaps on neighbouring keys");
        auto a = z, b = z, c = z; a.root = 72; b.root = 48; c.root = 60; const auto spread = SampleLibrary::autoMapped ({ a, b, c });
        check (spread[0].root == 48 && spread[0].low == 0 && spread[0].high == 54 && spread[1].low == 55 && spread[1].high == 66 && spread[2].low == 67 && spread[2].high == 127, "auto map covers the keyboard once");
        const auto junk = scratch.dir.getChildFile ("junk.wav"); junk.replaceWithText ("no sound here at all"); const auto refused = SampleLibrary::load (junk, problem); check (refused == nullptr && problem.isNotEmpty(), "a damaged file gives a message: " + problem);
    }
    {
        AudioBuffer<float> hits (1, 44100); hits.clear(); Random rnd (3); for (int h = 0; h < 4; ++h) for (int i = 0; i < 4000; ++i) hits.setSample (0, 1000 + h * 10000 + i, (rnd.nextFloat() - 0.5f) * std::exp (-(float) i / 900.0f));
        const auto f = scratch.dir.getChildFile ("hits.wav"); { std::unique_ptr<OutputStream> out = f.createOutputStream(); auto w = WavAudioFormat().createWriterFor (out, AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (1).withBitsPerSample (24)); w->writeFromAudioSampleBuffer (hits, 0, 44100); }
        const auto cut = SampleLibrary::slicedAtHits (SampleLibrary::wholeZone (SampleLibrary::load (f, problem)), 36); bool close = cut.size() == 5; // silence before the first hit is a piece too
        for (size_t i = 1; i < cut.size() && close; ++i) close = std::abs (cut[i].start - (1000 + ((int) i - 1) * 10000)) < 300;
        check (close, "slicing at hits finds all four (" + String ((int) cut.size() - 1) + ")");
    }
    {
        const auto file = writeTone (scratch.dir, "lost and found.wav", 200.0, 0.5); const auto name = file.getFileName(); MemoryBlock d;
        { Rig a; auto z = SampleLibrary::wholeZone (SampleLibrary::load (file, problem)); z.root = 50; z.start = 1000; a.p.samples.set (1, 2, std::make_shared<const penta::SampleMap> (std::vector<penta::SampleZone> { z })); a.p.getStateInformation (d); }
        { Rig b; b.p.setStateInformation (d.getData(), (int) d.getSize()); const auto m = b.p.samples.get (1, 2); check (m != nullptr && m->zones[0].root == 50 && m->zones[0].start == 1000 && ! m->zones[0].audio->missing() && b.p.takeLoadProblems().isEmpty(), "a project finds its samples again"); }
        const auto elsewhere = scratch.dir.getChildFile ("elsewhere"); elsewhere.createDirectory(); file.moveFileTo (elsewhere.getChildFile (name));
        Rig c; c.p.setStateInformation (d.getData(), (int) d.getSize()); const auto told = c.p.takeLoadProblems(); auto m = c.p.samples.get (1, 2);
        check (told.size() == 1 && told[0].contains (name) && m != nullptr && m->zones[0].audio->missing(), "a missing sample is reported by name");
        MemoryBlock again; c.p.getStateInformation (again); Rig e; e.p.setStateInformation (again.getData(), (int) again.getSize()); m = e.p.samples.get (1, 2);
        check (m != nullptr && m->zones[0].audio->name == name && m->zones[0].start == 1000, "saving again does not forget it");
        int found = 0; const auto fixed = m != nullptr ? SampleLibrary::relocated (*m, elsewhere, found) : nullptr; check (found == 1 && ! fixed->zones[0].audio->missing() && fixed->zones[0].start == 1000, "LOCATE brings it back with its settings");
        const auto pack = scratch.dir.getChildFile ("pentaforge test package.pentasamples"); StringArray problems; const auto error = fixed != nullptr ? SampleLibrary::writePackage (*fixed, pack) : String ("nothing to pack");
        const auto unpacked = SampleLibrary::readPackage (pack, problems); const auto copied = SampleLibrary::folder().getChildFile (pack.getFileNameWithoutExtension());
        check (error.isEmpty() && problems.isEmpty() && unpacked != nullptr && unpacked->zones[0].start == 1000 && unpacked->zones[0].audio->fingerprint == fixed->zones[0].audio->fingerprint && File (unpacked->zones[0].audio->path).isAChildOf (copied), "a package carries zones and samples to another place");
        copied.deleteRecursively();
        problems.clear(); check (SampleLibrary::readPackage (elsewhere.getChildFile (name), problems) == nullptr && ! problems.isEmpty(), "something that is not a package is refused");
    }
    {
        Rig r; const auto one = toneMap(), two = toneMap (330.0); r.p.undo.changeSamples (r.p.samples, 0, 0, one); r.p.undo.changeSamples (r.p.samples, 0, 0, two); r.p.undo.undo(); const bool back = r.p.samples.get (0, 0) == one; r.p.undo.undo();
        check (back && r.p.samples.get (0, 0) == nullptr, "sample changes can be undone, back to an empty slot");
    }
}

void testStability()
{
    section ("Stability with random settings at every sample rate");
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        Rig r (rate, 128); Random rnd (3); bool ok = true; float top = 0;
        MidiBuffer m; for (int i = 0; i < 16; ++i) m.addEvent (MidiMessage::noteOn (1, 30 + i * 5, 1.0f), 0);
        r.run (128, m);
        for (int i = 0; i < 3000; ++i)
        {
            for (auto* p : r.p.getParameters())
                if (p != r.p.getBypassParameter() && rnd.nextInt (4) == 0)
                    p->setValueNotifyingHost (rnd.nextInt (3) == 0 ? (float) rnd.nextInt (2) : rnd.nextFloat());
            if (i % 8 == 0) { MidiBuffer k; k.addEvent (MidiMessage::noteOn (1, rnd.nextInt (128), 1.0f), rnd.nextInt (128)); r.run (128, k); }
            const auto a = r.run (128); ok = ok && finite (a); top = jmax (top, peak (a));
        }
        check (ok && top < 200, String (rate, 0) + " Hz: finite, loudest sample " + String (top, 1));
    }
}

void testRealtime()
{
    section ("Audio thread");
    if (! AllocationGuard::supported()) { std::cout << "  skip  allocation counting needs glibc" << std::endl; return; }
    Rig r; AudioBuffer<float> b (2, 512); int hits = 0; Random rnd (5);
    for (int i = 0; i < 400; ++i)
    {
        MidiBuffer m;
        m.addEvent (MidiMessage::noteOn (1, 30 + rnd.nextInt (60), 0.8f), 3); m.addEvent (MidiMessage::noteOff (1, 30 + rnd.nextInt (60)), 200);
        m.addEvent (MidiMessage::controllerEvent (1, 64, rnd.nextInt (128)), 300); m.addEvent (MidiMessage::pitchWheel (1, rnd.nextInt (16384)), 301);
        r.p.screenKeys.push ({ 60 + i % 12, i % 2 ? 0.0f : 0.7f });
        r.set (ids::mode, (float) (i / 50 % 2)); r.set (ids::osc (0, 1, penta::osc::level), 0.5f); r.set (ids::link (0, 0, false), (float) (i / 20 % 7));
        r.set (ids::osc (0, 0, penta::osc::shaper), (float) (i / 30 % 4)); r.set (ids::osc (0, 0, penta::osc::unison), (float) (1 + i % 8)); r.set (ids::mod (0, 0, penta::slot::source), (float) (i % 9)); r.set (ids::mod (0, 0, penta::slot::destination), (float) (i % 141)); r.set (ids::mod (0, 0, penta::slot::amount), 0.5f);
        r.set (ids::oscWave, (float) (i % 4)); r.set (ids::filterMode, (float) (i / 4 % 14)); r.set (ids::filter (0, 1 + i % 2, penta::flt::mode), (float) (i / 3 % 14)); r.set (ids::filterRouting (0), (float) (i / 7 % 4));
        r.set (ids::fx (i % 3, i % 5, penta::fxp::type), (float) (i * 5 % 24)); r.set (ids::arp (0, penta::arp::on), (float) (i / 40 % 2)); r.set (ids::seq (0, penta::seq::mode), (float) (i / 60 % 3)); r.set (ids::global (penta::global::mpe), (float) (i / 90 % 4));
        r.set (ids::mod (0, 8 + i % 32, penta::slot::source), (float) (i % 20)); r.set (ids::mod (0, 8 + i % 32, penta::slot::destination), (float) (i * 7 % 166)); r.set (ids::mod (0, 8 + i % 32, penta::slot::amount), 0.2f); r.set (ids::env (0, i % 6, penta::env::type), (float) (i / 11 % 2)); r.set (ids::lfo (0, i % 6, penta::lfo::shape), (float) (i % 9));
        AllocationGuard guard; r.p.processBlock (b, m); hits += guard.count();
    }
    check (hits == 0, "processBlock made " + String (hits) + " heap calls in 400 busy blocks");
}

void testParameters()
{
    section ("Every parameter changes the sound");
    Rig listing; StringArray dead; int count = 0; float weakest = 10; String weakestID;
    for (auto* base : listing.p.getParameters())
    {
        const auto id = dynamic_cast<RangedAudioParameter*> (base)->getParameterID();
        const auto family = id.substring (2), kind = family.substring (0, 3);
        const bool rack = id.contains ("_fx"), playing = id.contains ("_arp_") || id.contains ("_seq_") || id.contains ("_clock_");
        if (id.startsWith ("g_mpe") || rack || playing) // what is played, and effects
        {
            const int l = id.startsWith ("b") ? 1 : 0, slot = rack ? id.fromFirstOccurrenceOf ("_fx", false, false).getIntValue() - 1 : 0, chain = id.startsWith ("m_") ? 2 : l;
            const auto small = [&] (bool changed)
            {
                Rig r; r.set (ids::mode, 1); r.set (ids::osc (1 - l, 0, penta::osc::level), 0); r.set (ids::osc (l, 0, penta::osc::octave), 1);
                if (rack) { r.set (ids::fx (chain, slot, penta::fxp::type), 14); r.set (ids::fx (chain, slot, penta::fxp::mix), 0.6f); r.set (ids::fx (chain, slot, penta::fxp::c1 + 5), 0.7f); /* loud enough to compare */ }
                if (id.contains ("_arp_")) r.set (ids::arp (l, penta::arp::on), 1);
                if (playing) { r.set (ids::arp (l, penta::arp::rate), 10); r.set (ids::seq (l, penta::seq::rate), 10); r.set (ids::seq (l, penta::seq::length), 3); }
                if (id.contains ("_seq_") || id.contains ("_clock_")) { r.set (ids::seq (l, penta::seq::mode), 2); auto q = penta::SeqPattern::empty(); for (int i = 0; i < 32; ++i) { q.step[i].on = 1; q.step[i].note = (float) (i % 7 * 2); } r.p.sequences.set (l, q); }
                if (id.contains ("tempo")) r.set (ids::clock (l, penta::clk::source), 1);
                if (id == "g_mpe_upper") r.set (ids::global (penta::global::mpe), 2);
                else if (id.startsWith ("g_mpe_") && id != "g_mpe_mode") r.set (ids::global (penta::global::mpe), 1);
                if (id.endsWith ("_clock_source")) r.set (ids::clock (l, penta::clk::tempo), 170); // the host plays at 120
                if (id == "g_mpe_lower") r.set (id, 3);
                if (id == "g_mpe_upper") r.set (id, 14);
                if (changed) { auto* q = r.p.state.getParameter (id); q->setValueNotifyingHost (id == "g_mpe_mode" || id.endsWith ("_arp_mode") ? q->convertTo0to1 (1) : id.endsWith ("_arp_length") ? q->convertTo0to1 (6) : q->getValue() > 0.5f ? 0.1f : 0.9f); }
                MidiBuffer m; const int channel = id == "g_mpe_lower" ? 8 : id.startsWith ("g_mpe") ? 3 : 1; m.addEvent (MidiMessage::pitchWheel (channel, 9000), 0); m.addEvent (MidiMessage::pitchWheel (id == "g_mpe_upper" ? 16 : channel == 1 ? 1 : 1, 10500), 0);
                for (int k : { 45, 52, 57 }) { m.addEvent (MidiMessage::noteOn (channel, k, k == 52 ? 0.5f : 0.9f), 100); m.addEvent (MidiMessage::noteOff (channel, k), 20000); }
                return r.run (30000, m);
            };
            const float d = difference (small (false), small (true)); ++count;
            if (d < 0.005f) dead.add (id + " (" + String (d, 4) + ")");
            if (d < weakest) { weakest = d; weakestID = id; }
            continue;
        }
        if (kind == "flt" || kind == "env" || kind == "lfo" || kind == "mod") // small patches, each family with one reference
        {
            const int l = id.startsWith ("a") ? 0 : 1, number = family.substring (3).getIntValue() - 1;
            const auto small = [&] (bool changed)
            {
                Rig r; r.set (ids::mode, 1); r.set (ids::osc (1 - l, 0, penta::osc::level), 0); r.set (ids::filter (l, 0, penta::flt::cutoff), 9000);
                const int slot = kind == "mod" ? number : 0;
                const auto connect = [&] (int source, int destination) { r.set (ids::mod (l, slot, penta::slot::source), (float) source); r.set (ids::mod (l, slot, penta::slot::destination), (float) destination); r.set (ids::mod (l, slot, penta::slot::amount), 0.3f); };
                connect (penta::mod::envelope2, 1);
                r.set (ids::env (l, 1, penta::env::sustain), 0.4f); r.set (ids::env (l, 1, penta::env::decay), 0.05f);
                if (kind == "env") { connect (penta::mod::kEnvelopeSource[number], 1); r.set (ids::env (l, number, penta::env::sustain), 0.4f); r.set (ids::env (l, number, penta::env::decay), 0.05f); }
                if (kind == "lfo") { connect (penta::mod::kLfoSource[number], 1); r.set (ids::lfo (l, number, penta::lfo::rate), 21); }
                if (kind == "flt")
                {
                    const int f = jmax (0, number); // the routing has no number
                    connect (penta::mod::envelope2, penta::mod::destinationNames().indexOf ("Filter " + String (f + 1) + " cutoff"));
                    if (f > 0) r.set (ids::filter (l, 0, penta::flt::mode), 13);
                    r.set (ids::filter (l, f, penta::flt::mode), 10); r.set (ids::filter (l, f, penta::flt::cutoff), 900); r.set (ids::filter (l, f, penta::flt::envAmount), 0.2f);
                    if (number < 0) { r.set (ids::filter (l, 1, penta::flt::mode), 2); r.set (ids::filter (l, 1, penta::flt::cutoff), 1500); }
                }
                if (changed) { auto* q = r.p.state.getParameter (id); q->setValueNotifyingHost (q->getValue() > 0.5f ? 0.1f : 0.9f); }
                return r.run (9000, note (45, 700, 6000, 0.5f));
            };
            static std::map<String, AudioBuffer<float>> references;
            const auto key = String (l) + kind + String (number);
            if (references.count (key) == 0) references[key] = small (false);
            const float d = difference (references[key], small (true)); ++count;
            if (d < 0.005f) dead.add (id + " (" + String (d, 4) + ")");
            if (d < weakest) { weakest = d; weakestID = id; }
            continue;
        }
        const auto render = [&] (bool changed)
        {
            Rig r; r.set (ids::mode, 1); r.set (ids::layer (1, penta::layer::detune), 7);
            for (int l = 0; l < 2; ++l) // a patch in which every module is in use
            {
                for (int o = 0; o < 3; ++o)
                {
                    const auto s = [&] (int p, float v) { r.set (ids::osc (l, o, p), v); };
                    s (penta::osc::wave, 3); s (penta::osc::level, 0.4f); s (penta::osc::unison, 3); s (penta::osc::shaper, 2); s (penta::osc::semi, (float) (o * 4));
                    s (penta::osc::sub, 0.2f); s (penta::osc::noise, 0.1f); s (penta::osc::drift, 0.4f);
                    r.set (ids::link (l, o, false), (float) (1 + o));
                }
                for (int s = 0; s < 8; ++s)
                {
                    r.set (ids::mod (l, s, penta::slot::source), (float) (s % 2 + 1)); r.set (ids::mod (l, s, penta::slot::destination), (float) (s + 2)); r.set (ids::mod (l, s, penta::slot::amount), 0.3f);
                }
                r.set (ids::filter (l, 0, penta::flt::cutoff), 2000); r.set (ids::env (l, 1, penta::env::sustain), 0.5f);
            }
            if (id.contains ("_wt_")) // these belong to the other engine
            {
                const auto slot = id.upToFirstOccurrenceOf ("_wt_", true, false).dropLastCharacters (4) + "_";
                r.set (slot + "engine", 1); r.set (slot + "wt_warp", 1); r.set (slot + "wt_position", 0.45f);
                r.p.wavetables.set (slot.startsWith ("a") ? 0 : 1, slot[5] - '1', tools::withFrameCount (*FactoryTables::get (0), 4));
            }
            if (id.contains ("_fm_"))
            {
                const auto slot = id.upToFirstOccurrenceOf ("_fm_", true, false).dropLastCharacters (4) + "_"; auto p = penta::FmPatch::initial(); p.useAlgorithm (2); // all six in use
                for (auto& o : p.op) { o.output = 0.4f; o.decay = 0.2f; o.sustain = 0.3f; o.ratio = 1.5f; } r.set (slot + "engine", 4); r.p.patches.set (slot.startsWith ("a") ? 0 : 1, slot[5] - '1', p); r.set (ids::filter (id.startsWith ("a") ? 0 : 1, 0, penta::flt::cutoff), 12000);
            }
            if (id.contains ("_rs_")) r.set (id.upToFirstOccurrenceOf ("_rs_", true, false).dropLastCharacters (4) + "_engine", 3), r.set (id.upToFirstOccurrenceOf ("_rs_", true, false) + "decay", 0.3f), r.set (id.upToFirstOccurrenceOf ("_rs_", true, false) + "hardness", 0.95f), r.set (id.upToFirstOccurrenceOf ("_rs_", true, false) + "model", 2), r.set (ids::filter (id.startsWith ("a") ? 0 : 1, 0, penta::flt::cutoff), 12000);
            if (id.contains ("_gr_"))
            {
                static const auto tone = glideMap();
                const auto slot = id.upToFirstOccurrenceOf ("_gr_", true, false).dropLastCharacters (4) + "_";
                r.set (slot + "engine", 2); r.set (slot + "gr_position", 0.3f); r.set (slot + "gr_pos_random", 0.3f);
                r.p.samples.set (slot.startsWith ("a") ? 0 : 1, slot[5] - '1', tone);
            }
            if (changed)
            {
                auto* q = r.p.state.getParameter (id);
                const float to = id.endsWith ("key_low") || id.endsWith ("vel_low") ? 0.6f : id.endsWith ("key_high") || id.endsWith ("vel_high") ? 0.4f : q->getValue() > 0.5f ? 0.1f : 0.9f;
                q->setValueNotifyingHost (to);
            }
            MidiBuffer m; m.addEvent (MidiMessage::pitchWheel (1, 12000), 0);
            for (int i = 0; i < 16; ++i) m.addEvent (MidiMessage::noteOn (1, 40 + i * 3, 0.5f), 10 + i * 50);
            for (int i = 0; i < 16; ++i) m.addEvent (MidiMessage::noteOff (1, 40 + i * 3), 12000);
            return r.run (18000, m);
        };
        const float d = difference (render (false), render (true)); ++count;
        if (d < 0.005f) dead.add (id);
        if (d < weakest) { weakest = d; weakestID = id; }
    }
    check (dead.isEmpty(), String (count) + " parameters tested, smallest change " + String (weakest, 3) + " (" + weakestID + ") " + dead.joinIntoString (", "));
}

void testState()
{
    section ("Saving and restoring");
    Rig a, b; Random rnd (11);
    for (auto* p : a.p.getParameters()) if (p != a.p.getBypassParameter()) p->setValueNotifyingHost (rnd.nextFloat());
    a.p.editorScale = 0.75f;
    MemoryBlock data; a.p.getStateInformation (data); b.p.setStateInformation (data.getData(), (int) data.getSize());
    float worst = 0;
    for (int i = 0; i < a.p.getParameters().size(); ++i) worst = jmax (worst, std::abs (a.p.getParameters()[i]->getValue() - b.p.getParameters()[i]->getValue()));
    check (worst < 1e-4f && b.p.editorScale == 0.75f, "all parameters and the window size survive a project reload");
    const char junk[] = "not a preset"; b.p.setStateInformation (junk, sizeof (junk));
    float after = 0;
    for (int i = 0; i < a.p.getParameters().size(); ++i) after = jmax (after, std::abs (a.p.getParameters()[i]->getValue() - b.p.getParameters()[i]->getValue()));
    check (after < 1e-4f, "damaged data is ignored");

    Rig u; auto* cut = u.p.state.getParameter (ids::cutoff); const float before = cut->getValue();
    { ParameterAttachment att (*cut, [] (float) {}); att.setValueAsCompleteGesture (300.0f); }
    const float changed = cut->getValue();
    u.p.undo.undo(); const float undone = cut->getValue();
    u.p.undo.redo(); const float redone = cut->getValue();
    u.p.undo.undo(); u.set (ids::cutoff, 999); // automation, not an edit
    check (! u.p.undo.canUndo(), "host automation stays out of the undo history");
    check (changed != before && std::abs (undone - before) < 1e-4f && std::abs (redone - changed) < 1e-4f, "undo and redo");

    Rig y; y.run (4800, note (60)); y.set (ids::bypass, 1); y.run (9600);
    const float quiet = peak (y.run (4800)); y.set (ids::bypass, 0);
    check (quiet == 0.0f && peak (y.run (4800, note (60))) > 0.02f, "bypass is silent, and sound returns afterwards");
}

void collect (Component& c, StringArray& found)
{
    if (c.getComponentID().isNotEmpty()) found.add (c.getComponentID());
    for (auto* k : c.getChildren()) collect (*k, found);
}

void testEditor (const File& shots)
{
    section ("Interface");
    Rig r; r.p.editorScale = 1.0f;
    std::unique_ptr<AudioProcessorEditor> base (r.p.createEditor());
    auto* e = dynamic_cast<PentaforgeEditor*> (base.get());
    StringArray found; collect (*e, found);
    StringArray missing;
    for (auto* p : r.p.getParameters()) { const auto id = dynamic_cast<RangedAudioParameter*> (p)->getParameterID(); if (! found.contains (id)) missing.add (id); }
    check (missing.isEmpty(), "every parameter has a control " + missing.joinIntoString (", "));

    e->addToDesktop (0); e->setVisible (true);
    MidiBuffer m; for (int n : { 48, 60, 64, 67 }) m.addEvent (MidiMessage::noteOn (1, n, 0.9f), 0);
    r.run (48000, m);
    MessageManager::getInstance()->runDispatchLoopUntil (300);
    for (float s : { 0.5f, 1.0f, 1.5f })
    {
        e->setScale (s);
        check (e->getWidth() == roundToInt (1500 * s) && e->getHeight() == roundToInt (1000 * s), "scale " + String (roundToInt (s * 100)) + " %");
    }
    e->setScale (1.0f);
    { auto p = penta::FmPatch::initial(); p.useAlgorithm (4); p.op[1].ratio = 2; p.op[4].ratio = 3.5f; p.op[5].wave = 6; p.type[5][4] = 2; r.p.patches.set (0, 0, p); r.p.patches.set (1, 0, p); }
    r.set (ids::mode, 1); r.set (ids::osc (1, 0, penta::osc::engine), 4); r.set (ids::osc (0, 1, penta::osc::level), 0.6f); r.set (ids::osc (0, 1, penta::osc::wave), 0); r.set (ids::osc (0, 1, penta::osc::octave), 1);
    r.set (ids::osc (0, 2, penta::osc::level), 0.4f); r.set (ids::osc (0, 2, penta::osc::wave), 3); r.set (ids::osc (0, 2, penta::osc::unison), 5); r.set (ids::osc (0, 0, penta::osc::shaper), 1);
    r.set (ids::link (0, 0, false), 2); r.set (ids::link (0, 2, false), 5); r.set (ids::mod (0, 0, penta::slot::source), 1); r.set (ids::mod (0, 0, penta::slot::destination), 2); r.set (ids::mod (0, 0, penta::slot::amount), 0.45f);
    r.set (ids::mod (0, 1, penta::slot::source), 2); r.set (ids::mod (0, 1, penta::slot::destination), 1); r.set (ids::mod (0, 1, penta::slot::amount), -0.1f);
    r.set (ids::filter (0, 0, penta::flt::envAmount), 0.3f); r.set (ids::filter (0, 1, penta::flt::mode), 8); r.set (ids::filter (0, 1, penta::flt::cutoff), 1400); r.set (ids::filter (0, 1, penta::flt::resonance), 0.6f);
    r.set (ids::filterRouting (0), 1); r.set (ids::env (0, 0, penta::env::type), 1); r.set (ids::env (0, 0, penta::env::loop), 1); r.set (ids::lfo (0, 0, penta::lfo::shape), 8);
    { auto s = r.p.shapes.get (0); for (int i = 0; i < 64; ++i) s.lfo[0][i] = i < 16 ? (float) i / 16.0f : i < 40 ? 0.5f : -0.6f; r.p.shapes.set (0, s); }
    r.set (ids::seq (0, penta::seq::mode), 2); { auto q = penta::SeqPattern::empty(); Random dice (4); q.randomise (dice, 0.5f, 0.3f); r.p.sequences.set (0, q); }
    for (int f = 0; f < 4; ++f) { static constexpr int types[] { 15, 11, 8, 3 }; r.set (ids::fx (0, f, penta::fxp::type), (float) types[f]); } r.set (ids::fx (2, 0, penta::fxp::type), 22);
    useResonator (r, 1, penta::ResonatorModel::bell, penta::Exciter::mallet); useSample (r, 2, toneMap(), 0); useTable (r, 0, 9, 0.35f); r.set (ids::osc (0, 0, penta::osc::warpMode), 1);
    MessageManager::getInstance()->runDispatchLoopUntil (300);
    const auto enabled = [&] (const String& id) { std::function<bool (Component&)> find = [&] (Component& c) { if (c.getComponentID() == id && c.isShowing()) return c.isEnabled(); for (auto* k : c.getChildren()) if (find (*k)) return true; return false; }; return find (*e); };
    check (enabled (ids::link (0, 0, true)) && ! enabled (ids::link (0, 1, true)), "amounts are active only for connections in use");
    if (shots != File())
        for (int i = 0; i < e->getNumPages(); ++i)
        {
            e->showLayer (0); e->showPage (i); MessageManager::getInstance()->runDispatchLoopUntil (120);
            const auto f = shots.getChildFile ("page" + String (i + 1) + ".png"); f.deleteFile();
            FileOutputStream out (f); PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), out);
            if (i == 0)
            {
                e->showLayer (1); MessageManager::getInstance()->runDispatchLoopUntil (120);
                const auto b = shots.getChildFile ("layerB.png"); b.deleteFile(); FileOutputStream o (b); PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), o);
            }
        }
}

void testSpeed()
{
    section ("Performance (one core, 48 kHz, 256-sample buffer, 16 notes)");
    struct Case { const char* name; int oscs, unison, link; bool shaper; double limit; };
    for (const auto& c : { Case { "one oscillator", 1, 1, 0, false, 10 }, Case { "three oscillators", 3, 1, 0, false, 15 }, Case { "three oscillators, unison 8", 3, 8, 0, false, 50 },
                           Case { "PM routing", 3, 1, 2, false, 50 }, Case { "cross modulation", 3, 1, 5, false, 70 }, Case { "unison 8, PM, shapers (budget limits)", 3, 8, 2, true, 60 },
                           Case { "unison 8, cross, shapers (worst case)", 3, 8, 5, true, 95 }, Case { "wavetable, three oscillators", -3, 1, 0, false, 30 }, Case { "wavetable, unison 8, PM, shapers", -3, 8, 2, true, 85 }, Case { "granular, three dense clouds", -9, 1, 0, false, 60 }, Case { "resonator, three full bodies", -12, 1, 0, false, 60 }, Case { "FM Matrix, one with six operators", -21, 1, 0, false, 40 }, Case { "FM Matrix, three with six operators", -23, 1, 0, false, 80 }, Case { "FM Matrix, three with loops between operators", -24, 1, 0, false, 110 }, Case { "three ladder filters", -31, 1, 0, false, 80 }, Case { "40 slots, three linear filters", -41, 1, 0, false, 40 }, Case { "ten effects at once", -51, 1, 0, false, 60 } })
    {
        Rig r (48000, 256); MidiBuffer m; r.set (ids::sustain, 1);
        for (int i = 0; i < 16; ++i) m.addEvent (MidiMessage::noteOn (1, 36 + i * 3, 1.0f), 0);
        for (int o = 0; o < 3; ++o)
        {
            r.set (ids::osc (0, o, penta::osc::level), o < (c.oscs == -21 || c.oscs < -30 ? 1 : jmin (3, std::abs (c.oscs))) ? 0.7f : 0.0f); r.set (ids::osc (0, o, penta::osc::wave), 3); r.set (ids::osc (0, o, penta::osc::unison), (float) c.unison);
            if (c.oscs == -3) useTable (r, o, 10, 0.4f);
            if (c.oscs < -20 && c.oscs > -30) { auto p = penta::FmPatch::initial(); p.useAlgorithm (2); if (c.oscs == -24) p.amount[0][5] = 0.2f; r.set (ids::osc (0, o, penta::osc::engine), 4); r.p.patches.set (0, o, p); }
            if (c.oscs == -12) { useResonator (r, o, penta::ResonatorModel::plate, penta::Exciter::bow); r.set (ids::osc (0, o, penta::osc::rsDensity), 1); }
            if (c.oscs == -9) { static const auto tone = toneMap(); useSample (r, o, tone, 0); r.set (ids::osc (0, o, penta::osc::grDensity), 100); r.set (ids::osc (0, o, penta::osc::grSize), 0.3f); }
            r.set (ids::osc (0, o, penta::osc::shaper), c.shaper ? 2.0f : 0.0f); r.set (ids::link (0, o, false), (float) c.link);
        }
        if (c.oscs < -30) for (int f = 0; f < 3; ++f) { r.set (ids::filter (0, f, penta::flt::mode), c.oscs == -31 ? 9 : 1); r.set (ids::filter (0, f, penta::flt::resonance), 0.5f); }
        if (c.oscs == -41)
            for (int s = 0; s < 40; ++s)
            {
                r.set (ids::mod (0, s, penta::slot::source), (float) (1 + s % 19)); r.set (ids::mod (0, s, penta::slot::destination), (float) (s % 2 ? 2 : 9 + s)); r.set (ids::mod (0, s, penta::slot::amount), 0.1f);
                r.set (ids::mod (0, s, penta::slot::curve), 0.3f); r.set (ids::mod (0, s, penta::slot::lag), 0.1f);
            }
        if (c.oscs == -51) for (int f = 0; f < 5; ++f) { static constexpr int own[] { 14, 11, 10, 6, 5 }, all[] { 19, 23, 22, 3, 8 }; r.set (ids::fx (0, f, penta::fxp::type), (float) own[f]); r.set (ids::fx (2, f, penta::fxp::type), (float) all[f]); r.set (ids::filter (0, f % 3, penta::flt::mode), 13); }
        r.run (4800, m);
        double load = 1.0e9; // the best of three seconds: other programs on the machine only ever add time
        for (int second = 0; second < 3; ++second) { const auto t0 = Time::getMillisecondCounterHiRes(); r.run (48000); load = jmin (load, (Time::getMillisecondCounterHiRes() - t0) / 10.0); }
        check (load < c.limit, String (c.name) + ": " + String (load, 1) + " % of real time");
    }
}
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "exchange") { testTableExchange (25, 1); return failures; } // for memory checkers
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "pages") { const File f (File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : ".")); testEditor (f); testGranularPage (f); return failures; } // quick pictures
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "playing") { testArpeggiator(); testSequencer(); testMpe(); return failures; }
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "levels") { printPresetLevels(); return 0; }
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "effects") { testEffects(); return failures; }
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "presets") { testFactorySamples(); testPresets(); testRandomizer(); return failures; }
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "modulation") { testModulation(); testFilters(); testModulators(); testStructure(); testSpeed(); return failures; }
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "speed") { testSpeed(); return failures; }
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "state") { testState(); return failures; }
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "parameters") { testParameters(); return failures; }
    if (SystemStats::getEnvironmentVariable ("PENTAFORGE_ONLY", {}) == "fm") { testModulation(); testFmMatrix(); testSpeed(); return failures; }
    testTuning(); testAliasing(); testNonlinearAliasing(); testBlockSizes(); testBlockSizesRich(); testNotes(); testLayers(); testModulation(); testClicks(); testStructure(); testPhase1(); testPhase2(); testWavetableSound(); testTableExchange(); testWavetableTools(); testWavetablePage(); testWavetableState(); testGranularSound(); testSampleLibrary(); testResonator(); testFmMatrix(); testFilters(); testModulators(); testArpeggiator(); testSequencer(); testMpe(); testEffects(); testFactorySamples(); testPresets(); testRandomizer(); testGranularPage (argc > 1 ? File::getCurrentWorkingDirectory().getChildFile (argv[1]) : File()); testStability(); testRealtime();
    testParameters(); testState(); testEditor (argc > 1 ? File::getCurrentWorkingDirectory().getChildFile (argv[1]) : File()); testSpeed();
    std::cout << "\n" << checks - failures << " of " << checks << " checks passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
