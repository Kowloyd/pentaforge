#include "ResonatorEngine.h"
#include <algorithm>
#include <cmath>

namespace penta
{
float ResonatorEngine::limit (float x) noexcept // untouched up to 1, never beyond 2
{
    const float size = std::abs (x);
    if (size <= 1.0f) return x;
    const float t = std::min (size - 1.0f, 3.0f), y = 1.0f + t * (27.0f + t * t) / (27.0f + 9.0f * t * t);
    return x > 0.0f ? y : -y;
}

void ResonatorEngine::noteOn (float startPhase, unsigned seed) noexcept
{
    rng = seed * 2654435761u | 1u;
    colour.noteOn (startPhase);
    re.fill (0.0f);
    im.fill (0.0f);
    outL.fill (0.0f);
    outR.fill (0.0f);
    running = keep = 0;
    last = 0.0f;
    phase = 0.0;
    strikeLength = strikeAge = 0;
    fresh = true;
}

void ResonatorEngine::strike() noexcept
{
    if (exciter == Exciter::bow || exciter == Exciter::input) return; // these two sound for as long as the note does
    // Harder means shorter, and small high-pitched objects are touched for less time.
    float seconds = 0.006f * std::pow (0.025f, hardness) * rootSeconds;
    if (exciter == Exciter::mallet) seconds *= 2.5f;
    if (exciter == Exciter::noise)  seconds *= 6.0f;
    const float samples = std::clamp (seconds * static_cast<float> (renderRate), 2.0f, 65536.0f);
    strikeAge = 0;
    if (exciter == Exciter::pluck)
    {
        strikeLength = static_cast<int> (samples * 6.0f); // a jump that falls away exponentially
        strikeScale = 1.0f - std::exp (-1.0f / samples);  // so that all samples together add up to 1
        return;
    }
    strikeLength = static_cast<int> (samples);
    const auto n = static_cast<float> (strikeLength);
    strikeScale = exciter == Exciter::noise ? 0.8f / std::sqrt (n * 0.125f) : 2.0f / n; // noise adds up by power, a bump by sum
    bumpStep = 6.2831853f / n;
}

float ResonatorEngine::excitation() noexcept
{
    if (strikeAge >= strikeLength) return 0.0f;
    const auto age = static_cast<float> (strikeAge++);
    if (exciter == Exciter::pluck) return std::exp (-age * strikeScale) * strikeScale;
    const float bump = 0.5f - 0.5f * std::cos ((age + 0.5f) * bumpStep);
    return bump * strikeScale * (exciter == Exciter::noise ? nextRandom (rng) : 1.0f);
}

void ResonatorEngine::updateModes (const OscillatorBlock& b) noexcept
{
    const auto& r = b.end.resonator;
    ModalModel::Settings wanted { b.resonatorModel, r.position, r.seconds, r.damping, r.material, r.inharmonicity, r.density };

    // CPU protection: a new note gets as many modes as the whole instrument has left.
    const int requested = ModalModel::modesFor (wanted.model, wanted.density);
    const int available = b.modesLeft != nullptr ? *b.modesLeft / b.oversampling + running : kMaxModes;
    const int allowed = std::clamp (std::min (requested, available), kLanes, kMaxModes);

    const auto same = [] (float x, float y) { return std::abs (x - y) < 1.0e-6f; };
    const bool unchanged = ! fresh && wanted.model == settings.model && same (wanted.position, settings.position) && same (wanted.seconds, settings.seconds)
                           && same (wanted.damping, settings.damping) && same (wanted.material, settings.material)
                           && same (wanted.inharmonicity, settings.inharmonicity) && same (wanted.density, settings.density)
                           && std::abs (b.end.increment - lastIncrement) < 1.0e-9 && same (r.spread, lastSpread);
    stepL.fill (0.0f);
    stepR.fill (0.0f);
    if (! fresh && running > keep) // these faded out during the last block
    {
        for (int k = keep; k < running; ++k) { const auto i = static_cast<size_t> (k); re[i] = im[i] = outL[i] = outR[i] = 0.0f; }
        running = keep;
    }
    panning = false;
    if (unchanged) return;
    settings = wanted;
    lastIncrement = b.end.increment;
    lastSpread = r.spread;

    const double cyclesPerProjectSample = b.end.increment * b.oversampling;
    model.calculate (settings, static_cast<float> (0.45 / std::max (1.0e-6, cyclesPerProjectSample)));

    const int before = running;
    keep = std::min (kMaxModes, (allowed + kLanes - 1) / kLanes * kLanes);
    running = std::max (before, keep); // modes to be dropped fade during this block
    if (b.modesLeft != nullptr) *b.modesLeft -= (running - before) * b.oversampling;
    const float perSample = 1.0f / static_cast<float> (b.numSamples);
    for (int k = 0; k < running; ++k)
    {
        const auto i = static_cast<size_t> (k);
        const bool used = k < allowed && k < model.count && std::abs (model.weight[i]) > 0.0f;
        float left = 0.0f, right = 0.0f;
        if (used)
        {
            const double turn = 6.283185307179586 * b.end.increment * model.ratio[i];
            const double shrink = std::exp (-6.907755 / (std::max (0.005, static_cast<double> (model.seconds[i])) * renderRate));
            const auto loss = static_cast<float> (1.0 - shrink);
            angle[i] = static_cast<float> (turn);
            cosine[i] = static_cast<float> (shrink * std::cos (turn));
            sine[i] = static_cast<float> (shrink * std::sin (turn));
            const float w = model.weight[i];
            strikeGain[i] = w;
            noiseGain[i] = w * std::sqrt (std::max (0.0f, 1.0f - static_cast<float> (shrink * shrink)));  // steady noise stays equally loud
            audioGain[i] = w * 2.0f * std::pow (loss, 0.85f);                                             // a tuned tone may build up, within reason
            loopGain[i] = loss * (w > 0.0f ? 3.4f : -3.4f) / model.strongest;                             // feedback balances the loss at about 0.6
            const float side = r.spread * (2.0f * static_cast<float> (std::fmod (k * 0.6180339887, 1.0)) - 1.0f);
            const float place = (side + 1.0f) * 0.78539816f;
            left = 1.41421356f * std::cos (place);
            right = 1.41421356f * std::sin (place);
        }
        else strikeGain[i] = noiseGain[i] = audioGain[i] = loopGain[i] = 0.0f; // rings out below, without new energy
        if (fresh) { outL[i] = left; outR[i] = right; }
        stepL[i] = (left - outL[i]) * perSample;
        stepR[i] = (right - outR[i]) * perSample;
        panning = panning || std::abs (stepL[i]) + std::abs (stepR[i]) > 0.0f;
    }
}

void ResonatorEngine::beginBlock (const OscillatorBlock& b) noexcept
{
    const float perSample = 1.0f / static_cast<float> (b.numSamples);
    colour.beginBlock (b, perSample);
    renderRate = sampleRate * b.oversampling;
    increment = b.end.increment;
    subIncrement = 0.5 * b.start.increment;
    exciter = b.exciter;
    hardness = b.end.resonator.hardness;
    const auto hz = static_cast<float> (std::max (1.0, b.end.increment * renderRate));
    rootSeconds = std::pow (220.0f / hz, 0.75f);
    level.set (b.start.resonator.excitation, b.end.resonator.excitation, perSample);
    wet.set (b.start.resonator.resonance, b.end.resonator.resonance, perSample);
    feedback.set (b.start.resonator.feedback, b.end.resonator.feedback, perSample);

    updateModes (b);
    if (fresh) strike();
    fresh = false;
}

void ResonatorEngine::turnModes (float amount) noexcept
{
    for (size_t i = 0; i < static_cast<size_t> (running); ++i)
    {
        const float t = std::clamp (0.5f * angle[i] * amount, -1.0f, 1.0f), d = 1.0f / (1.0f + t * t);
        const float c = (1.0f - t * t) * d, s = 2.0f * t * d; // an exact rotation, so FM can never make a mode grow
        const float x = re[i];
        re[i] = c * x - s * im[i];
        im[i] = s * x + c * im[i];
    }
}

void ResonatorEngine::advance (size_t modes, const float* gainA, float a, const float* gainB, float b, const float* gainC, float c, float loop) noexcept
{
    float* const __restrict x = re.data();
    float* const __restrict y = im.data();
    const float* const __restrict cs = cosine.data();
    const float* const __restrict sn = sine.data();
    const float* const __restrict back = loopGain.data();
    for (size_t k = 0; k < modes; ++k)
    {
        const float u = x[k], v = y[k];
        x[k] = cs[k] * u - sn[k] * v + gainA[k] * a + gainB[k] * b + gainC[k] * c;
        y[k] = sn[k] * u + cs[k] * v + back[k] * loop;
    }
}

float ResonatorEngine::weighted (const float* state, const float* gain, size_t modes) noexcept
{
    float sum[kLanes] {}; // separate sums, so the order of additions allows vector code
    for (size_t m = 0; m < modes; m += static_cast<size_t> (kLanes))
        for (size_t lane = 0; lane < static_cast<size_t> (kLanes); ++lane) sum[lane] += state[m + lane] * gain[m + lane];
    return sum[0] + sum[1] + sum[2] + sum[3];
}

void ResonatorEngine::process (const OscillatorInputs& in, float* left, float* right, float* syncOut, int n) noexcept
{
    const auto modes = static_cast<size_t> (running);
    for (int i = 0; i < n; ++i)
    {
        if (in.sync != nullptr && in.sync[i] >= 0.0f) strike(); // struck again in every cycle of the driver
        const float amount = level.next();
        const float hit = 0.8f * amount * excitation();
        const float hiss = exciter == Exciter::bow ? 0.4f * amount * nextRandom (rng) : 0.0f;
        const float audio = in.audio != nullptr ? 1.4f * amount * in.audio[i] : 0.0f;
        const float loop = last * feedback.next();
        if (in.frequency != nullptr) turnModes (in.frequency[i]);

        advance (modes, strikeGain.data(), hit, noiseGain.data(), hiss, audioGain.data(), audio, loop);
        float l = weighted (im.data(), outL.data(), modes), r = weighted (im.data(), outR.data(), modes);
        if (in.phase != nullptr) // PM shifts the phase of all modes together
        {
            const float shift = 6.2831853f * in.phase[i], c = std::cos (shift), s = std::sin (shift);
            l = c * l + s * weighted (re.data(), outL.data(), modes);
            r = c * r + s * weighted (re.data(), outR.data(), modes);
        }
        if (panning)
            for (size_t k = 0; k < modes; ++k) { outL[k] += stepL[k]; outR[k] += stepR[k]; }
        l = limit (l);
        r = limit (r);
        last = 0.5f * (l + r);

        const float mix = wet.next();
        const float dry = (1.0f - mix) * (audio + hiss + (strikeAge < strikeLength ? 0.25f * hit / std::max (1.0e-6f, strikeScale) : 0.0f));
        left[i] = mix * l + dry;
        right[i] = mix * r + dry;

        phase += increment;
        if (syncOut != nullptr) syncOut[i] = phase >= 1.0 ? static_cast<float> (std::min (1.0, (phase - 1.0) / increment)) : -1.0f;
        if (phase >= 1.0) phase -= 1.0;
    }
    colour.process (left, right, n, subIncrement, false, rng, nullptr); // Feed has already gone through the resonances
}
}
