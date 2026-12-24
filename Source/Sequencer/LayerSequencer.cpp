#include "LayerSequencer.h"
#include <cmath>

namespace penta
{
namespace
{
int asInt (float v) noexcept { return static_cast<int> (v + (v < 0.0f ? -0.5f : 0.5f)); }
double beatsOf (float choice) noexcept { return kStepBeats[std::clamp (asInt (choice), 0, kNumStepLengths - 1)]; }
std::int64_t wrap (std::int64_t x, std::int64_t n) noexcept { return ((x % n) + n) % n; }
}

void LayerSequencer::prepare (double sampleRate, int l, NoteSink& s) noexcept
{
    rate = sampleRate;
    layer = l;
    sink = &s;
    rng = 0x9e3779b9u + static_cast<std::uint32_t> (l) * 77777u;
    reset();
}

void LayerSequencer::reset() noexcept
{
    numKeys = numStarts = numSounding = 0;
    arp = {};
    seq = {};
    beat = 0.0;
    locked = taking = false;
    lastPitch = -1.0f;
    for (auto& p : pedals) p = false;
    for (int i = 0; i < kNumLanes; ++i) laneNow[i] = laneTarget[i] = 0.0f;
}

void LayerSequencer::beginBlock (const LayerValues& v, const SeqPattern& p, double hostTempo, double songBeat, bool playing, bool enabled) noexcept
{
    values = &v;
    pattern = &p;
    enabledNow = enabled;
    const bool host = v.clock[clk::source] < 0.5f;
    tempo = host ? hostTempo : static_cast<double> (v.clock[clk::tempo]);
    beatsPerSample = tempo / 60.0 / rate;

    const bool nowLocked = host && playing;
    if (nowLocked != locked || (nowLocked && std::abs (songBeat - beat) > 0.02)) // the song started, stopped or jumped
    {
        stopAll();
        locked = nowLocked;
        arp.active = seq.active = false; // begins again on the new grid
        if (locked) beat = songBeat;
    }
    else if (locked) beat = songBeat; // removes rounding errors

    const bool nowTaking = enabled && (v.arp[arp::on] > 0.5f || asInt (v.seq[seq::mode]) == static_cast<int> (SeqMode::notes));
    if (nowTaking != taking)
    {
        taking = nowTaking;
        stopAll();
        numKeys = 0;
        arp.active = seq.active = false;
    }
    if (asInt (v.arp[arp::latch]) == static_cast<int> (Latch::off) || ! taking)
        for (int i = numKeys; --i >= 0;)
            if (! keys[i].down && ! keys[i].pedalled) removeKey (i);

    changeLength (arp, beatsOf (v.arp[arp::rate]));
    changeLength (seq, beatsOf (v.seq[seq::rate]));
    updateTracks();
}

//==============================================================================
void LayerSequencer::removeKey (int index) noexcept
{
    for (int i = index; i + 1 < numKeys; ++i) keys[i] = keys[i + 1];
    --numKeys;
}

void LayerSequencer::keyDown (int key, int channel, float velocity) noexcept
{
    const auto latch = values != nullptr && taking ? static_cast<Latch> (asInt (values->arp[arp::latch])) : Latch::off;
    bool anyDown = false;
    for (int i = 0; i < numKeys; ++i) anyDown = anyDown || keys[i].down;
    if (latch == Latch::latch && ! anyDown) numKeys = 0; // a new chord replaces the old one
    for (int i = 0; i < numKeys; ++i)
        if (keys[i].key == key)
        {
            if (latch == Latch::hold && ! keys[i].down) { removeKey (i); updateTracks(); return; } // a second press takes a held key out
            keys[i].down = true;
            keys[i].pedalled = false;
            keys[i].velocity = velocity;
            keys[i].channel = channel;
            keys[i].order = ++keyCounter;
            return;
        }
    if (numKeys >= kMaxKeys) return;
    keys[numKeys++] = { key, channel, velocity, true, false, ++keyCounter };
    updateTracks();
}

void LayerSequencer::keyUp (int key, int channel) noexcept
{
    const bool keeps = values != nullptr && taking && asInt (values->arp[arp::latch]) != static_cast<int> (Latch::off);
    for (int i = numKeys; --i >= 0;)
        if (keys[i].key == key && keys[i].channel == channel && keys[i].down)
        {
            keys[i].down = false;
            if (pedalDown (channel)) keys[i].pedalled = true;
            else if (! keeps) removeKey (i);
        }
    updateTracks();
}

void LayerSequencer::pedal (int channel, bool down) noexcept
{
    pedals[std::clamp (channel, 1, kNumMidiChannels) - 1] = down;
    if (down) return;
    const bool keeps = values != nullptr && taking && asInt (values->arp[arp::latch]) != static_cast<int> (Latch::off);
    for (int i = numKeys; --i >= 0;)
        if (keys[i].channel == channel && keys[i].pedalled)
        {
            keys[i].pedalled = false;
            if (! keeps && ! keys[i].down) removeKey (i);
        }
    updateTracks();
}

void LayerSequencer::releaseKeys (int channel) noexcept
{
    for (int i = numKeys; --i >= 0;) if (channel == 0 || keys[i].channel == channel) removeKey (i);
    stopAll();
    updateTracks();
}

//==============================================================================
void LayerSequencer::start (Track& t, double length) noexcept
{
    t.active = true;
    t.length = length;
    t.count = 0;
    if (locked)
    {
        // On the song's grid. A key that is only slightly late still gets the step it was meant for.
        auto step = static_cast<std::int64_t> (std::floor (beat / length + 1.0e-6));
        if (beat - static_cast<double> (step) * length > 0.15 * length) ++step;
        t.origin = 0.0;
        t.next = step;
    }
    else
    {
        t.origin = beat;
        t.next = 0;
    }
}

void LayerSequencer::changeLength (Track& t, double length) noexcept
{
    if (std::abs (t.length - length) < 1.0e-9) return;
    if (t.active)
    {
        if (locked) t.next = static_cast<std::int64_t> (std::floor (beat / length)) + 1;
        else { t.origin += static_cast<double> (t.next - 1) * t.length; t.next = 1; } // counts on from the last step
    }
    t.length = length;
}

void LayerSequencer::updateTracks() noexcept
{
    if (values == nullptr) return;
    const auto& v = *values;
    const auto mode = static_cast<SeqMode> (asInt (v.seq[seq::mode]));
    const bool song = v.seq[seq::start] > 0.5f;
    const bool wantArp = enabledNow && v.arp[arp::on] > 0.5f && mode != SeqMode::notes && numKeys > 0;
    const bool wantSeq = enabledNow && mode != SeqMode::off && (song ? locked : numKeys > 0);
    if (wantArp && ! arp.active) start (arp, beatsOf (v.arp[arp::rate]));
    if (wantSeq && ! seq.active) { start (seq, beatsOf (v.seq[seq::rate])); lastPitch = -1.0f; }
    if ((! wantArp && arp.active) || (! wantSeq && seq.active)) numStarts = 0; // what sounds may end by itself
    arp.active = wantArp;
    seq.active = wantSeq;
    if (mode == SeqMode::off) for (auto& x : laneTarget) x = 0.0f;
}

void LayerSequencer::add (double at, double length, const GeneratedNote& n) noexcept
{
    if (numStarts < kMaxStarts) starts[numStarts++] = { at, n, length };
}

void LayerSequencer::stopAll() noexcept
{
    if (sink != nullptr) for (int i = 0; i < numSounding; ++i) sink->stopNote (sounding[i].id);
    numSounding = numStarts = 0;
}

void LayerSequencer::fire() noexcept
{
    if (values == nullptr || sink == nullptr) return;
    const double now = beat + epsilon();
    for (int guard = 0; guard < 64; ++guard) // more steps than this cannot be due at once
    {
        if (arp.active && arp.timeOf (arp.next, values->arp[arp::swing]) <= now) { stepArpeggiator(); continue; }
        if (seq.active && seq.timeOf (seq.next, values->seq[seq::swing]) <= now) { stepSequencer(); continue; }
        break;
    }
    for (int i = numSounding; --i >= 0;) // ends come before starts, so a repeated note is a new one
        if (sounding[i].beat <= now)
        {
            sink->stopNote (sounding[i].id);
            sounding[i] = sounding[--numSounding];
        }
    for (int i = 0; i < numStarts;)
    {
        if (starts[i].beat > now) { ++i; continue; }
        if (numSounding < kMaxSounding)
        {
            auto note = starts[i].note;
            if (++idCounter == 0) ++idCounter; // 0 means "played by hand"
            note.id = idCounter * 2u + static_cast<std::uint32_t> (layer); // different in both layers
            sink->startNote (note);
            sounding[numSounding++] = { starts[i].beat + starts[i].length, note.id };
        }
        for (int k = i; k + 1 < numStarts; ++k) starts[k] = starts[k + 1]; // chords keep their order
        --numStarts;
    }
}

int LayerSequencer::samplesToNext (int limit) const noexcept
{
    if (values == nullptr || beatsPerSample <= 0.0) return limit;
    double next = beat + static_cast<double> (limit) * beatsPerSample;
    if (arp.active) next = std::min (next, arp.timeOf (arp.next, values->arp[arp::swing]));
    if (seq.active) next = std::min (next, seq.timeOf (seq.next, values->seq[seq::swing]));
    for (int i = 0; i < numSounding; ++i) next = std::min (next, sounding[i].beat);
    for (int i = 0; i < numStarts; ++i) next = std::min (next, starts[i].beat);
    return std::clamp (static_cast<int> (std::ceil ((next - beat) / beatsPerSample - 0.01)), 1, std::max (1, limit));
}

void LayerSequencer::advance (int n) noexcept
{
    beat += static_cast<double> (n) * beatsPerSample;
    const auto a = static_cast<float> (1.0 - std::exp (-static_cast<double> (n) / (0.0015 * rate)));
    for (int i = 0; i < kNumLanes; ++i) laneNow[i] += a * (laneTarget[i] - laneNow[i]);
}

//==============================================================================
void LayerSequencer::stepArpeggiator() noexcept
{
    const auto* p = values->arp;
    const double at = arp.timeOf (arp.next, p[arp::swing]);
    const auto count = arp.count;
    ++arp.next;
    ++arp.count;
    if (numKeys == 0) return;

    const auto mode = static_cast<ArpMode> (asInt (p[arp::mode]));
    int order[kMaxKeys];
    for (int i = 0; i < numKeys; ++i) order[i] = i;
    for (int i = 1; i < numKeys; ++i) // few keys: insertion sort
        for (int k = i; k > 0; --k)
        {
            const auto &a = keys[order[k - 1]], &b = keys[order[k]];
            const bool wrong = mode == ArpMode::asPlayed ? a.order > b.order : a.key > b.key;
            if (! wrong) break;
            std::swap (order[k - 1], order[k]);
        }

    const int octaves = std::clamp (asInt (p[arp::octaves]), 1, 4), length = numKeys * octaves;
    float strength = 1.0f;
    switch (static_cast<ArpVelocity> (asInt (p[arp::velocity])))
    {
        case ArpVelocity::played:  break;
        case ArpVelocity::accent2: strength = count % 2 == 0 ? 1.0f : 0.55f; break;
        case ArpVelocity::accent3: strength = count % 3 == 0 ? 1.0f : 0.55f; break;
        case ArpVelocity::accent4: strength = count % 4 == 0 ? 1.0f : 0.55f; break;
        case ArpVelocity::rise:    strength = 0.4f + 0.2f * static_cast<float> (count % 4); break;
        case ArpVelocity::fall:    strength = 1.0f - 0.2f * static_cast<float> (count % 4); break;
        case ArpVelocity::random:  strength = 0.4f + 0.6f * chance(); break;
    }
    const int written = asInt (p[arp::length]); // 0: as long as the step
    const double sounds = (written == 0 ? arp.length : beatsOf (static_cast<float> (written - 1))) * static_cast<double> (p[arp::gate]);
    const auto play = [&] (int place, int octave)
    {
        const auto& k = keys[order[place]];
        GeneratedNote n;
        n.layer = layer;
        n.key = std::min (127, k.key + 12 * octave);
        n.channel = k.channel;
        n.velocity = std::clamp (k.velocity * strength, 0.01f, 1.0f);
        add (at, sounds, n);
    };

    if (mode == ArpMode::chord)
    {
        for (int i = 0; i < numKeys; ++i) play (i, static_cast<int> (count % octaves));
        return;
    }
    int place = static_cast<int> (count % length);
    if (mode == ArpMode::down) place = length - 1 - place;
    if (mode == ArpMode::random) place = static_cast<int> (random() % static_cast<std::uint32_t> (length));
    if (mode == ArpMode::upDown && length > 1) // the ends are not repeated
    {
        place = static_cast<int> (count % (2 * length - 2));
        if (place >= length) place = 2 * length - 2 - place;
    }
    play (place % numKeys, place / numKeys);
}

void LayerSequencer::stepSequencer() noexcept
{
    const auto* p = values->seq;
    const double at = seq.timeOf (seq.next, p[seq::swing]);
    const int length = std::clamp (asInt (p[seq::length]), 1, kNumSteps);
    const auto k = p[seq::start] > 0.5f ? seq.next : seq.count; // with the song, the bar decides
    ++seq.next;
    ++seq.count;

    int index = static_cast<int> (wrap (k, length));
    switch (static_cast<SeqDirection> (asInt (p[seq::direction])))
    {
        case SeqDirection::forward:  break;
        case SeqDirection::backward: index = length - 1 - index; break;
        case SeqDirection::pingPong:
            if (length > 1) { index = static_cast<int> (wrap (k, 2 * length - 2)); if (index >= length) index = 2 * length - 2 - index; }
            break;
        case SeqDirection::random:   index = static_cast<int> (random() % static_cast<std::uint32_t> (length)); break;
    }
    shownStep = index;
    for (int i = 0; i < kNumLanes; ++i) laneTarget[i] = pattern->lane[i][index];
    if (asInt (p[seq::mode]) != static_cast<int> (SeqMode::notes)) return;

    const auto& s = pattern->step[index];
    if (s.on < 0.5f || (s.probability < 1.0f && chance() >= s.probability)) return;
    const Key* newest = nullptr;
    for (int i = 0; i < numKeys; ++i) if (newest == nullptr || keys[i].order > newest->order) newest = &keys[i];

    GeneratedNote n;
    n.layer = layer;
    n.key = std::clamp ((newest != nullptr ? newest->key : 60) + asInt (s.note), 0, 127);
    n.channel = newest != nullptr ? newest->channel : 1;
    n.velocity = std::clamp (s.accent > 0.5f ? s.velocity * 1.25f + 0.1f : s.velocity * 0.85f, 0.01f, 1.0f);
    n.fine = s.pitch * 0.01f;
    const float pitch = static_cast<float> (n.key) + n.fine;
    if (s.glide > 0.0f && lastPitch >= 0.0f)
    {
        n.glideFrom = lastPitch - pitch;
        n.glideSeconds = static_cast<float> (static_cast<double> (s.glide) * seq.length * 60.0 / tempo);
    }
    lastPitch = pitch;
    const int repeats = std::clamp (asInt (s.ratchet), 1, 8);
    const double part = seq.length / repeats;
    for (int i = 0; i < repeats; ++i)
    {
        add (at + part * i, part * static_cast<double> (s.gate), n);
        n.glideFrom = n.glideSeconds = 0.0f; // only the first one glides
    }
}
}
