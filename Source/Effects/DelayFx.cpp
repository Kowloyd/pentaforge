#include "DelayFx.h"

namespace penta
{
void DelayFx::reset (FxType t, float* memory, int size) noexcept
{
    type = t;
    fx::Arena arena { memory, size };
    for (int c = 0; c < 2; ++c)
    {
        arena.give (lines[c], size / 2);
        tone[c] = {};
        lowCut[c] = {};
    }
    wow = {};
    flutter = {};
    fresh = true;
}

void DelayFx::process (const float* a, const float* b, double tempo, float* left, float* right, int n) noexcept
{
    const bool tape = type == FxType::tapeDelay, pingPong = type == FxType::pingPong;
    const float seconds = fx::timeOf (b[0], b[5], tempo);
    const float limit = static_cast<float> (lines[0].size - 8);
    const float wanted[2] { std::min (limit, seconds * static_cast<float> (rate)),
                            std::min (limit, seconds * (pingPong || tape ? 1.0f : 1.0f + 0.5f * b[3]) * static_cast<float> (rate)) };
    if (fresh) { time[0] = wanted[0]; time[1] = wanted[1]; fresh = false; }
    const auto follow = static_cast<float> (1.0 - std::exp (-1.0 / (0.08 * rate)));
    const fx::Line feedback (a[1], b[1], n);
    const float bright = fx::OnePole::coefficient (b[2], rate), cut = fx::OnePole::coefficient (tape ? 60.0f : b[4], rate);
    const float drive = tape ? 0.3f + 2.0f * b[4] * b[4] : 0.05f; // even the clean ones cannot grow without limit
    const float sway = tape ? b[3] * b[3] * 0.004f * static_cast<float> (rate) : 0.0f;

    for (int i = 0; i < n; ++i)
    {
        wow.move (0.7f / static_cast<float> (rate));
        flutter.move (6.3f / static_cast<float> (rate));
        const float shake = sway * (1.0f + 0.85f * wow.sine() + 0.15f * flutter.sine());
        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            time[c] += follow * (wanted[c] - time[c]);
            out[c] = lines[c].read (time[c] + shake);
        }
        const float in[2] { pingPong ? 0.5f * (left[i] + right[i]) : left[i], pingPong ? 0.0f : right[i] };
        const float g = feedback.at (i);
        for (int c = 0; c < 2; ++c)
        {
            const float back = pingPong ? out[1 - c] : out[c];
            float x = lowCut[c].high (tone[c].low (in[c] + g * back, bright), cut);
            lines[c].write (fx::soften (x, drive));
        }
        if (pingPong) // width 0 puts both sides in the middle
        {
            const float mid = 0.5f * (out[0] + out[1]), w = b[3];
            out[0] = mid + w * (out[0] - mid);
            out[1] = mid + w * (out[1] - mid);
        }
        left[i] = out[0];
        right[i] = out[1];
    }
}

//==============================================================================
void GrainDelayFx::reset (FxType, float* memory, int size) noexcept
{
    fx::Arena arena { memory, size };
    for (auto& l : lines) arena.give (l, size / 2);
    for (auto& g : grains) g = {};
    untilNext = 0.0f;
}

void GrainDelayFx::process (const float* a, const float* b, double tempo, float* left, float* right, int n) noexcept
{
    const auto sampleRate = static_cast<float> (rate);
    const float time = fx::timeOf (b[0], b[5], tempo) * sampleRate, length = b[2] * sampleRate, limit = static_cast<float> (lines[0].size - 8);
    const fx::Line feedback (a[1], b[1], n);
    for (int i = 0; i < n; ++i)
    {
        if ((untilNext -= 1.0f) <= 0.0f)
        {
            untilNext += length * 0.25f; // four grains sound at any time
            if (untilNext <= 0.0f) untilNext = length * 0.25f;
            for (auto& g : grains)
            {
                if (g.on) continue;
                const float ratio = std::exp2 (b[3] / 12.0f + 0.02f * b[4] * noise.next());
                g.on = true;
                g.age = 0.0f;
                g.length = length;
                g.drift = 1.0f - ratio; // above 1 the grain catches up with the present, so it has to start further back
                const float least = 4.0f + std::max (0.0f, -g.drift) * length;
                g.delay = std::clamp (time + b[4] * 0.5f * time * noise.next(), least, std::max (least, limit - std::max (0.0f, g.drift) * length));
                const float pan = 0.5f + 0.5f * b[4] * noise.next();
                g.left = std::sqrt (1.0f - pan);
                g.right = std::sqrt (pan);
                break;
            }
        }
        float wet[2] { 0.0f, 0.0f };
        for (auto& g : grains)
        {
            if (! g.on) continue;
            const float w = 0.5f - 0.5f * std::cos (fx::kTwoPi * g.age / g.length), place = g.delay + g.drift * g.age;
            wet[0] += w * g.left * lines[0].read (place);
            wet[1] += w * g.right * lines[1].read (place);
            if ((g.age += 1.0f) >= g.length) g.on = false;
        }
        const float back = feedback.at (i);
        lines[0].write (fx::soften (left[i] + back * 0.7f * wet[0], 0.1f));
        lines[1].write (fx::soften (right[i] + back * 0.7f * wet[1], 0.1f));
        left[i] = 0.75f * wet[0];
        right[i] = 0.75f * wet[1];
    }
}
}
