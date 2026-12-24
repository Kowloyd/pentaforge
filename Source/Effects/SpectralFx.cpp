#include "SpectralFx.h"

namespace penta
{
void SpectralFx::prepare (double)
{
    for (auto& c : channels)
    {
        c.input.assign (kSize, 0.0f);
        c.output.assign (kSize, 0.0f);
        c.level.assign (kBins, 0.0f);
        c.phase.assign (kBins, 0.0f);
    }
    for (auto* v : { &window, &real, &imaginary }) v->assign (kSize, 0.0f);
    for (auto* v : { &turnReal, &turnImaginary }) v->assign (kSize / 2, 0.0f);
    for (auto* v : { &newLevel, &newPhase }) v->assign (kBins, 0.0f);
    reversed.assign (kSize, 0);
    for (int i = 0; i < kSize; ++i)
    {
        window[static_cast<size_t> (i)] = 0.5f - 0.5f * std::cos (fx::kTwoPi * static_cast<float> (i) / kSize);
        int r = 0;
        for (int b = 0; b < kOrder; ++b) if ((i >> b) & 1) r |= 1 << (kOrder - 1 - b);
        reversed[static_cast<size_t> (i)] = r;
    }
    for (int i = 0; i < kSize / 2; ++i)
    {
        turnReal[static_cast<size_t> (i)] = std::cos (fx::kTwoPi * static_cast<float> (i) / kSize);
        turnImaginary[static_cast<size_t> (i)] = -std::sin (fx::kTwoPi * static_cast<float> (i) / kSize);
    }
}

void SpectralFx::reset (FxType, float*, int) noexcept
{
    for (auto& c : channels)
        for (auto* v : { &c.input, &c.output, &c.level, &c.phase }) std::fill (v->begin(), v->end(), 0.0f);
    position = 0;
}

/** In place, radix 2. The way back is not divided by the size. */
void SpectralFx::transform (bool back) noexcept
{
    float *re = real.data(), *im = imaginary.data();
    for (int i = 0; i < kSize; ++i)
    {
        const int j = reversed[static_cast<size_t> (i)];
        if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
    }
    for (int half = 1; half < kSize; half *= 2)
    {
        const int stride = kSize / (2 * half);
        for (int start = 0; start < kSize; start += 2 * half)
            for (int k = 0; k < half; ++k)
            {
                const float c = turnReal[static_cast<size_t> (k * stride)], s = back ? -turnImaginary[static_cast<size_t> (k * stride)] : turnImaginary[static_cast<size_t> (k * stride)];
                const int p = start + k, q = p + half;
                const float x = re[q] * c - im[q] * s, y = re[q] * s + im[q] * c;
                re[q] = re[p] - x; im[q] = im[p] - y;
                re[p] += x;        im[p] += y;
            }
    }
}

void SpectralFx::frame (Channel& c, const float* v) noexcept
{
    const float smear = v[0], gate = v[3], tilt = v[4], robot = v[5], ratio = std::exp2 (v[2] / 12.0f);
    const bool freeze = v[1] > 0.5f, moved = std::abs (v[2]) > 0.01f;
    for (int i = 0; i < kSize; ++i)
    {
        real[static_cast<size_t> (i)] = c.input[static_cast<size_t> ((position + i) & (kSize - 1))] * window[static_cast<size_t> (i)];
        imaginary[static_cast<size_t> (i)] = 0.0f;
    }
    transform (false);

    float loudest = 1.0e-9f;
    for (size_t k = 0; k < kBins; ++k)
    {
        newLevel[k] = std::sqrt (real[k] * real[k] + imaginary[k] * imaginary[k]);
        newPhase[k] = std::atan2 (imaginary[k], real[k]);
        loudest = std::max (loudest, newLevel[k]);
    }
    const float keep = freeze ? 1.0f : 0.985f * std::sqrt (smear), least = loudest * gate * gate * 0.25f;
    for (size_t k = 0; k < kBins; ++k)
    {
        float level = newLevel[k];
        if (moved) // read from where this tone came from
        {
            const float from = static_cast<float> (k) / ratio;
            const auto i = static_cast<size_t> (from);
            level = i + 1 < kBins ? newLevel[i] + (newLevel[i + 1] - newLevel[i]) * (from - static_cast<float> (i)) : 0.0f;
        }
        if (level < least) level = 0.0f;
        c.level[k] = freeze ? c.level[k] : std::max (level, keep * c.level[k] + (1.0f - keep) * level);

        // Untouched sound keeps its phase. What is held or moved gets phases that wander on by themselves.
        const float own = c.phase[k] + fx::kTwoPi * (static_cast<float> (k) * kHop / kSize) + 1.2f * smear * noise.next();
        float phase = freeze || moved || level < 0.7f * c.level[k] ? own : newPhase[k];
        phase -= fx::kTwoPi * std::floor (phase / fx::kTwoPi);
        c.phase[k] = phase;
        const float shown = phase * (1.0f - robot), slope = std::pow ((static_cast<float> (k) + 4.0f) / 40.0f, tilt);
        const float out = c.level[k] * std::clamp (slope, 0.02f, 8.0f);
        real[k] = out * std::cos (shown);
        imaginary[k] = out * std::sin (shown);
    }
    imaginary[0] = imaginary[kBins - 1] = 0.0f;
    for (size_t k = 1; k < kBins - 1; ++k)
    {
        real[kSize - k] = real[k];
        imaginary[kSize - k] = -imaginary[k];
    }
    transform (true);
    constexpr float scale = 1.0f / (1.5f * kSize); // four overlapping squared windows add up to 1.5
    for (int i = 0; i < kSize; ++i)
        c.output[static_cast<size_t> ((position + i) & (kSize - 1))] += real[static_cast<size_t> (i)] * window[static_cast<size_t> (i)] * scale;
}

void SpectralFx::process (const float*, const float* b, double, float* left, float* right, int n) noexcept
{
    float* data[] { left, right };
    for (int i = 0; i < n; ++i)
    {
        const auto at = static_cast<size_t> (position);
        for (int c = 0; c < 2; ++c)
        {
            channels[c].input[at] = data[c][i];
            data[c][i] = channels[c].output[at];
            channels[c].output[at] = 0.0f;
        }
        position = (position + 1) & (kSize - 1);
        if ((position & (kHop - 1)) == 0) for (auto& c : channels) frame (c, b);
    }
}
}
