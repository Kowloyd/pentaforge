// MPE, arpeggiator and sequencer. Included by TestMain.cpp, whose helpers it uses.
#pragma once

/** Writes down what a LayerSequencer plays. */
struct Listener final : penta::NoteSink
{
    struct Heard { int key; int start; int end; float velocity; float glide; };
    void startNote (const penta::GeneratedNote& n) noexcept override { ids.push_back (n.id); notes.push_back ({ n.key, now, -1, n.velocity, n.glideFrom }); }
    void stopNote (std::uint32_t id) noexcept override { for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == id) notes[i].end = now; }
    StringArray keys() const { StringArray k; for (auto& n : notes) k.add (String (n.key)); return k; }
    std::vector<std::uint32_t> ids;
    std::vector<Heard> notes;
    int now = 0;
};

/** Runs a sequencer alone at 48 kHz. do_: called before every block with its first sample. */
void runSequencer (penta::LayerSequencer& s, Listener& l, const penta::LayerValues& v, const penta::SeqPattern& p, int samples, const std::function<void (int)>& before, double tempo = 120, double beat = 0, bool playing = false, int block = 480)
{
    for (int pos = 0; pos < samples; pos += block)
    {
        s.beginBlock (v, p, tempo, beat + pos * tempo / 60 / 48000, playing, true);
        l.now = pos;
        before (pos);
        for (int at = 0; at < block;)
        {
            l.now = pos + at;
            s.fire();
            const int n = s.samplesToNext (jmin (32, block - at));
            s.advance (n);
            at += n;
        }
    }
}

void testArpeggiator()
{
    section ("Arpeggiator");
    namespace arp = penta::arp;
    const auto defaults = [] { Rig r; penta::ParameterManager m (r.p.state); penta::ParameterValues v; m.read (v); return v.layers[0]; };
    const auto standard = defaults();
    const auto play = [&] (const std::function<void (penta::LayerValues&)>& change, int samples = 48000, const std::function<void (penta::LayerSequencer&, int)>& hands = {})
    {
        auto v = standard;
        v.arp[arp::on] = 1; // sixteenths at 120: 6000 samples
        change (v);
        auto s = std::make_unique<penta::LayerSequencer>();
        Listener l;
        s->prepare (48000, 0, l);
        const auto pattern = penta::SeqPattern::initial();
        runSequencer (*s, l, v, pattern, samples, [&] (int pos)
        {
            if (hands) { hands (*s, pos); return; }
            if (pos == 0) for (int k : { 64, 60, 67 }) s->keyDown (k, 1, 0.8f);
        });
        return l;
    };
    const auto starts = [] (const Listener& l, int n) { StringArray k; for (int i = 0; i < jmin (n, (int) l.notes.size()); ++i) k.add (String (l.notes[(size_t) i].key)); return k.joinIntoString (" "); };
    {
        const auto l = play ([] (penta::LayerValues&) {});
        bool even = l.notes.size() == 8;
        for (size_t i = 0; i < l.notes.size(); ++i) even = even && std::abs (l.notes[i].start - (int) i * 6000) <= 1;
        check (even && starts (l, 4) == "60 64 67 60", "Up, sixteenths at 120 bpm: " + starts (l, 4) + ", exactly on their samples");
        check (l.notes[0].end - l.notes[0].start == 3600, "gate of 60 % ends a note after " + String (l.notes[0].end - l.notes[0].start) + " samples");
    }
    struct Case { float mode; float octaves; const char* expected; };
    for (const auto& c : { Case { 1, 1, "67 64 60 67" }, Case { 2, 1, "60 64 67 64 60 64" }, Case { 4, 1, "64 60 67 64" }, Case { 0, 2, "60 64 67 72 76 79 60" }, Case { 5, 1, "64 60 67 64 60 67" } })
    {
        const auto l = play ([&] (penta::LayerValues& v) { v.arp[arp::mode] = c.mode; v.arp[arp::octaves] = c.octaves; });
        const auto got = starts (l, StringArray::fromTokens (c.expected, " ", "").size());
        const auto sorted = [] (const String& t) { auto a = StringArray::fromTokens (t, " ", ""); a.sort (true); return a.joinIntoString (" "); };
        check (c.mode == 5 ? sorted (got) == sorted (c.expected) && l.notes[0].start == l.notes[2].start : got == c.expected, "mode " + String (roundToInt (c.mode)) + ": " + got);
    }
    {
        const auto l = play ([] (penta::LayerValues& v) { v.arp[arp::swing] = 0.5f; });
        check (l.notes[1].start == 7500 && l.notes[2].start == 12000, "swing moves every second step (" + String (l.notes[1].start) + ")");
        const auto a = play ([] (penta::LayerValues& v) { v.arp[arp::velocity] = 3; });
        check (a.notes[0].velocity > a.notes[1].velocity && std::abs (a.notes[4].velocity - a.notes[0].velocity) < 1e-6f, "velocity pattern accents every fourth note");
    }
    {
        const auto hands = [] (penta::LayerSequencer& s, int pos) { if (pos == 0) s.keyDown (60, 1, 1); if (pos == 9600) s.keyUp (60, 1); if (pos == 48000) { s.keyDown (72, 1, 1); s.keyUp (72, 1); } };
        const auto off = play ([] (penta::LayerValues&) {}, 96000, hands), latch = play ([] (penta::LayerValues& v) { v.arp[arp::latch] = 2; }, 96000, hands), hold = play ([] (penta::LayerValues& v) { v.arp[arp::latch] = 1; }, 96000, hands);
        check (off.notes.size() <= 3, "it stops with the keys");
        check (latch.notes.back().key == 72 && latch.notes[latch.notes.size() - 2].key == 72 && latch.notes[5].key == 60, "Latch goes on, and a new key replaces the old one");
        const auto end = hold.keys(); check (end[end.size() - 1] != end[end.size() - 2], "Hold adds the new key to the old one");
        bool ended = true; for (auto* l : { &off }) for (auto& n : l->notes) ended = ended && n.end > n.start; check (ended, "every note ends");
    }
    {
        const auto pedal = play ([] (penta::LayerValues&) {}, 96000, [] (penta::LayerSequencer& s, int pos) { if (pos == 0) { s.keyDown (60, 1, 1); s.pedal (1, true); } if (pos == 4800) s.keyUp (60, 1); if (pos == 48000) s.pedal (1, false); });
        check (pedal.notes.size() == 8 || pedal.notes.size() == 9, "the sustain pedal holds the keys (" + String ((int) pedal.notes.size()) + " notes)");
    }
    {
        Rig r;
        r.plain();
        r.set (ids::arp (0, arp::on), 1);
        MidiBuffer m = note (57);
        m.addEvent (MidiMessage::noteOn (1, 64, 1.0f), 0);
        const auto a = r.run (24000, m);
        MidiBuffer up;
        up.addEvent (MidiMessage::noteOff (1, 57), 0);
        up.addEvent (MidiMessage::noteOff (1, 64), 0);
        r.run (48000, up);
        check (peak (a) > 0.05f && peak (r.run (4800)) == 0 && a.getMagnitude (5000, 900) < 0.1f * a.getMagnitude (500, 2500), "in the instrument: notes, gaps between them, and silence afterwards");
    }
}

void testSequencer()
{
    section ("Sequencer");
    namespace seq = penta::seq;
    Rig source;
    penta::ParameterManager manager (source.p.state);
    auto values = std::make_unique<penta::ParameterValues>();
    manager.read (*values);
    auto v = values->layers[0];
    v.seq[seq::mode] = 2; v.seq[seq::length] = 4;
    auto p = penta::SeqPattern::empty();
    for (int i = 0; i < 4; ++i) { p.step[i].on = i == 2 ? 0.0f : 1.0f; p.step[i].note = (float) (i * 2); }
    p.step[1].ratchet = 3; p.step[3].glide = 0.5f; p.step[0].accent = 1;
    const auto play = [&] (const penta::LayerValues& settings, int samples, int key, double beat = 0, bool playing = false)
    {
        auto s = std::make_unique<penta::LayerSequencer>();
        Listener l;
        s->prepare (48000, 0, l);
        runSequencer (*s, l, settings, p, samples, [&] (int pos) { if (pos == 0 && key >= 0) s->keyDown (key, 1, 1); }, 120, beat, playing);
        return l;
    };
    {
        const auto l = play (v, 24000, 62);
        check (l.keys().joinIntoString (" ") == "62 64 64 64 68", "steps follow the key, a ratchet repeats, and a step that is off rests: " + l.keys().joinIntoString (" "));
        check (l.notes[2].start - l.notes[1].start == 2000 && l.notes[4].start == 18000, "in time");
        check (l.notes[0].velocity > l.notes[4].velocity && l.notes[4].glide == -4.0f && l.notes[1].glide == 0.0f, "accent and glide");
    }
    struct Case { float direction; const char* expected; };
    for (const auto& c : { Case { 1, "66 62 60 66" }, Case { 2, "60 62 66 62" } }) // the rest at step 3 is not heard
    {
        auto w = v;
        w.seq[seq::direction] = c.direction;
        const auto old = p.step[1].ratchet;
        p.step[1].ratchet = 1;
        const auto l = play (w, 36000, 60);
        p.step[1].ratchet = old;
        const auto got = l.keys();
        String text;
        for (int i = 0; i < 4; ++i) text << (i ? " " : "") << got[i];
        check (text == c.expected, (c.direction == 1 ? "backward: " : "ping-pong: ") + text);
    }
    {
        auto w = v;
        w.seq[seq::start] = 1;
        const auto still = play (w, 24000, -1), moving = play (w, 24000, -1, 1.25, true); // beat 1.25 is the sixth sixteenth: step 2 of 4
        check (still.notes.empty() && moving.notes.size() >= 4 && moving.notes[0].key == 62 && moving.notes[0].start == 0, "with the song it starts by itself, at the step where the song is");
    }
    {
        p.step[0].probability = 0;
        const auto l = play (v, 48000, 60);
        p.step[0].probability = 1;
        check (! l.keys().contains ("60"), "a step with probability 0 never plays");
    }
    {
        Rig r;
        r.plain();
        r.set (ids::seq (0, seq::mode), 1); r.set (ids::seq (0, seq::length), 2); r.set (ids::seq (0, seq::rate), 2); r.set (ids::layer (0, penta::layer::volume), -60);
        auto q = penta::SeqPattern::empty();
        q.lane[2][0] = 1; q.lane[2][1] = -1;
        r.p.sequences.set (0, q);
        r.set (ids::mod (0, 0, penta::slot::source), penta::mod::lane3); r.set (ids::mod (0, 0, penta::slot::destination), 4); r.set (ids::mod (0, 0, penta::slot::amount), 1);
        const auto a = r.run (96000, note (57));
        check (a.getMagnitude (4800, 12000) > 0.05f && a.getMagnitude (28800, 12000) < 0.001f && a.getMagnitude (52800, 12000) > 0.05f, "a lane is a modulation source that changes with the steps");
    }
    {
        ScratchFolder scratch;
        const auto file = scratch.dir.getChildFile ("a.pentapattern");
        penta::SeqPattern back;
        auto problem = p.writeTo (file);
        problem += penta::SeqPattern::readFrom (file, back);
        check (problem.isEmpty() && back == p, "patterns are saved and loaded " + problem);
        scratch.dir.getChildFile ("b.pentapattern").replaceWithText ("nonsense");
        check (penta::SeqPattern::readFrom (scratch.dir.getChildFile ("b.pentapattern"), back).isNotEmpty() && back == p, "a damaged file gives a message and changes nothing");
        Rig a, b;
        a.p.sequences.set (1, p);
        MemoryBlock d;
        a.p.getStateInformation (d);
        b.p.setStateInformation (d.getData(), (int) d.getSize());
        check (b.p.sequences.get (1) == p && b.p.sequences.get (0) == penta::SeqPattern::initial(), "and travel with the project");
        Random random (5);
        bool ok = true;
        for (int i = 0; i < 200; ++i) { auto x = penta::SeqPattern::empty(); x.randomise (random, random.nextFloat(), random.nextFloat()); auto y = x; y.repair(); int on = 0; for (auto& s : x.step) on += s.on > 0.5f ? 1 : 0; ok = ok && y == x && on > 0; }
        check (ok, "200 random patterns are legal and not empty");
    }
}

void testMpe()
{
    section ("MPE");
    {
        penta::MpeZones z;
        z.set (penta::MpeMode::lower, 15, 1);
        const bool lower = z.masterOf (1) == 0 && z.masterOf (2) == 1 && z.masterOf (16) == 1;
        z.set (penta::MpeMode::both, 15, 7);
        const bool both = z.masterOf (8) == 1 && z.masterOf (9) == 16 && z.masterOf (15) == 16 && z.masterOf (16) == 0;
        z.set (penta::MpeMode::off, 15, 7);
        check (lower && both && z.masterOf (5) == 0, "zones divide the channels");
    }
    const auto prepare = [] (Rig& r) { r.plain(); r.set (ids::oscWave, 0); r.set (ids::global (penta::global::mpe), 1); r.set (ids::global (penta::global::mpeBend), 48); };
    const auto level = [] (const std::vector<float>& s, double hz) { float top = 0; const int k = roundToInt (hz * kFft / 48000); for (int i = k - 4; i <= k + 4; ++i) top = jmax (top, s[(size_t) i]); return top; };
    {
        Rig r;
        prepare (r);
        MidiBuffer m;
        m.addEvent (MidiMessage::pitchWheel (2, 8192 + 8192 / 48 * 2), 0); // two semitones up, before its note
        m.addEvent (MidiMessage::noteOn (2, 69, 1.0f), 1);
        m.addEvent (MidiMessage::noteOn (3, 81, 1.0f), 1);
        const auto s = spectrum (r.run (8192 + kFft, m), 8192);
        check (level (s, 493.88) > 100 * level (s, 440) && level (s, 880) > 100 * level (s, 987.77), "one note bends and the other does not");
    }
    {
        Rig r;
        prepare (r);
        MidiBuffer m;
        m.addEvent (MidiMessage::noteOn (4, 69, 1.0f), 0);
        m.addEvent (MidiMessage::pitchWheel (1, 16383), 0); // the master: two semitones for everyone
        const auto s = spectrum (r.run (8192 + kFft, m), 8192);
        check (level (s, 493.88) > 100 * level (s, 440), "the master channel bends the whole zone");
    }
    {
        Rig r;
        prepare (r);
        r.set (ids::release, 3); r.set (ids::sustain, 1);
        MidiBuffer m;
        m.addEvent (MidiMessage::noteOn (2, 69, 1.0f), 0);
        m.addEvent (MidiMessage::noteOff (2, 69), 4800);
        m.addEvent (MidiMessage::pitchWheel (2, 16383), 4900); // already meant for the next note
        const auto a = r.run (24000 + kFft, m);
        check (std::abs (1200 * std::log2 (strongestHz (spectrum (a, 9600), 48000) / 440.0)) < 3, "a released note keeps its pitch when its channel moves on");
    }
    {
        const auto loudness = [&] (int source, const MidiMessage& change)
        {
            Rig r;
            prepare (r);
            r.set (ids::layer (0, penta::layer::volume), -60); r.set (ids::mod (0, 0, penta::slot::source), (float) source); r.set (ids::mod (0, 0, penta::slot::destination), 4); r.set (ids::mod (0, 0, penta::slot::amount), 1);
            MidiBuffer m;
            m.addEvent (change, 0);
            m.addEvent (MidiMessage::noteOn (2, 69, 1.0f), 1);
            return r.run (9600, m).getMagnitude (4800, 4800);
        };
        const auto same = [&] (int source, const MidiMessage& own, const MidiMessage& other) { return loudness (source, own) > 0.1f && loudness (source, other) < 0.001f; };
        check (same (penta::mod::mpePressure, MidiMessage::channelPressureChange (2, 127), MidiMessage::channelPressureChange (3, 127))
                   && same (penta::mod::mpeSlide, MidiMessage::controllerEvent (2, 74, 127), MidiMessage::controllerEvent (3, 74, 127))
                   && same (penta::mod::mpePitch, MidiMessage::pitchWheel (2, 16383), MidiMessage::pitchWheel (3, 16383)), "pressure, slide and pitch act on their own note only");
        check (loudness (penta::mod::modWheel, MidiMessage::controllerEvent (1, 1, 127)) > 0.1f, "the mod wheel belongs to the master channel");
    }
    {
        Rig r;
        prepare (r);
        r.set (ids::mode, 1); r.set (ids::global (penta::global::mpe), 3); r.set (ids::layer (0, penta::layer::channel), 1); r.set (ids::layer (1, penta::layer::channel), 16); r.set (ids::layer (1, penta::layer::octave), 1);
        r.set (ids::osc (1, 0, penta::osc::wave), 0); r.set (ids::filter (1, 0, penta::flt::cutoff), 20000);
        MidiBuffer m;
        m.addEvent (MidiMessage::noteOn (15, 69, 1.0f), 0);
        const auto s = spectrum (r.run (8192 + kFft, m), 8192);
        check (level (s, 880) > 100 * level (s, 440), "in Dual mode the upper zone plays Layer B alone");
    }
}
