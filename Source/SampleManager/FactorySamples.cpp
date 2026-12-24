#include "FactorySamples.h"
#include "../Utilities/Decimator.h"
#include <cmath>

namespace penta
{
using namespace juce;
namespace
{
constexpr double kRate = 44100.0, kRoot = 261.6255653; // C4
constexpr int kLength = 4 * 44100;                      // four seconds, whose end flows into the start
constexpr double kTau = 6.283185307179586;

struct Sound
{
    std::vector<double> side[2] { std::vector<double> (kLength, 0.0), std::vector<double> (kLength, 0.0) };
    Random random;
    explicit Sound (int seed) : random (seed) {}

    /** The nearest frequency that fits a whole number of times, so that the loop is seamless. */
    static double fitting (double hz) { const double cycles = kLength / kRate; return std::round (hz * cycles) / cycles; }

    /** A steady partial whose level swells `turns` times around the loop. */
    void partial (double hz, double level, double pan, double swell = 0.0, int turns = 1, double offset = 0.0)
    {
        hz = fitting (hz);
        if (hz > 18000.0 || hz < 20.0) return;
        const double phase = kTau * random.nextDouble(), gain[2] { level * std::cos (pan * kTau * 0.25), level * std::sin (pan * kTau * 0.25) };
        for (int i = 0; i < kLength; ++i)
        {
            const double x = std::sin (kTau * hz * i / kRate + phase) * (1.0 - swell * (0.5 + 0.5 * std::cos (kTau * (static_cast<double> (turns) * i / kLength + offset))));
            side[0][static_cast<size_t> (i)] += gain[0] * x;
            side[1][static_cast<size_t> (i)] += gain[1] * x;
        }
    }
    /** A struck tone that decays, wrapping around the end. */
    void strike (double at, double hz, double level, double pan, double seconds, double brightness = 0.0)
    {
        if (hz > 16000.0) return;
        const double gain[2] { level * std::cos (pan * kTau * 0.25), level * std::sin (pan * kTau * 0.25) };
        const int first = static_cast<int> (at * kRate), n = jmin (kLength, static_cast<int> (seconds * 5.0 * kRate));
        for (int i = 0; i < n; ++i)
        {
            const double t = i / kRate, w = std::exp (-t / seconds) * jmin (1.0, i / 60.0);
            const double x = w * (std::sin (kTau * hz * t) + brightness * std::exp (-t * 6.0 / seconds) * std::sin (kTau * hz * 2.76 * t));
            const auto k = static_cast<size_t> ((first + i) % kLength);
            side[0][k] += gain[0] * x;
            side[1][k] += gain[1] * x;
        }
    }
    /** Noise through a resonance that moves between two frequencies and back. */
    void breath (double low, double high, double width, double level, int turns)
    {
        for (auto& s : side)
        {
            double y1 = 0.0, y2 = 0.0;
            const int before = 8000; // lets the resonance settle, so that the ends meet in the same state
            std::vector<double> noise (static_cast<size_t> (kLength));
            for (auto& x : noise) x = random.nextDouble() * 2.0 - 1.0;
            for (int i = -before; i < kLength; ++i)
            {
                const auto k = static_cast<size_t> ((i + kLength) % kLength);
                const double hz = low * std::pow (high / low, 0.5 - 0.5 * std::cos (kTau * turns * i / kLength));
                const double r = std::exp (-kTau * 0.5 * width * hz / kRate);
                const double y = noise[k] * (1.0 - r) + 2.0 * r * std::cos (kTau * hz / kRate) * y1 - r * r * y2;
                y2 = y1;
                y1 = y;
                if (i >= 0) s[k] += level * y;
            }
        }
    }
};

void make (int index, Sound& s)
{
    auto& r = s.random;
    switch (index)
    {
        case 0: // Glass cloud
            for (int k = 0; k < 90; ++k)
            {
                static constexpr double tones[] { 1, 1.5, 2, 3, 4, 4.5, 6, 8 };
                s.strike (4.0 * r.nextDouble(), kRoot * tones[r.nextInt (8)] * 2.0 * (1.0 + 0.004 * (r.nextDouble() - 0.5)), 0.25 + 0.3 * r.nextDouble(), r.nextDouble(), 0.15 + 0.5 * r.nextDouble(), 0.5);
            }
            break;
        case 1: // Choir: many slightly different voices with the formants of an "ah"
            for (int v = 0; v < 10; ++v)
            {
                const double base = kRoot * (1.0 + 0.008 * (r.nextDouble() - 0.5)), pan = r.nextDouble();
                for (int h = 1; h <= 24; ++h)
                {
                    const double hz = base * h;
                    double level = 0.06;
                    for (double f : { 800.0, 1150.0, 2900.0 }) level += std::exp (-std::pow ((hz - f) / 180.0, 2.0)) * (f < 1000.0 ? 1.0 : 0.5);
                    s.partial (hz, 0.35 * level / std::sqrt (static_cast<double> (h)), pan, 0.4, 1 + r.nextInt (3), r.nextDouble());
                }
            }
            break;
        case 2: // Bowed strings
            for (int v = 0; v < 8; ++v)
            {
                const double base = kRoot * (v % 3 == 0 ? 0.5 : 1.0) * (1.0 + 0.006 * (r.nextDouble() - 0.5)), pan = r.nextDouble();
                for (int h = 1; h <= 30; ++h) s.partial (base * h, 0.4 / (1.0 + h) * (1.0 + 0.5 * std::sin (h * 1.7)), pan, 0.35, 1 + r.nextInt (4), r.nextDouble());
            }
            s.breath (2500.0, 4000.0, 0.8, 0.12, 2);
            break;
        case 3: // Metal rain
            for (int k = 0; k < 140; ++k)
            {
                static constexpr double modes[] { 1.0, 2.756, 5.404, 8.933, 3.11, 1.83 };
                s.strike (4.0 * r.nextDouble(), kRoot * modes[r.nextInt (6)] * (1.0 + 0.05 * r.nextDouble()), 0.15 + 0.35 * r.nextDouble(), r.nextDouble(), 0.05 + 0.3 * r.nextDouble(), 0.8);
            }
            break;
        case 4: // Wind
            s.breath (250.0, 900.0, 0.25, 2.2, 1);
            s.breath (900.0, 2400.0, 0.2, 1.0, 3);
            s.breath (3000.0, 6000.0, 0.4, 0.4, 2);
            break;
        case 5: // Organ dust: an organ with crackle
            for (double h : { 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0 }) s.partial (kRoot * h, 0.45 / std::sqrt (h + 0.5), 0.35 + 0.3 * r.nextDouble(), 0.2, 2, r.nextDouble());
            for (int k = 0; k < 300; ++k) s.strike (4.0 * r.nextDouble(), 1500.0 + 7000.0 * r.nextDouble(), 0.12 * r.nextDouble(), r.nextDouble(), 0.003, 0.0);
            break;
        case 6: // Kalimba phrase: a pattern of eighths
        {
            static constexpr int steps[] { 0, 7, 12, 3, 10, 7, 15, 12, 0, 10, 14, 7, 12, 5, 10, 3 };
            for (int k = 0; k < 16; ++k)
            {
                const double hz = kRoot * std::exp2 (steps[k] / 12.0);
                s.strike (k * 0.25, hz, 0.7, 0.3 + 0.4 * (k % 2), 0.28, 0.3);
                s.strike (k * 0.25, hz * 5.4, 0.15, 0.5, 0.05, 0.0);
            }
            break;
        }
        case 7: // Bell field: long bells far apart
            for (int k = 0; k < 7; ++k)
            {
                static constexpr double tones[] { 1, 1.5, 2, 0.75, 3, 1.25, 2.5 };
                const double hz = kRoot * tones[k], at = 0.55 * k, pan = r.nextDouble();
                for (double m : { 0.5, 1.0, 1.2, 1.5, 2.0, 2.67, 4.1 }) s.strike (at, hz * m, 0.3 / (0.5 + m), pan, 1.4 / (0.7 + m), 0.0);
            }
            break;
        case 8: // Swarm: tones that slide past each other
            for (int v = 0; v < 26; ++v)
            {
                const double base = kRoot * std::pow (2.0, r.nextInt (4) - 1.0), depth = 0.03 + 0.1 * r.nextDouble(), offset = r.nextDouble(), pan = r.nextDouble();
                const int turns = 1 + r.nextInt (5);
                double phase = r.nextDouble(), sum = 0.0;
                std::vector<double> move (static_cast<size_t> (kLength));
                for (int i = 0; i < kLength; ++i) { const double f = base * (1.0 + depth * std::sin (kTau * (static_cast<double> (turns) * i / kLength + offset))) / kRate; move[static_cast<size_t> (i)] = f; sum += f; }
                const double repair = (std::round (sum) - sum) / kLength; // whole cycles in total
                for (int i = 0; i < kLength; ++i)
                {
                    phase += move[static_cast<size_t> (i)] + repair;
                    const double x = 0.16 * std::sin (kTau * phase + 0.7 * std::sin (kTau * 2.0 * phase));
                    s.side[0][static_cast<size_t> (i)] += x * std::cos (pan * kTau * 0.25);
                    s.side[1][static_cast<size_t> (i)] += x * std::sin (pan * kTau * 0.25);
                }
            }
            break;
        case 9: // Vowels: one voice that walks through a, e, i, o, u
        {
            static constexpr double formants[5][3] { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 3000 }, { 450, 800, 2830 }, { 325, 700, 2700 } };
            for (int h = 1; h <= 40; ++h)
            {
                const double hz = Sound::fitting (kRoot * 0.5) * h, phase = kTau * r.nextDouble();
                for (int i = 0; i < kLength; ++i)
                {
                    const double place = 5.0 * i / kLength;
                    const int a = static_cast<int> (place) % 5, b = (a + 1) % 5;
                    const double t = place - std::floor (place), mix = t * t * (3.0 - 2.0 * t);
                    double level = 0.03;
                    for (int f = 0; f < 3; ++f) { const double c = formants[a][f] + (formants[b][f] - formants[a][f]) * mix, d = (hz - c) / (90.0 + 0.06 * c); level += (f == 0 ? 1.0 : 0.5) / (1.0 + d * d); }
                    const double x = 0.5 * level / std::sqrt (static_cast<double> (h)) * std::sin (kTau * hz * i / kRate + phase);
                    s.side[0][static_cast<size_t> (i)] += x * (h % 2 ? 1.0 : 0.8);
                    s.side[1][static_cast<size_t> (i)] += x * (h % 2 ? 0.8 : 1.0);
                }
            }
            break;
        }
        case 10: // Machine: a rhythm of short noises and tones
            for (int k = 0; k < 32; ++k)
            {
                const double at = k * 0.125;
                if (k % 8 == 0) for (double h : { 0.25, 0.26, 0.5 }) s.strike (at, kRoot * h, 1.2, 0.5, 0.12, 0.6);
                if (k % 8 == 4) for (int n = 0; n < 25; ++n) s.strike (at + 0.002 * r.nextDouble(), 700.0 + 5000.0 * r.nextDouble(), 0.18, r.nextDouble(), 0.05, 0.0);
                for (int n = 0; n < 8; ++n) s.strike (at + 0.001 * r.nextDouble(), 6000.0 + 8000.0 * r.nextDouble(), k % 2 ? 0.05 : 0.11, 0.3 + 0.4 * r.nextDouble(), 0.012, 0.0);
            }
            break;
        case 11: // Deep drone
            for (int v = 0; v < 5; ++v)
            {
                const double base = kRoot * 0.25 * (1.0 + 0.01 * (r.nextDouble() - 0.5));
                for (int h = 1; h <= 40; ++h) s.partial (base * h, 0.5 / std::pow (h, 0.9), 0.2 + 0.6 * r.nextDouble(), 0.85, 1 + r.nextInt (6), r.nextDouble());
            }
            break;
        default: break;
    }
}

std::vector<float> halfRate (const std::vector<float>& in) // the same way as for files
{
    using Filter = HalfBand<24>;
    constexpr int skip = ((Filter::kTaps - 1) / 2 - 1) / 2;
    const int wanted = static_cast<int> (in.size() + 1) / 2;
    std::vector<float> padded (static_cast<size_t> (2 * (wanted + skip)), 0.0f), out (static_cast<size_t> (wanted + skip));
    std::copy (in.begin(), in.end(), padded.begin());
    Filter filter;
    filter.reset();
    filter.process (padded.data(), out.data(), wanted + skip);
    out.erase (out.begin(), out.begin() + skip);
    return out;
}
}

const StringArray& FactorySamples::names()
{
    static const StringArray n { "Glass cloud", "Choir", "Bowed strings", "Metal rain", "Wind", "Organ dust", "Kalimba phrase", "Bell field", "Swarm", "Vowels", "Machine", "Deep drone" };
    return n;
}

SampleAudioPtr FactorySamples::get (int index)
{
    static CriticalSection lock;
    static std::vector<SampleAudioPtr> cache (static_cast<size_t> (names().size()));
    index = jlimit (0, names().size() - 1, index);
    const ScopedLock s (lock);
    auto& entry = cache[static_cast<size_t> (index)];
    if (entry != nullptr) return entry;

    Sound sound (9000 + index);
    make (index, sound);
    double peak = 1.0e-9;
    for (auto& side : sound.side) for (double x : side) peak = jmax (peak, std::abs (x));
    auto a = std::make_shared<SampleAudio>();
    a->name = names()[index];
    a->path = kPrefix + names()[index];
    a->fingerprint = a->path;
    a->sampleRate = kRate;
    a->length = kLength;
    a->numChannels = 2;
    a->metaRoot = 60;
    a->metaLoopStart = 0;
    a->metaLoopEnd = kLength;
    a->levels.resize (4);
    for (int c = 0; c < 2; ++c)
    {
        auto& first = a->levels[0].channel[c];
        first.reserve (kLength);
        for (double x : sound.side[c]) first.push_back (static_cast<float> (0.7 * x / peak));
        for (size_t l = 1; l < a->levels.size(); ++l) a->levels[l].channel[c] = halfRate (a->levels[l - 1].channel[c]);
    }
    entry = a;
    return entry;
}

SampleAudioPtr FactorySamples::find (const String& path)
{
    if (! path.startsWith (kPrefix)) return nullptr;
    const int index = names().indexOf (path.fromFirstOccurrenceOf (":", false, false));
    return index >= 0 ? get (index) : nullptr;
}

SampleMapPtr FactorySamples::map (int index)
{
    SampleZone z;
    z.audio = get (index);
    z.end = z.loopEnd = z.audio->length;
    z.loop = true;
    z.root = 60;
    return std::make_shared<const SampleMap> (std::vector<SampleZone> { z });
}
}
