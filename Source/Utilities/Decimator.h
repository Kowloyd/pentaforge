#pragma once
#include <array>
#include <cmath>
#include <juce_core/juce_core.h>

namespace penta
{
/** Linear-phase half-band low-pass that halves the sample rate. Only the odd taps are
    non-zero, so 95 taps cost 24 multiplications per output sample. */
template <int Pairs> class HalfBand
{
public:
    static constexpr int kTaps = 4 * Pairs - 1;

    void reset() noexcept { history.fill (0.0f); pos = 0; }

    /** in: 2n samples, out: n samples. in and out may be the same buffer. */
    void process (const float* in, float* out, int n) noexcept
    {
        const auto& c = coefficients();
        for (int i = 0; i < n; ++i)
        {
            push (in[2 * i]);
            push (in[2 * i + 1]);
            const float* h = history.data() + pos; // h[0] is the oldest of kTaps samples
            float sum = 0.5f * h[kTaps / 2];
            for (int k = 0; k < Pairs; ++k)
                sum += c[(size_t) k] * (h[kTaps / 2 - (2 * k + 1)] + h[kTaps / 2 + (2 * k + 1)]);
            out[i] = sum;
        }
    }

private:
    void push (float x) noexcept
    {
        history[(size_t) pos] = history[(size_t) (pos + kTaps)] = x; // doubled, so reads never wrap
        if (++pos == kTaps) pos = 0;
    }

    static const std::array<float, size_t (Pairs)>& coefficients()
    {
        static const auto table = []
        {
            const auto bessel = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
            std::array<double, size_t (Pairs)> d {};
            double total = 0;
            for (int k = 0; k < Pairs; ++k)
            {
                const int n = 2 * k + 1;
                const double r = n / (2.0 * Pairs);
                const double window = bessel (8.0 * std::sqrt (1 - r * r)) / bessel (8.0); // Kaiser, about 80 dB
                d[(size_t) k] = window * ((k % 2) ? -1.0 : 1.0) / (juce::MathConstants<double>::pi * n);
                total += 2 * d[(size_t) k];
            }
            std::array<float, size_t (Pairs)> f {};
            for (int k = 0; k < Pairs; ++k) f[(size_t) k] = static_cast<float> (d[(size_t) k] * 0.5 / total); // unity at DC
            return f;
        }();
        return table;
    }

    std::array<float, size_t (2 * kTaps)> history {};
    int pos = 0;
};

/** Brings a buffer from 4x or 2x down to the project's sample rate. */
class Decimator
{
public:
    static constexpr int kSettleSamples = 52; // output samples until the history holds only new signal
    static void warmUp() { Decimator d; float x[4] {}; d.process (x, 1, 4); } // builds the shared tables off the audio thread
    void reset() noexcept { first.reset(); second.reset(); }

    void process (float* data, int outputSamples, int factor) noexcept
    {
        if (factor == 4) first.process (data, data, outputSamples * 2);
        if (factor >= 2) second.process (data, data, outputSamples);
    }

private:
    HalfBand<6> first;
    HalfBand<24> second;
};
}
