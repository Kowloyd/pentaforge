#include "FmMatrixEngine.h"
#include "../VirtualAnalog/BandlimitedTables.h"
#include "../Wavetable/WavetableBank.h"

namespace penta
{
namespace
{
/** A straight line between table points is exact to -130 dB for a sine of this size. */
inline float sineAt (const float* table, std::uint32_t phase) noexcept
{
    const float* p = table + (phase >> 20);
    return p[0] + (p[1] - p[0]) * static_cast<float> (static_cast<std::int32_t> (phase & 0xfffffu)) * (1.0f / 1048576.0f);
}
}

void FmMatrixEngine::prepare (double rate)
{
    sampleRate = rate;
    for (auto& o : ops) o.envelope.prepare (rate);
}

void FmMatrixEngine::noteOn (float phase, unsigned seed) noexcept
{
    rng = seed * 2654435761u | 1u;
    startPhase = phase;
    colour.noteOn (phase);
    for (auto& o : ops)
    {
        o.envelope.reset();
        o.envelope.noteOn();
        o.before = 0.0f;
    }
    for (auto& x : signal) std::fill_n (x, kLate, 0.0f);
    basePhase = 0;
    fresh = true;
}

/** Follows a replaced table or sample. While the old one is still alive, operators that use it
    fade out over one block and come back with the new one in the next. */
void FmMatrixEngine::chooseMedia (const OscillatorBlock& b) noexcept
{
    const std::uint64_t wantedID = b.samples != nullptr ? b.samples->id : 0;
    changeAfterBlock = false;
    float target = 1.0f;
    if (fresh || table != b.table || mapID != wantedID)
    {
        const bool tableAlive = table == b.table || table == b.previousTable;
        const bool mapAlive = mapID == wantedID || (b.previousSamples != nullptr && b.previousSamples->id == mapID);
        nextTable = b.table;
        nextMap = b.samples;
        if (! fresh && tableAlive && mapAlive) { changeAfterBlock = true; target = 0.0f; }
        else
        {
            table = b.table;
            mapID = wantedID;
            zone = b.samples != nullptr ? b.samples->find (b.key) : nullptr;
            for (auto& o : ops) o.samplePosition = zone != nullptr ? zone->start : 0.0;
            mediaLevel = fresh ? 1.0f : 0.0f;
        }
    }
    media.set (mediaLevel, target, 1.0f / static_cast<float> (b.numSamples));
    mediaLevel = target;
}

void FmMatrixEngine::beginBlock (const OscillatorBlock& b) noexcept
{
    const auto& patch = *b.patch;
    const auto &first = b.start.fm, &last = b.end.fm;
    const float perSample = 1.0f / static_cast<float> (b.numSamples);
    const int samples = std::max (1, b.numSamples / b.oversampling);
    const auto smoothing = static_cast<float> (1.0 - std::exp (-samples / (0.005 * sampleRate)));
    colour.beginBlock (b, perSample);
    key = b.key;
    baseIncrement = b.end.increment;
    subIncrement = 0.5 * b.start.increment;
    blockLeft = b.numSamples;
    chooseMedia (b);
    position.set (b.start.position, b.end.position, perSample);

    // Connections glide to their new strength; what is silent at both ends costs nothing.
    for (int to = 0; to < kNumOperators; ++to)
    {
        numConnections[to] = 0;
        for (int from = 0; from < kNumOperators; ++from)
        {
            auto& now = amounts[from][to];
            const auto wantedType = static_cast<FmLink> (static_cast<int> (patch.type[from][to]));
            if (now < 1.0e-3f || fresh) types[from][to] = wantedType;
            const FmLink type = types[from][to];
            const float a = patch.amount[from][to];
            float target = type != wantedType ? 0.0f : a * a;           // fine control at the low end
            if (type == FmLink::am || type == FmLink::ring) target = type != wantedType ? 0.0f : a;
            const float before = fresh ? target : now;
            now = fresh ? target : now + smoothing * (target - now);
            if (now < 1.0e-5f && target <= 0.0f) now = 0.0f;
            if (before <= 0.0f && now <= 0.0f) continue;

            float scale0 = 1.0f, scale1 = 1.0f;
            if (from == to)                { scale0 = 0.4f * first.feedback; scale1 = 0.4f * last.feedback; }
            else if (type == FmLink::pm)   { scale0 = 2.0f * first.depth;    scale1 = 2.0f * last.depth; }   // cycles: a modulation index of up to 12
            else if (type == FmLink::fm)   { scale0 = 8.0f * first.depth;    scale1 = 8.0f * last.depth; }
            else                           { scale0 = std::min (1.0f, first.depth); scale1 = std::min (1.0f, last.depth); }
            auto& c = connections[to][numConnections[to]++];
            c.from = from;
            c.type = type;
            c.amount.set (before * scale0, now * scale1, perSample);
        }
    }

    float power = 0.0f;
    for (const auto& o : patch.op) power += o.output * o.output;
    const float wantedNormal = 1.0f / std::sqrt (std::max (1.0f, power));
    normal = fresh ? wantedNormal : normal + smoothing * (wantedNormal - normal);

    // Only operators with a way to the output are calculated.
    for (int k = 0; k < kNumOperators; ++k) ops[k].used = patch.op[k].output > 0.0f || ops[k].heard > 1.0e-5f;
    for (int pass = 0; pass < kNumOperators; ++pass)
        for (int to = 0; to < kNumOperators; ++to)
            if (ops[to].used)
                for (int c = 0; c < numConnections[to]; ++c) ops[connections[to][c].from].used = true;

    for (int k = 0; k < kNumOperators; ++k) if (! ops[k].used) { std::fill_n (signal[k], kLate, 0.0f); ops[k].before = 0.0f; }
    findOrder();

    const auto& tables = BandlimitedTables::get();
    int carrier = 0;
    for (int k = 0; k < kNumOperators; ++k)
    {
        auto& o = ops[k];
        const auto& p = patch.op[k];
        if (fresh)
        {
            o.phase = toPhase (startPhase + p.phase);
            o.wave = static_cast<FmWave> (static_cast<int> (p.wave));
            o.heard = p.output;
        }
        // Envelopes move at the pace of the blocks, in straight lines between them.
        const float env0 = o.envelope.getLevel();
        if (b.released) o.envelope.noteOff();
        o.envelope.update ({ p.attack * last.time, p.decay * last.time, p.sustain, p.release * last.time });
        for (int i = 0; i < samples; ++i) o.envelope.next();
        const float env1 = o.envelope.getLevel();

        // A new wave waits until the old one has faded, one block long.
        const auto wantedWave = static_cast<FmWave> (static_cast<int> (p.wave));
        const float velocity = 1.0f - p.velocity * (1.0f - b.velocity);
        float gain1 = env1 * last.level[k] * velocity;
        const float gain0 = fresh ? env0 * first.level[k] * velocity : o.reached;
        if (wantedWave != o.wave)
        {
            if (gain0 <= 1.0e-4f) o.wave = wantedWave;
            else gain1 = 0.0f;
        }
        o.gain.set (gain0, gain1, perSample);
        o.reached = gain1;

        const float heard0 = o.heard * normal;
        o.heard = fresh ? p.output : o.heard + smoothing * (p.output - o.heard);
        if (o.heard < 1.0e-5f && p.output <= 0.0f) o.heard = 0.0f;
        const float heard1 = o.heard * normal;
        float side = 0.0f;
        if (p.output > 0.0f) side = carrier++ == 0 ? 0.0f : (carrier % 2 ? 1.0f : -1.0f); // the first in the middle, the others to alternate sides
        const auto pan = [side] (float spread, float sign) { return 1.0f - std::max (0.0f, sign * side * spread); };
        o.heardL.set (heard0 * pan (first.spread, 1.0f), heard1 * pan (last.spread, 1.0f), perSample);
        o.heardR.set (heard0 * pan (first.spread, -1.0f), heard1 * pan (last.spread, -1.0f), perSample);

        o.increment = std::min (0.49, b.end.increment * p.ratio * std::exp2 (p.fine / 1200.0f));
        const double projectIncrement = o.increment * b.oversampling;
        o.level = o.wave == FmWave::wavetable ? WavetableBank::levelFor (projectIncrement) : tables.levelFor (projectIncrement);
        if (zone != nullptr)
        {
            const double rootHz = 440.0 * std::exp2 ((zone->root - 69 - zone->tune * 0.01) / 12.0);
            o.period = zone->audio->sampleRate / rootHz;
            if (o.wave == FmWave::sample) o.level = zone->audio->levelFor (o.increment * o.period);
        }
    }
    fresh = false;
}

void FmMatrixEngine::findOrder() noexcept
{
    unsigned needs[kNumOperators] {}; // bit k: needs operator k, directly or through others
    for (int k = 0; k < kNumOperators; ++k)
        if (ops[k].used) for (int c = 0; c < numConnections[k]; ++c) needs[k] |= 1u << connections[k][c].from;
    for (int via = 0; via < kNumOperators; ++via)
        for (auto& n : needs) if (n >> via & 1u) n |= needs[via];

    unsigned done = 0;
    int count = 0;
    numGroups = 0;
    const auto place = [&] (int k) { order[count++] = k; done |= 1u << k; };
    for (int pass = 0; pass < kNumOperators; ++pass)
        for (int k = kNumOperators; --k >= 0;)
        {
            if (! ops[k].used || (done >> k & 1u)) continue;
            unsigned group = 1u << k;
            for (int other = 0; other < kNumOperators; ++other)
                if ((needs[k] >> other & 1u) && (needs[other] >> k & 1u)) group |= 1u << other;
            if ((needs[k] & ~group & ~done) != 0) continue; // something has to come first
            for (int member = kNumOperators; --member >= 0;) if (group >> member & 1u) place (member);
            groupEnd[numGroups++] = count;
        }
}

/** The part all waves share: phase, sync and feedback. `wave (phase, i)` gives one value. */
template <int Fixed, typename Wave>
void FmMatrixEngine::runWave (Operator& o, float* out, const OscillatorInputs& in, int begin, int length, const Ramp* feedback, bool bent, bool strong, Wave wave) noexcept
{
    const int n = Fixed > 0 ? Fixed : length;
    const std::uint32_t step = toPhase (o.increment);
    const float increment = static_cast<float> (o.increment);
    std::uint32_t phase = o.phase;
    float last = out[begin - 1], before = o.before;
    if (feedback == nullptr && in.sync == nullptr) // no sample needs the one before
    {
        std::uint32_t places[static_cast<size_t> (Fixed > 0 ? Fixed : kMaxBlock)];
        if (bent) for (int j = 0; j < n; ++j) { places[j] = phase + toPhase (offsets[begin + j]); phase += step + toPhase (increment * bends[begin + j]); }
        else { for (int j = 0; j < n; ++j) places[j] = phase + static_cast<std::uint32_t> (j) * step + toPhase (offsets[begin + j]); phase += static_cast<std::uint32_t> (n) * step; }
        const Ramp gain = o.gain;
        if (strong) for (int j = 0; j < n; ++j) out[begin + j] = wave (places[j], begin + j) * strengths[begin + j] * gain.at (j);
        else        for (int j = 0; j < n; ++j) out[begin + j] = wave (places[j], begin + j) * gain.at (j);
        o.phase = phase;
        o.before = n > 1 ? out[begin + n - 2] : last;
        return;
    }
    for (int i = begin; i < begin + n; ++i)
    {
        if (in.sync != nullptr && in.sync[i] >= 0.0f) phase = toPhase (startPhase);
        float offset = offsets[i];
        if (feedback != nullptr) offset += feedback->at (i - begin) * 0.5f * (last + before); // averaging keeps strong feedback from turning into noise
        const float value = wave (phase + toPhase (offset), i) * (strong ? strengths[i] : 1.0f) * o.gain.at (i - begin);
        phase += bent ? step + toPhase (increment * bends[i]) : step;
        before = last;
        out[i] = last = value;
    }
    o.phase = phase;
    o.before = before;
}

template <int Fixed>
void FmMatrixEngine::run (int index, const OscillatorInputs& in, int begin, int length) noexcept
{
    auto& o = ops[index];
    const int n = Fixed > 0 ? Fixed : length;
    float* out = signal[index] + kLate;
    float *offset = offsets + begin, *bend = bends + begin, *strength = strengths + begin;
    bool bent = in.frequency != nullptr, strong = false;
    Ramp* feedback = nullptr;
    if (in.phase != nullptr) std::copy_n (in.phase + begin, n, offset);
    else                     std::fill_n (offset, n, 0.0f);
    if (bent) std::copy_n (in.frequency + begin, n, bend);
    else      std::fill_n (bend, n, 0.0f);

    for (int c = 0; c < numConnections[index]; ++c)
    {
        auto& link = connections[index][c];
        if (link.from == index) { feedback = &link.amount; continue; }
        const float* source = signal[link.from] + (link.from > index ? kLate : 0) + begin; // a lower operator is heard late
        const Ramp a = link.amount;
        if (! strong && (link.type == FmLink::am || link.type == FmLink::ring)) { std::fill_n (strength, n, 1.0f); strong = true; }
        switch (link.type)
        {
            case FmLink::pm:   for (int j = 0; j < n; ++j) offset[j] += a.at (j) * source[j]; break;
            case FmLink::fm:   for (int j = 0; j < n; ++j) bend[j] += a.at (j) * source[j]; bent = true; break;
            case FmLink::am:   for (int j = 0; j < n; ++j) strength[j] *= 1.0f + a.at (j) * 0.5f * (source[j] - 1.0f); break;
            case FmLink::ring: for (int j = 0; j < n; ++j) strength[j] *= 1.0f + a.at (j) * (source[j] - 1.0f); break;
        }
        link.amount.skip (n);
    }

    const auto& tables = BandlimitedTables::get();
    const float* sine = tables.sine();
    const auto go = [&] (auto wave) { runWave<Fixed> (o, out, in, begin, n, feedback, bent, strong, wave); };
    switch (o.wave)
    {
        case FmWave::sine:     go ([sine] (std::uint32_t p, int) { return sineAt (sine, p); }); break;
        case FmWave::triangle: go ([t = tables.triangle (o.level)] (std::uint32_t p, int) { return BandlimitedTables::read (t, p); }); break;
        case FmWave::saw:      go ([t = tables.saw (o.level)] (std::uint32_t p, int) { return BandlimitedTables::read (t, p); }); break;
        case FmWave::square:   go ([t = tables.saw (o.level)] (std::uint32_t p, int) { return BandlimitedTables::read (t, p) - BandlimitedTables::read (t, p + 0x80000000u); }); break;
        case FmWave::half:     go ([sine] (std::uint32_t p, int) { return 1.4f * (std::max (0.0f, sineAt (sine, p)) - 0.31830989f); }); break; // without the constant part
        case FmWave::twice:    go ([sine] (std::uint32_t p, int) { return 1.5f * (std::abs (sineAt (sine, p)) - 0.63661977f); }); break;
        case FmWave::wavetable:
            if (table == nullptr) go ([] (std::uint32_t, int) { return 0.0f; });
            else go ([this, &o] (std::uint32_t p, int i)
            {
                const float place = std::clamp (position.at (i), 0.0f, 1.0f) * static_cast<float> (table->numFrames() - 1);
                const int frame = static_cast<int> (place);
                return media.at (i) * table->read (o.level, frame, place - static_cast<float> (frame), p);
            });
            break;
        case FmWave::sample:
        {
            // A sample has a place of its own rather than a phase in a cycle.
            float last = out[begin - 1];
            for (int i = begin; i < begin + n; ++i)
            {
                float value = 0.0f;
                if (zone != nullptr)
                {
                    if (in.sync != nullptr && in.sync[i] >= 0.0f) o.samplePosition = zone->start;
                    float place = offsets[i];
                    if (feedback != nullptr) place += feedback->at (i - begin) * 0.5f * (last + o.before);
                    value = media.at (i) * zone->audio->read (o.level, 0, o.samplePosition + place * o.period) * (strong ? strengths[i] : 1.0f) * o.gain.at (i - begin);
                    const double low = zone->loop ? zone->loopStart : zone->start, high = zone->loop ? zone->loopEnd : zone->end;
                    o.samplePosition += o.increment * (1.0 + bends[i]) * o.period;
                    if (o.samplePosition >= high || o.samplePosition < zone->start) o.samplePosition = low + std::fmod (std::abs (o.samplePosition - low), high - low);
                }
                o.before = last;
                out[i] = last = value;
            }
            break;
        }
    }
    o.gain.skip (n);
    if (feedback != nullptr) feedback->skip (n);
}

void FmMatrixEngine::process (const OscillatorInputs& in, float* left, float* right, float* syncOut, int n) noexcept
{
    // Operators outside loops are calculated one by one, which is much faster; those in a loop take turns in short runs.
    for (int g = 0, first = 0; g < numGroups; first = groupEnd[g++])
    {
        if (groupEnd[g] - first == 1) { run<0> (order[first], in, 0, n); continue; }
        for (int i = 0; i < n; i += kLate)
            for (int k = first; k < groupEnd[g]; ++k)
                if (n - i >= kLate) run<kLate> (order[k], in, i, kLate);
                else run<0> (order[k], in, i, n - i);
    }

    std::fill_n (left, n, 0.0f);
    std::fill_n (right, n, 0.0f);
    for (int k = 0; k < kNumOperators; ++k)
    {
        auto& o = ops[k];
        if (! o.used) continue;
        const float* x = signal[k] + kLate;
        if (! o.heardL.silent() || ! o.heardR.silent())
            for (int i = 0; i < n; ++i) { left[i] += x[i] * o.heardL.at (i); right[i] += x[i] * o.heardR.at (i); }
        o.heardL.skip (n);
        o.heardR.skip (n);
        std::copy (signal[k] + n, signal[k] + n + kLate, signal[k]);
    }

    const std::uint32_t baseStep = toPhase (baseIncrement);
    for (int i = 0; i < n; ++i)
    {
        if (in.sync != nullptr && in.sync[i] >= 0.0f) basePhase = 0; // every operator starts again together
        basePhase += baseStep;
        if (syncOut != nullptr) syncOut[i] = basePhase < baseStep ? std::min (1.0f, static_cast<float> (basePhase) / static_cast<float> (std::max (1u, baseStep))) : -1.0f;
    }
    media.skip (n);
    position.skip (n);
    colour.process (left, right, n, subIncrement, false, rng, in.audio);

    blockLeft -= n;
    if (blockLeft <= 0 && changeAfterBlock)
    {
        table = nextTable;
        mapID = nextMap != nullptr ? nextMap->id : 0;
        zone = nextMap != nullptr ? nextMap->find (key) : nullptr;
        for (auto& o : ops) o.samplePosition = zone != nullptr ? zone->start : 0.0;
        mediaLevel = 0.0f;
        changeAfterBlock = false;
    }
}

void FmMatrixEngine::preview (const FmPatch& patch, const OscillatorFrame::Fm& settings, float position, const WavetableBank* bank, const SampleMap* map, float* out, int length)
{
    auto engine = std::make_unique<FmMatrixEngine>();
    FmPatch steady (patch);
    for (auto& o : steady.op) { o.attack = 0.001f; o.sustain = 1.0f; o.velocity = 0.0f; }
    OscillatorFrame f;
    f.increment = 2.0 / length;
    f.position = position;
    f.fm = settings;
    f.fm.time = 1.0f;
    f.fm.spread = 0.0f;
    OscillatorBlock b { f, f, 0, 0, 1, 1, kChunkSize };
    b.patch = &steady;
    b.table = bank;
    b.samples = map;
    engine->prepare (1000.0); // the attack is then over within the first samples
    engine->noteOn (0.0f, 1);
    std::vector<float> left (kChunkSize), right (kChunkSize), all;
    while (static_cast<int> (all.size()) < 5 * length) // a few cycles first, so that feedback settles
    {
        engine->beginBlock (b);
        engine->process ({}, left.data(), right.data(), nullptr, kChunkSize);
        all.insert (all.end(), left.begin(), left.end());
    }
    std::copy_n (all.begin() + 4 * length, length, out);
}
}
