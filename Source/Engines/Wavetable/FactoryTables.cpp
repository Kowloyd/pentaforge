#include "FactoryTables.h"
#include "../../WavetableEditor/WavetableTools.h"
#include <functional>

namespace penta
{
using namespace juce;
namespace
{
constexpr int kFrames = 64, kSize = Wavetable::kMaxSize;
constexpr float kPi = MathConstants<float>::pi, kTau = MathConstants<float>::twoPi;

WavetablePtr finish (const String& name, int index, std::vector<Wavetable::Frame> frames)
{
    auto t = std::make_shared<Wavetable>();
    t->name = name;
    t->factoryIndex = index;
    for (auto& f : frames)
    {
        tools::removeDC (f);
        tools::normalise (f);
        t->frames.push_back (Wavetable::share (std::move (f)));
    }
    return t;
}
/** y runs from 0 to 1 over the frames, x over one cycle. */
std::vector<Wavetable::Frame> fromWave (const std::function<float (float x, float y)>& fn)
{
    std::vector<Wavetable::Frame> out;
    for (int f = 0; f < kFrames; ++f)
    {
        Wavetable::Frame w ((size_t) kSize);
        for (int i = 0; i < kSize; ++i) w[(size_t) i] = fn ((float) i / kSize, (float) f / (kFrames - 1));
        out.push_back (std::move (w));
    }
    return out;
}
/** fn sets amplitude and phase of harmonic h. */
std::vector<Wavetable::Frame> fromPartials (int highest, const std::function<void (int h, float y, float& amp, float& phase)>& fn)
{
    std::vector<Wavetable::Frame> out;
    for (int f = 0; f < kFrames; ++f)
    {
        tools::Spectrum s (kSize / 2);
        for (int h = 1; h <= highest; ++h) fn (h, (float) f / (kFrames - 1), s.magnitude[(size_t) h], s.phase[(size_t) h]);
        out.push_back (tools::fromSpectrum (s, kSize));
    }
    return out;
}
float bump (float x, float centre, float width) { const float d = (x - centre) / width; return std::exp (-0.5f * d * d); }

std::vector<Wavetable::Frame> make (int index)
{
    switch (index)
    {
        case 0: // sine, triangle, saw, square, with the partials blended in between
            return fromPartials (1000, [] (int h, float y, float& a, float&)
            {
                const auto n = (float) h;
                const float shapes[4] { h == 1 ? 1.0f : 0.0f, h % 2 ? 0.81f / (n * n) * ((h / 2) % 2 ? -1.0f : 1.0f) : 0.0f, 0.64f / n, h % 2 ? 0.9f / n : 0.0f };
                const float p = y * 2.9999f; const int i = (int) p;
                a = shapes[i] + (p - (float) i) * (shapes[i + 1] - shapes[i]);
            });
        case 1: return fromWave ([] (float x, float y) { return x < 0.5f - 0.47f * y ? 1.0f : -1.0f; });                                             // pulse width
        case 2: return fromPartials (400, [] (int h, float y, float& a, float&) { const float c = 1.0f + 63.0f * y * y; a = bump ((float) h, c, 0.6f + 0.12f * c) + (h == 1 ? 0.3f : 0.0f); }); // harmonic sweep
        case 3: // vowels: three resonances moving through a, e, i, o, u, on a 110 Hz voice
            return fromPartials (200, [] (int h, float y, float& a, float&)
            {
                static constexpr float vowels[5][3] { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
                const float p = y * 3.9999f, hz = 110.0f * (float) h; const int i = (int) p; const float t = p - (float) i;
                a = 0.02f / (float) h;
                for (int k = 0; k < 3; ++k) a += bump (hz, vowels[i][k] + t * (vowels[i + 1][k] - vowels[i][k]), 70.0f + 40.0f * (float) k) / (1.0f + 0.9f * (float) k);
            });
        case 4: // organ: drawbars pulled out one after another
            return fromPartials (16, [] (int h, float y, float& a, float&)
            {
                static constexpr int bars[] { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
                for (int k = 0; k < 9; ++k) if (bars[k] == h) a = jlimit (0.0f, 1.0f, y * 9.0f - (float) k + 1.0f) / (1.0f + 0.15f * (float) k);
            });
        case 5: return fromWave ([] (float x, float y) { return std::sin (kTau * x + 7.0f * y * std::sin (kTau * 2.0f * x)); });                     // FM, 1:2
        case 6: return fromWave ([] (float x, float y) { return std::sin (kTau * x + 5.0f * y * std::sin (kTau * 7.0f * x + 2.0f * y * std::sin (kTau * 3.0f * x))); }); // metallic FM
        case 7: return fromWave ([] (float x, float y) { const float p = x * (1.0f + 7.0f * y); return (2.0f * (p - std::floor (p)) - 1.0f) * jmin (1.0f, 12.0f * (1.0f - x)); }); // sync sweep
        case 8: return fromWave ([] (float x, float y) { return std::sin (0.5f * kPi * (1.0f + 8.0f * y) * std::sin (kTau * x)); });                    // folded sine
        case 9: // glass: sparse high partials with their own movement
            return fromPartials (300, [] (int h, float y, float& a, float& phase)
            {
                static constexpr int partials[] { 1, 3, 7, 13, 22, 34, 51, 73, 101, 140 };
                for (int k = 0; k < 10; ++k) if (partials[k] == h) { a = (0.55f + 0.45f * std::cos (kTau * (y * (float) (k % 3 + 1) + 0.17f * (float) k))) / (1.0f + 0.5f * (float) k); phase = (float) k; }
            });
        case 10: // spectral noise: fixed random partials whose balance drifts
        {
            Random r (1234); std::vector<float> speed, offset, ph;
            for (int i = 0; i <= 256; ++i) { speed.push_back (0.5f + 2.0f * r.nextFloat()); offset.push_back (r.nextFloat()); ph.push_back (kTau * r.nextFloat()); }
            return fromPartials (256, [=] (int h, float y, float& a, float& p) { const auto i = (size_t) h; a = std::pow (0.5f + 0.5f * std::sin (kTau * (y * speed[i] + offset[i])), 3.0f) / std::sqrt ((float) h); p = ph[i]; });
        }
        case 11: return fromPartials (500, [] (int h, float y, float& a, float&) { a = std::abs (std::cos (kPi * (float) h * (0.02f + 0.48f * y))) / (float) h; }); // comb
        case 12: return fromWave ([] (float x, float y) { const float steps = 64.0f * std::pow (0.047f, y); return std::floor (std::sin (kTau * std::floor (x * steps * 2.0f) / (steps * 2.0f)) * steps + 0.5f) / steps; }); // digital steps
        default: break;
    }
    return fromWave ([] (float x, float) { return std::sin (kTau * x); });
}
}

const StringArray& FactoryTables::names()
{
    static const StringArray n { "Basic Shapes", "Pulse Width", "Harmonic Sweep", "Vowels", "Drawbars", "FM Two", "FM Metal", "Sync Sweep",
                                 "Folded Sine", "Glass", "Spectral Noise", "Comb", "Digital Steps" };
    return n;
}

WavetablePtr FactoryTables::get (int index)
{
    static CriticalSection lock;
    static std::vector<WavetablePtr> cache ((size_t) names().size());
    index = jlimit (0, names().size() - 1, index);
    const ScopedLock s (lock);
    auto& t = cache[(size_t) index];
    if (t == nullptr) t = finish (names()[index], index, make (index));
    return t;
}
}
