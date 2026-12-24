#include "Filter.h"

namespace penta
{
namespace
{
struct Line // from a to b, reached with the last sample
{
    Line (float a, float b, int n) noexcept : value (a), step ((b - a) / static_cast<float> (n)) {}
    float at (int i) const noexcept { return value + step * static_cast<float> (i + 1); }
    float value, step;
};

float warped (float hz, double rate) noexcept
{
    return static_cast<float> (std::tan (3.14159265358979 * std::clamp (hz, 16.0f, static_cast<float> (0.47 * rate)) / rate));
}
bool isOne (float gain) noexcept { return ! (std::abs (gain - 1.0f) > 0.0f); }
float damping (float resonance) noexcept { return std::pow (1.0f - std::clamp (resonance, 0.0f, 1.0f), 1.5f); }

// Formants of a, e, i, o, u in Hz
constexpr float kVowels[5][3] { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 3000 }, { 450, 800, 2830 }, { 325, 700, 2700 } };
constexpr float kFormantLevel[3] { 1.5f, 1.0f, 0.6f };

float formantHz (float morph, int k, float hz) noexcept
{
    const float place = std::clamp (morph, 0.0f, 1.0f) * 4.0f;
    const int i = std::min (3, static_cast<int> (place));
    const float vowel = kVowels[i][k] * std::pow (kVowels[i + 1][k] / kVowels[i][k], place - static_cast<float> (i));
    return vowel * std::cbrt (hz * 0.001f); // cutoff moves the whole throat; 1 kHz is a normal voice
}
}

void Filter::prepare (double rate)
{
    for (auto& c : channels) c.delay.assign (static_cast<size_t> (rate / 16.0) + 8, 0.0f);
    delayUsed = false;
    reset();
}

void Filter::reset() noexcept
{
    for (auto& c : channels)
    {
        c.classic.reset();
        for (auto& s : c.section) s = {};
        for (auto& p : c.pole) p = 0.0f;
        if (delayUsed) std::fill (c.delay.begin(), c.delay.end(), 0.0f);
        c.damped = 0.0f;
    }
    delayUsed = false;
    writePosition = 0;
}

template <typename Fn> void Filter::each (float* left, float* right, int n, Fn&& fn) noexcept
{
    float* data[] { left, right };
    for (int i = 0; i < n; ++i) // side by side: the processor then works on both at once
        for (int c = 0; c < 2; ++c) data[c][i] = fn (channels[c], data[c][i], i);
}

void Filter::process (FilterModel model, const FilterFrame& a, const FilterFrame& b, double rate, float* left, float* right, int n) noexcept
{
    if (model == FilterModel::off) return;

    if (! isOne (a.input) || ! isOne (b.input) || a.drive > 0.0f || b.drive > 0.0f)
    {
        const Line gain (a.input, b.input, n), k (8.0f * a.drive * a.drive, 8.0f * b.drive * b.drive, n);
        each (left, right, n, [&] (Channel&, float x, int i) { return soften (x * gain.at (i), k.at (i)) * (1.0f + 0.5f * k.at (i)); });
    }

    const float d0 = damping (a.resonance), d1 = damping (b.resonance);
    const Line g (warped (a.hz, rate), warped (b.hz, rate), n);
    const Line k (1.3842f * d0 + 0.03f, 1.3842f * d1 + 0.03f, n); // as in the 12 dB filters
    const Line morph (a.morph, b.morph, n);
    float band = 0.0f;

    switch (model)
    {
        case FilterModel::lowPass12: case FilterModel::lowPass24: case FilterModel::highPass12: case FilterModel::bandPass12:
        {
            const auto mode = static_cast<FilterMode> (static_cast<int> (model));
            const auto from = StateVariableFilter::design (a.hz, a.resonance, mode, rate), to = StateVariableFilter::design (b.hz, b.resonance, mode, rate);
            const float step = 1.0f / static_cast<float> (n), dg = (to.g - from.g) * step, dk = (to.k1 - from.k1) * step;
            auto c = from;
            for (int i = 0; i < n; ++i)
            {
                c.g += dg;
                c.k1 += dk;
                left[i] = channels[0].classic.process (left[i], c, mode);
                right[i] = channels[1].classic.process (right[i], c, mode);
            }
            break;
        }
        case FilterModel::lowPass36: // Butterworth without resonance, which sharpens the last section
        {
            const Line sharp (0.5176f * d0 + 0.03f, 0.5176f * d1 + 0.03f, n);
            each (left, right, n, [&] (Channel& c, float x, int i)
            {
                x = c.section[0].tick (x, g.at (i), 1.9319f, band);
                x = c.section[1].tick (x, g.at (i), 1.4142f, band);
                return c.section[2].tick (x, g.at (i), sharp.at (i), band);
            });
            break;
        }
        case FilterModel::highPass24:
        {
            const Line sharp (0.7654f * d0 + 0.03f, 0.7654f * d1 + 0.03f, n);
            each (left, right, n, [&] (Channel& c, float x, int i)
            {
                float low = c.section[0].tick (x, g.at (i), 1.8478f, band);
                x -= 1.8478f * band + low;
                low = c.section[1].tick (x, g.at (i), sharp.at (i), band);
                return x - sharp.at (i) * band - low;
            });
            break;
        }
        case FilterModel::notch:
            each (left, right, n, [&] (Channel& c, float x, int i) { c.section[0].tick (x, g.at (i), k.at (i), band); return x - k.at (i) * band; });
            break;
        case FilterModel::stateVariable: // from low through band to high
            each (left, right, n, [&] (Channel& c, float x, int i)
            {
                const float low = c.section[0].tick (x, g.at (i), k.at (i), band), m = 2.0f * morph.at (i) - 1.0f;
                const float middle = k.at (i) * band, high = x - middle - low;
                return low * std::max (0.0f, -m) + middle * (1.0f - std::abs (m)) + high * std::max (0.0f, m);
            });
            break;
        case FilterModel::sem: // from low through notch to high, with a gentle resonance that limits itself
        {
            const auto soft = [] (float r) { return 1.7f * std::pow (1.0f - r, 1.2f) + 0.1f; };
            const Line q (soft (a.resonance), soft (b.resonance), n);
            each (left, right, n, [&] (Channel& c, float x, int i)
            {
                const float low = c.section[0].tick (x, g.at (i), q.at (i), band), high = x - q.at (i) * band - low, m = 2.0f * morph.at (i);
                c.section[0].s1 = soften (c.section[0].s1, 0.35f);
                return low * std::min (1.0f, 2.0f - m) + high * std::min (1.0f, m);
            });
            break;
        }
        case FilterModel::ladder: // four equal poles with feedback around them, solved without a delay
        {
            const Line feedback (4.3f * a.resonance, 4.3f * b.resonance, n);
            float* data[] { left, right };
            float s[2][4];
            for (int c = 0; c < 2; ++c) std::copy_n (channels[c].pole, 4, s[c]);
            for (int i = 0; i < n; ++i)
            {
                const float r = feedback.at (i), scale = 1.0f / (1.0f + g.at (i)), G = g.at (i) * scale, G2 = G * G, over = 1.0f / (1.0f + r * G2 * G2), boost = 1.0f + 0.35f * r;
                for (int c = 0; c < 2; ++c)
                {
                    // Every pole gives G^k * u plus what the states before it hold.
                    auto& z = s[c];
                    const float h0 = z[0] * scale, h1 = h0 * G + z[1] * scale, h2 = h1 * G + z[2] * scale, h3 = h2 * G + z[3] * scale;
                    const float u = soften ((data[c][i] * boost - r * h3) * over, 0.5f);
                    const float y0 = G * u + h0, y1 = G2 * u + h1, y2 = G2 * G * u + h2, y3 = G2 * G2 * u + h3;
                    z[0] = 2.0f * y0 - z[0];
                    z[1] = 2.0f * y1 - z[1];
                    z[2] = 2.0f * y2 - z[2];
                    z[3] = 2.0f * y3 - z[3];
                    data[c][i] = y3;
                }
            }
            for (int c = 0; c < 2; ++c) std::copy_n (s[c], 4, channels[c].pole);
            break;
        }
        case FilterModel::diode: // poles that load each other; 1.195 puts the resonance exactly on the cutoff
        {
            const Line feedback (19.5f * a.resonance, 19.5f * b.resonance, n);
            float* data[] { left, right };
            for (int i = 0; i < n; ++i)
            {
                // The four equations form a chain. Eliminating from the last to the first leaves y[j] = p[j] * y[j-1] + q[j].
                const float r = feedback.at (i), w = g.at (i) / 1.1952286f;
                float p[4], over[4];
                over[3] = 1.0f / (1.0f + w);
                p[3] = w * over[3];
                for (int j = 2; j >= 0; --j) { over[j] = 1.0f / (1.0f + 2.0f * w - w * p[j + 1]); p[j] = w * over[j]; }
                const float solve = 1.0f / (1.0f + r * p[0] * p[1] * p[2] * p[3]), boost = 1.0f + 0.25f * r;
                for (int c = 0; c < 2; ++c)
                {
                    auto& s = channels[c].pole;
                    float q[4];
                    q[3] = s[3] * over[3];
                    for (int j = 2; j >= 0; --j) q[j] = (s[j] + w * q[j + 1]) * over[j];
                    const float held = q[3] + p[3] * (q[2] + p[2] * (q[1] + p[1] * q[0]));
                    float y = soften ((data[c][i] * boost - r * held) * solve, 0.25f);
                    for (int j = 0; j < 4; ++j)
                    {
                        y = p[j] * y + q[j];
                        s[j] = 2.0f * y - s[j];
                    }
                    data[c][i] = y;
                }
            }
            break;
        }
        case FilterModel::formant:
        {
            const auto width = [] (float r) { return 1.0f / (4.0f + 20.0f * r); };
            const Line q (width (a.resonance), width (b.resonance), n);
            const Line g0 (warped (formantHz (a.morph, 0, a.hz), rate), warped (formantHz (b.morph, 0, b.hz), rate), n);
            const Line g1 (warped (formantHz (a.morph, 1, a.hz), rate), warped (formantHz (b.morph, 1, b.hz), rate), n);
            const Line g2 (warped (formantHz (a.morph, 2, a.hz), rate), warped (formantHz (b.morph, 2, b.hz), rate), n);
            const Line* tune[] { &g0, &g1, &g2 };
            each (left, right, n, [&] (Channel& c, float x, int i)
            {
                float sum = 0.0f;
                for (int f = 0; f < 3; ++f) { c.section[f].tick (x, tune[f]->at (i), q.at (i), band); sum += kFormantLevel[f] * q.at (i) * band; }
                return sum;
            });
            break;
        }
        case FilterModel::comb:
        {
            delayUsed = true;
            const int size = static_cast<int> (channels[0].delay.size());
            const Line back (0.985f * a.resonance, 0.985f * b.resonance, n), damp (0.9f * a.morph, 0.9f * b.morph, n);
            const auto length = [&] (const FilterFrame& f)
            {
                const float d = 0.9f * f.morph; // the damping delays low tones by d / (1 - d) samples
                return std::clamp (static_cast<float> (rate) / std::max (1.0f, f.hz) - d / (1.0f - d), 3.0f, static_cast<float> (size - 4));
            };
            const Line distance (length (a), length (b), n);
            const int start = writePosition;
            each (left, right, n, [&] (Channel& c, float x, int i)
            {
                int now = start + i;
                if (now >= size) now -= size;
                const float place = distance.at (i);
                const int whole = static_cast<int> (place);
                const float t = place - static_cast<float> (whole);
                const auto tap = [&] (int d) { int j = now - d; if (j < 0) j += size; return c.delay[static_cast<size_t> (j)]; };
                const float y0 = tap (whole - 1), y1 = tap (whole), y2 = tap (whole + 1), y3 = tap (whole + 2);
                const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                const float old = ((c3 * t + c2) * t + c1) * t + y1, fb = back.at (i);
                c.damped += (1.0f - damp.at (i)) * (old - c.damped);
                const float y = x * std::sqrt (1.0f - fb * fb) + fb * c.damped; // noise keeps its loudness
                c.delay[static_cast<size_t> (now)] = y;
                return y;
            });
            writePosition = (start + n) % size;
            break;
        }
        case FilterModel::off: break;
    }

    if (! isOne (a.output) || ! isOne (b.output))
    {
        const Line gain (a.output, b.output, n);
        each (left, right, n, [&] (Channel&, float x, int i) { return x * gain.at (i); });
    }
}

//==============================================================================
/** The sum of the filters first..last; those that are off add nothing, and if all are, the signal passes. */
void FilterBank::parallel (int first, int last, const FilterModel* models, const FilterFrame* a, const FilterFrame* b, double rate, float* left, float* right, int n) noexcept
{
    int used = 0, only = first;
    for (int f = first; f <= last; ++f) if (models[f] != FilterModel::off) { ++used; only = f; }
    if (used <= 1) { filters[only].process (models[only], a[only], b[only], rate, left, right, n); return; }

    float dryL[Filter::kMaxBlock], dryR[Filter::kMaxBlock], wetL[Filter::kMaxBlock], wetR[Filter::kMaxBlock];
    std::copy_n (left, n, dryL);
    std::copy_n (right, n, dryR);
    std::fill_n (left, n, 0.0f);
    std::fill_n (right, n, 0.0f);
    for (int f = first; f <= last; ++f)
    {
        if (models[f] == FilterModel::off) continue;
        std::copy_n (dryL, n, wetL);
        std::copy_n (dryR, n, wetR);
        filters[f].process (models[f], a[f], b[f], rate, wetL, wetR, n);
        for (int i = 0; i < n; ++i) { left[i] += wetL[i]; right[i] += wetR[i]; }
    }
}

void FilterBank::process (const FilterModel* m, FilterRouting routing, const FilterFrame* a, const FilterFrame* b, double rate, float* left, float* right, int n) noexcept
{
    switch (routing)
    {
        case FilterRouting::serial:   for (int f = 0; f < kNumFilters; ++f) filters[f].process (m[f], a[f], b[f], rate, left, right, n); break;
        case FilterRouting::parallel: parallel (0, 2, m, a, b, rate, left, right, n); break;
        case FilterRouting::split:    parallel (0, 0, m, a, b, rate, left, right, n); parallel (1, 2, m, a, b, rate, left, right, n); break;
        case FilterRouting::join:     parallel (0, 1, m, a, b, rate, left, right, n); parallel (2, 2, m, a, b, rate, left, right, n); break;
    }
}
}
