#include "Voice.h"
#include "../Modulation/Lfo.h"

namespace penta
{
namespace
{
int asInt (float v) noexcept { return static_cast<int> (v + (v < 0.0f ? -0.5f : 0.5f)); }
float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }
int oversamplingFor (double rate) noexcept { return rate < 60000.0 ? 4 : rate < 120000.0 ? 2 : 1; }
}

bool Voice::Structure::operator== (const Structure& o) const noexcept
{
    return filterRouting == o.filterRouting && oversampling == o.oversampling && filterOversampled == o.filterOversampled
        && std::equal (filterModel, filterModel + kNumFilters, o.filterModel)
        && std::equal (linkMode, linkMode + kNumLinks, o.linkMode) && std::equal (shaper, shaper + kNumOscs, o.shaper)
        && std::equal (unison, unison + kNumOscs, o.unison) && std::equal (output, output + kNumOscs, o.output)
        && std::equal (engine, engine + kNumOscs, o.engine) && std::equal (warp, warp + kNumOscs, o.warp)
        && std::equal (grainMode, grainMode + kNumOscs, o.grainMode) && std::equal (resonator, resonator + kNumOscs, o.resonator);
}

Voice::Voice()
{
    for (auto& slot : engines)
        for (int t = 0; t < kNumEngines; ++t) slot[t] = createEngine (static_cast<EngineType> (t));
}

void Voice::prepare (double rate)
{
    sampleRate = rate;
    fadeStep = static_cast<float> (1.0 / (0.003 * rate));
    dipStep = static_cast<float> (1.0 / (0.002 * rate));
    for (auto& slot : engines) for (auto& e : slot) e->prepare (rate);
    Decimator::warmUp();
    for (auto& e : envelopes) e.prepare (rate);
    filters.prepare (rate * oversamplingFor (rate));
    reset();
}

void Voice::reset() noexcept
{
    for (auto& e : envelopes) e.reset();
    for (auto& x : lfoOut) x = 0.0f;
    pending = {};
    fade = dip = 1.0f;
    held = sustained = false;
    load = 0;
}

void Voice::start (const Note& n, juce::uint32 newOrder) noexcept
{
    current = n;
    pending = { true, false };
    order = newOrder;
    keeps = false;
    held = true;
    sustained = false;
}

int Voice::getGrainLoad() const noexcept
{
    int n = 0;
    if (amp.isActive())
        for (int o = 0; o < kNumOscs; ++o) n += engines[o][active.engine[o]]->countGrains();
    return n * active.oversampling;
}

int Voice::getModeLoad() const noexcept
{
    int n = 0;
    if (amp.isActive())
        for (int o = 0; o < kNumOscs; ++o) n += engines[o][active.engine[o]]->countModes();
    return n * active.oversampling;
}

void Voice::noteOff() noexcept
{
    held = sustained = false;
    if (pending.waiting) { pending.released = true; return; }
    for (auto& e : envelopes) e.noteOff();
}

Voice::Structure Voice::wanted (const LayerValues& v, const mod::ActiveSlots& slots) const noexcept
{
    Structure s;
    s.filterRouting = asInt (v.filterRouting);
    for (int f = 0; f < kNumFilters; ++f)
    {
        const auto model = static_cast<FilterModel> (s.filterModel[f] = asInt (v.filter[f][flt::mode]));
        if (model == FilterModel::off) continue;
        bool driven = v.filter[f][flt::drive] > 0.0f;
        for (int k = 0; k < slots.count; ++k) driven = driven || mod::isDrive (asInt (v.mod[slots.index[k]][slot::destination]), f);
        s.filterOversampled = s.filterOversampled || driven || Filter::isNonlinear (model);
    }
    bool nonlinear = s.filterOversampled;
    for (int k = 0; k < kNumLinks; ++k)
    {
        s.linkMode[k] = asInt (v.linkMode[k]);
        nonlinear = nonlinear || (s.linkMode[k] != 0 && static_cast<LinkMode> (s.linkMode[k]) != LinkMode::feed); // Feed only adds
    }
    for (int o = 0; o < kNumOscs; ++o)
    {
        s.shaper[o] = asInt (v.osc[o][osc::shaper]);
        s.unison[o] = asInt (v.osc[o][osc::unison]);
        s.output[o] = asInt (v.osc[o][osc::output]);
        s.engine[o] = asInt (v.osc[o][osc::engine]);
        if (static_cast<EngineType> (s.engine[o]) == EngineType::wavetable) s.warp[o] = asInt (v.osc[o][osc::warpMode]);
        if (static_cast<EngineType> (s.engine[o]) == EngineType::granular)  s.grainMode[o] = asInt (v.osc[o][osc::grMode]);
        if (static_cast<EngineType> (s.engine[o]) == EngineType::resonator) s.resonator[o] = asInt (v.osc[o][osc::rsModel]);
        nonlinear = nonlinear || s.shaper[o] != 0 || s.warp[o] != 0 || static_cast<EngineType> (s.engine[o]) == EngineType::fmMatrix;
    }
    // Only processes that create new partials need oversampling.
    if (nonlinear) s.oversampling = oversamplingFor (sampleRate);
    return s;
}

void Voice::adopt (const Structure& s, int budget) noexcept
{
    active = requested = s;
    load = 0;
    int left = budget;
    for (int o = 0; o < kNumOscs; ++o)
    {
        // Share what is left evenly between the remaining oscillators; one copy is always allowed.
        const int share = left / ((kNumOscs - o) * s.oversampling);
        granted[o] = juce::jlimit (1, s.unison[o], share);
        left -= granted[o] * s.oversampling;
        load += granted[o] * s.oversampling;
    }
    filters.reset();
    for (auto& d : busDecimators) d.reset();
    for (auto& c : crossFeedback) c.fill (0.0f);
    settling = s.oversampling > 1 ? Decimator::kSettleSamples : 0;
}

void Voice::startEngine (int o, const LayerValues& v) noexcept
{
    engine (o).noteOn (v.osc[o][osc::phase], order * 3u + static_cast<unsigned> (o) + 1u);
}

void Voice::begin (const VoiceBlock& b) noexcept
{
    const bool releaseNow = pending.released;
    pending = {};
    sounding = current;
    fade = dip = 1.0f;
    polyPressure = 0.0f;
    const auto& layer = b.layers[sounding.layer];
    adopt (wanted (*layer.values, layer.slots), b.unisonBudget);

    juce::uint32 h = order * 2654435761u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    randomValue = static_cast<float> (h) * (2.0f / 4294967295.0f) - 1.0f;
    std::fill_n (lfoCycles, kNumLfos, 0.0);
    std::fill_n (lfoShift, kNumLfos, 0.0);
    age = follow = 0.0f;
    for (int e = 0; e < kNumEnvelopes; ++e)
    {
        envelopes[e].noteOn (layer.values->env[e][env::type] > 0.5f, layer.shapes->envelope[e]);
        if (releaseNow) envelopes[e].noteOff();
    }
    for (int o = 0; o < kNumOscs; ++o)
    {
        startEngine (o, *layer.values);
        offsetL[o] = offsetR[o] = 0.0f;
    }
    frame = evaluate (layer.start, layer, b, false, -1.0f);
}

Frame Voice::evaluate (const Frame& layerFrame, const LayerContext& layer, const VoiceBlock& b, bool atEnd, float seconds) noexcept
{
    const auto& v = *layer.values;
    const auto& ch = keeps ? kept : b.channels[sounding.channel - 1];
    const int masterChannel = b.zones->masterOf (sounding.channel);
    const bool member = masterChannel != 0; // an MPE note has a channel to itself, and one that it shares
    const auto& all = b.channels[(member ? masterChannel : sounding.channel) - 1];

    mod::Sources s;
    s[mod::none] = 0.0f;
    for (int e = 0; e < kNumEnvelopes; ++e)
        s[(size_t) mod::kEnvelopeSource[e]] = envelopes[e].getLevel() * (e == 0 ? 1.0f : 1.0f - v.env[e][env::velocity] * (1.0f - sounding.velocity));
    for (int i = 0; i < kNumLfos; ++i)
    {
        s[(size_t) mod::kLfoSource[i]] = 0.0f;
        if (! layer.slots.lfo[i]) { lfoOut[i] = 0.0f; continue; }
        const auto* p = v.lfo[i];
        const bool perNote = p[lfo::retrigger] > 0.5f;
        double cycles = (perNote ? lfoCycles[i] : atEnd ? layer.lfoEnd[i] : layer.lfoStart[i]) + lfoShift[i];
        if (perNote && p[lfo::oneShot] > 0.5f) cycles = juce::jmin (cycles, 0.999999); // stays where the cycle ends
        const auto seed = (perNote ? order : 77u + static_cast<juce::uint32> (sounding.layer)) + 7919u * static_cast<juce::uint32> (i);
        float x = lfoValue (static_cast<LfoShape> (asInt (p[lfo::shape])), cycles + p[lfo::phase], seed, layer.shapes->lfo[i], ModShapes::kLfoSteps);
        if (age < p[lfo::delay] + p[lfo::fade]) x *= age <= p[lfo::delay] ? 0.0f : (age - p[lfo::delay]) / p[lfo::fade];
        const float slowness = p[lfo::smooth] * p[lfo::smooth]; // up to one second
        lfoOut[i] = seconds < 0.0f || slowness <= 0.0f ? x : lfoOut[i] + (x - lfoOut[i]) * (1.0f - std::exp (-seconds / slowness));
        s[(size_t) mod::kLfoSource[i]] = lfoOut[i];
    }
    s[mod::velocity] = sounding.velocity;
    s[mod::key] = static_cast<float> (sounding.key - 60) / 60.0f;
    const float bend = atEnd ? ch.bendEnd : ch.bendStart, pressure = atEnd ? ch.pressureEnd : ch.pressureStart;
    s[mod::modWheel] = juce::jmax (atEnd ? ch.wheelEnd : ch.wheelStart, atEnd ? all.wheelEnd : all.wheelStart);
    s[mod::aftertouch] = juce::jmax (pressure, atEnd ? all.pressureEnd : all.pressureStart, polyPressure);
    s[mod::pitchBend] = atEnd ? all.bendEnd : all.bendStart;
    s[mod::mpePressure] = juce::jmax (member ? pressure : 0.0f, polyPressure);
    s[mod::mpeSlide] = atEnd ? ch.slideEnd : ch.slideStart;
    s[mod::mpePitch] = member ? bend : 0.0f;
    s[mod::expression] = juce::jmin (atEnd ? ch.expressionEnd : ch.expressionStart, atEnd ? all.expressionEnd : all.expressionStart);
    for (int i = 0; i < kNumLanes; ++i) s[(size_t) (mod::lane1 + i)] = atEnd ? layer.laneEnd[i] : layer.laneStart[i];
    s[mod::random] = randomValue;
    s[mod::follower] = follow;

    Frame f = layerFrame;
    mod::apply (v, layer.slots, s, slotLag, seconds, f);
    for (int k = 0; k < kNumFilters; ++k) // up to eight octaves
        f[(size_t) fr::filter (k, fr::cutoff)] += 8.0f * f[(size_t) fr::filter (k, fr::envAmount)] * s[(size_t) mod::kEnvelopeSource[asInt (v.filter[k][flt::envSource])]];
    float played = static_cast<float> (sounding.key - 69) + sounding.fine + s[mod::pitchBend] * b.bendRange + s[mod::mpePitch] * b.mpeBendRange;
    if (age < sounding.glideSeconds) played += sounding.glideFrom * (1.0f - age / sounding.glideSeconds);
    for (int o = 0; o < kNumOscs; ++o) f[(size_t) fr::oscItem (o, fr::pitch)] += played;
    return f;
}

void Voice::render (const VoiceBlock& b) noexcept
{
    int done = 0;
    if (pending.waiting)
    {
        if (amp.isActive()) // stolen: finish the fade, then start the new note mid-chunk
        {
            const int left = juce::jmax (1, static_cast<int> (std::ceil (fade / fadeStep)));
            done = juce::jmin (left, b.numSamples);
            const float target = done == left ? 0.0f : fade - fadeStep * static_cast<float> (done);
            renderPart (b, 0, done, fade, target);
            fade = target;
            if (fade > 0.0f) return;
        }
        begin (b);
    }
    if (done < b.numSamples && amp.isActive())
        renderPart (b, done, b.numSamples - done, 1.0f, 1.0f);
}

void Voice::renderPart (const VoiceBlock& b, int offset, int n, float fade0, float fade1) noexcept
{
    const auto& layer = b.layers[sounding.layer];
    const auto& v = *layer.values;

    // A change of structure waits until the dip has reached silence.
    requested = wanted (v, layer.slots);
    const bool changing = ! (requested == active);
    if (changing && dip <= 0.0f)
    {
        const auto before = active;
        adopt (requested, b.unisonBudget);
        for (int o = 0; o < kNumOscs; ++o)
            if (active.engine[o] != before.engine[o] || active.grainMode[o] != before.grainMode[o] || active.resonator[o] != before.resonator[o]) startEngine (o, v);
    }
    const float dipDirection = requested == active ? dipStep : -dipStep;

    // Control sources move to the end of this stretch, then the modulated frame follows.
    const auto seconds = static_cast<float> (n / sampleRate);
    for (int e = 0; e < kNumEnvelopes; ++e) // one that nothing listens to stands still, and starts when it is first connected
    {
        if (e > 0 && ! layer.slots.envelope[e]) continue;
        envelopes[e].update (v.env[e], layer.shapes->envelope[e]);
        if (e > 0) for (int i = 0; i < n; ++i) envelopes[e].next(); // the first one runs with the sound below
    }
    age += seconds;
    for (int i = 0; i < kNumLfos; ++i)
    {
        lfoCycles[i] += layer.lfoRate[i] * n / sampleRate;
        const float bend = frame[(size_t) (fr::lfoRate + i)];
        if (! juce::exactlyEqual (bend, 0.0f)) lfoShift[i] += layer.lfoRate[i] * (std::exp2 (bend) - 1.0f) * n / sampleRate;
    }

    const Frame from = frame;
    frame = evaluate (layer.end, layer, b, true, seconds);
    renderOscillators (b, layer, from, frame, n);
    const float step = 1.0f / static_cast<float> (n);

    float *outL = b.left[sounding.layer], *outR = b.right[sounding.layer];
    const float base = kVoiceGain * (1.0f - v.env[0][env::velocity] * (1.0f - sounding.velocity * sounding.velocity));
    const auto side = [] (const Frame& f, float sign) { return f[fr::volume] * juce::jmin (1.0f, 1.0f + sign * f[fr::layerPan]); };
    const float l0 = side (from, -1.0f), l1 = side (frame, -1.0f), r0 = side (from, 1.0f), r1 = side (frame, 1.0f);

    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float> (i + 1) * step;
        float left = busL[0][i], right = busR[0][i];
        if (busUsed[1]) { left += busL[1][i]; right += busR[1][i]; }
        if (settling > 0) { --settling; continue; } // silent, envelope waiting, until the decimators are full
        dip = juce::jlimit (0.0f, 1.0f, dip + dipDirection);
        const float gain = base * amp.next() * lerp (fade0, fade1, t) * dip;
        outL[offset + i] += left * gain * lerp (l0, l1, t);
        outR[offset + i] += right * gain * lerp (r0, r1, t);
    }
}

void Voice::renderOscillators (const VoiceBlock& b, const LayerContext& layer, const Frame& from, const Frame& to, int count) noexcept
{
    const auto& v = *layer.values;
    const int os = active.oversampling, n = count * os;
    const float step = 1.0f / static_cast<float> (n);
    const auto item = [] (const Frame& f, int o, int i) { return f[(size_t) fr::oscItem (o, i)]; };

    // An oscillator runs if it is heard, or if it drives one that is.
    bool needed[kNumOscs], cross = false;
    for (int o = 0; o < kNumOscs; ++o) needed[o] = item (from, o, fr::level) > 0.0f || item (to, o, fr::level) > 0.0f;
    for (int pass = 0; pass < 2; ++pass)
        for (int k = 0; k < kNumLinks; ++k)
        {
            if (active.linkMode[k] == 0) continue;
            const bool crossed = static_cast<LinkMode> (active.linkMode[k]) == LinkMode::cross;
            if (needed[kLinks[k].to]) { needed[kLinks[k].from] = true; cross = cross || crossed; }
            if (crossed && needed[kLinks[k].from]) { needed[kLinks[k].to] = true; cross = true; }
        }

    for (int o = 0; o < kNumOscs; ++o)
    {
        if (! needed[o]) continue;
        const auto settings = [&] (const Frame& f)
        {
            OscillatorFrame s;
            s.increment = juce::jlimit (1.0e-6, 0.45, b.tuning * std::exp2 (item (f, o, fr::pitch) / 12.0) / sampleRate) / os;
            s.detune = item (f, o, fr::detune); s.spread = item (f, o, fr::spread); s.width = item (f, o, fr::width);
            s.sub = item (f, o, fr::sub);       s.noise = item (f, o, fr::noise);   s.drift = item (f, o, fr::drift);
            s.drive = item (f, o, fr::drive);
            s.position = item (f, o, fr::position); s.spectrum = item (f, o, fr::spectrum); s.warp = item (f, o, fr::warp);
            auto& g = s.granular;
            g.position = item (f, o, fr::grPosition);        g.speed = item (f, o, fr::grSpeed);
            g.seconds = std::exp2 (item (f, o, fr::grSize)); g.density = std::exp2 (item (f, o, fr::grDensity));
            g.positionRandom = item (f, o, fr::grPosRandom); g.pitch = item (f, o, fr::grPitch);
            g.pitchRandom = item (f, o, fr::grPitchRandom);  g.scatter = item (f, o, fr::grScatter);
            g.spread = item (f, o, fr::grSpread);            g.shape = item (f, o, fr::grShape);
            auto& r = s.resonator;
            r.excitation = item (f, o, fr::rsExcitation); r.hardness = item (f, o, fr::rsHardness);
            r.position = item (f, o, fr::rsPosition);     r.resonance = item (f, o, fr::rsResonance);
            r.seconds = std::exp2 (item (f, o, fr::rsDecay)); r.damping = item (f, o, fr::rsDamping);
            r.material = item (f, o, fr::rsMaterial);     r.inharmonicity = item (f, o, fr::rsInharmonicity);
            r.density = item (f, o, fr::rsDensity);       r.spread = item (f, o, fr::rsSpread);
            r.feedback = item (f, o, fr::rsFeedback);
            s.fm.depth = item (f, o, fr::fmDepth);        s.fm.feedback = item (f, o, fr::fmFeedback);
            s.fm.time = std::exp2 (item (f, o, fr::fmTime)); s.fm.spread = item (f, o, fr::fmSpread);
            for (int k = 0; k < kNumOperators; ++k) s.fm.level[k] = item (f, o, fr::fmLevel1 + k);
            return s;
        };
        const auto& p = v.osc[o];
        const OscillatorFrame first = settings (from), last = settings (to);
        OscillatorBlock block { first, last, asInt (p[osc::wave]), active.shaper[o], granted[o], os, n };
        block.table = layer.tables[o];
        block.previousTable = layer.previousTables[o];
        block.warp = active.warp[o];
        block.steppedFrames = p[osc::frameSteps] > 0.5f;
        block.samples = layer.samples[o];
        block.previousSamples = layer.previousSamples[o];
        block.key = sounding.key;
        block.tempo = b.tempo;
        block.grainsLeft = b.grainsLeft;
        block.grainMode = static_cast<GrainMode> (active.grainMode[o]);
        block.grainWindow = static_cast<GrainWindow> (asInt (p[osc::grWindow]));
        block.grainStereo = static_cast<GrainStereo> (asInt (p[osc::grStereo]));
        block.grainSync = static_cast<GrainSync> (asInt (p[osc::grSync]));
        block.freeze = p[osc::grFreeze] > 0.5f;
        block.reverse = p[osc::grReverse] > 0.5f;
        block.resonatorModel = static_cast<ResonatorModel> (active.resonator[o]);
        block.exciter = static_cast<Exciter> (asInt (p[osc::rsExciter]));
        block.modesLeft = b.modesLeft;
        block.patch = layer.patches + o;
        block.released = amp.isReleasing();
        block.velocity = sounding.velocity;
        engine (o).beginBlock (block);
    }

    // Links run in oscillator order. Only cross modulation has a loop, so only it is cut into
    // short pieces: its return path is kCrossDelay rendered samples late (about 0.02 ms).
    float phaseIn[kMaxOver], frequencyIn[kMaxOver], audioIn[kMaxOver];
    for (int pos = 0, stride = 0; pos < n; pos += stride)
    {
        stride = cross ? juce::jmin (kCrossDelay, n - pos) : n;
        for (int o = 0; o < kNumOscs; ++o)
        {
            if (! needed[o]) continue;
            OscillatorInputs in;
            for (int k = 0; k < kNumLinks; ++k)
            {
                const auto mode = static_cast<LinkMode> (active.linkMode[k]);
                const auto amount = [&] (int i) { const float a = lerp (from[(size_t) (fr::link + k)], to[(size_t) (fr::link + k)], static_cast<float> (pos + i + 1) * step); return a * a; };
                const auto accumulate = [&] (const float*& slot, float* buffer, auto value)
                {
                    if (slot == nullptr) { std::fill_n (buffer, stride, 0.0f); slot = buffer; }
                    for (int i = 0; i < stride; ++i) buffer[i] += value (i);
                };
                if (kLinks[k].from == o && mode == LinkMode::cross) // the return path, one sample late
                    accumulate (in.phase, phaseIn, [&] (int i) { return 0.5f * amount (i) * crossFeedback[k][(size_t) i]; });
                if (kLinks[k].to != o || mode == LinkMode::off) continue;

                const int s = kLinks[k].from;
                const auto driver = [&] (int i) { return 0.5f * (oscL[s][pos + i] + oscR[s][pos + i]); };
                if (mode == LinkMode::pm)    accumulate (in.phase, phaseIn, [&] (int i) { return amount (i) * driver (i); });
                if (mode == LinkMode::cross) accumulate (in.phase, phaseIn, [&] (int i) { return 0.5f * amount (i) * driver (i); });
                if (mode == LinkMode::fm)    accumulate (in.frequency, frequencyIn, [&] (int i) { return 6.0f * amount (i) * driver (i); });
                if (mode == LinkMode::feed)  accumulate (in.audio, audioIn, [&] (int i) { return amount (i) * driver (i); });
                if (mode == LinkMode::sync)  in.sync = syncs[s] + pos;
            }

            bool drivesSync = false;
            for (int k = 0; k < kNumLinks; ++k)
                drivesSync = drivesSync || (kLinks[k].from == o && static_cast<LinkMode> (active.linkMode[k]) == LinkMode::sync);
            engine (o).process (in, oscL[o] + pos, oscR[o] + pos, drivesSync ? syncs[o] + pos : nullptr, stride);

            for (int k = 0; k < kNumLinks; ++k)
            {
                if (kLinks[k].to != o) continue;
                const auto mode = static_cast<LinkMode> (active.linkMode[k]);
                if (mode == LinkMode::ring)
                    for (int i = pos; i < pos + stride; ++i)
                    {
                        const int s = kLinks[k].from;
                        const float a = lerp (from[(size_t) (fr::link + k)], to[(size_t) (fr::link + k)], static_cast<float> (i + 1) * step);
                        const float m = 1.0f - a + a * 0.5f * (oscL[s][i] + oscR[s][i]);
                        oscL[o][i] *= m;
                        oscR[o][i] *= m;
                    }
                if (mode == LinkMode::cross)
                    for (int i = 0; i < stride; ++i) crossFeedback[k][(size_t) i] = 0.5f * (oscL[o][pos + i] + oscR[o][pos + i]);
            }
        }
    }

    for (int bus = 0; bus < 2; ++bus)
    {
        busUsed[bus] = bus == 0;
        for (int o = 0; o < kNumOscs; ++o) busUsed[bus] = busUsed[bus] || active.output[o] == bus;
        if (! busUsed[bus]) continue;
        std::fill_n (busL[bus], n, 0.0f);
        std::fill_n (busR[bus], n, 0.0f);
    }
    for (int o = 0; o < kNumOscs; ++o)
    {
        const float level0 = item (from, o, fr::level), level1 = item (to, o, fr::level);
        if (level0 <= 0.0f && level1 <= 0.0f) continue;
        const auto angle = [&] (const Frame& f) { return (item (f, o, fr::pan) + 1.0f) * juce::MathConstants<float>::pi * 0.25f; }; // equal power
        const float a0 = angle (from), a1 = angle (to);
        const float l0 = level0 * std::cos (a0), l1 = level1 * std::cos (a1), r0 = level0 * std::sin (a0), r1 = level1 * std::sin (a1);
        if (active.shaper[o] != 0) // a 3 Hz high-pass here, after the links, which may rely on the shaped wave as it is
        {
            const auto amount = static_cast<float> (6.2831853 * 3.0 / (sampleRate * os));
            for (int i = 0; i < n; ++i)
            {
                oscL[o][i] -= offsetL[o];
                oscR[o][i] -= offsetR[o];
                offsetL[o] += amount * oscL[o][i];
                offsetR[o] += amount * oscR[o][i];
            }
        }
        auto* left = busL[active.output[o]];
        auto* right = busR[active.output[o]];
        for (int i = 0; i < n; ++i)
        {
            const float t = static_cast<float> (i + 1) * step;
            left[i] += oscL[o][i] * lerp (l0, l1, t);
            right[i] += oscR[o][i] * lerp (r0, r1, t);
        }
    }
    // The level before the filters, as a modulation source: quick to rise, slower to fall.
    float loudest = 0.0f;
    for (int i = 0; i < n; ++i) loudest = juce::jmax (loudest, std::abs (busL[0][i]), std::abs (busR[0][i]));
    loudest = juce::jmin (1.0f, loudest);
    follow += (loudest - follow) * (1.0f - std::exp (-static_cast<float> (count / sampleRate) / (loudest > follow ? 0.005f : 0.08f)));

    if (active.filterOversampled) renderFilters (from, to, n, sampleRate * os);
    if (os > 1)
        for (int bus = 0; bus < 2; ++bus)
            if (busUsed[bus])
            {
                busDecimators[bus * 2].process (busL[bus], count, os);
                busDecimators[bus * 2 + 1].process (busR[bus], count, os);
            }
    if (! active.filterOversampled) renderFilters (from, to, count, sampleRate);
}

void Voice::renderFilters (const Frame& from, const Frame& to, int n, double rate) noexcept
{
    FilterModel models[kNumFilters];
    FilterFrame a[kNumFilters], b[kNumFilters];
    for (int k = 0; k < kNumFilters; ++k)
    {
        models[k] = static_cast<FilterModel> (active.filterModel[k]);
        if (models[k] == FilterModel::off) continue;
        const auto settings = [&] (const Frame& f)
        {
            const auto x = [&] (int item) { return f[(size_t) fr::filter (k, item)]; };
            const auto gain = [] (float db) { return juce::exactlyEqual (db, 0.0f) ? 1.0f : std::exp2 (db / 6.0205999f); };
            const float octaves = x (fr::cutoff) + x (fr::keyTrack) * static_cast<float> (sounding.key - 60) / 12.0f;
            return FilterFrame { std::exp2 (juce::jlimit (3.0f, 16.0f, octaves)), x (fr::resonance), x (fr::filterDrive), x (fr::morph), gain (x (fr::input)), gain (x (fr::output)) };
        };
        a[k] = settings (from);
        b[k] = settings (to);
    }
    filters.process (models, static_cast<FilterRouting> (active.filterRouting), a, b, rate, busL[0], busR[0], n);
}
}
