// Filters, envelopes, LFOs and modulation slots. Included by TestMain.cpp, whose helpers it uses.
#pragma once

struct Conductor final : AudioPlayHead
{
    Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setPpqPosition (beat); i.setIsPlaying (playing); return i; }
    double bpm = 120, beat = 0;
    bool playing = false;
};

void testFilters()
{
    section ("Filters");
    using penta::FilterFrame; using penta::FilterRouting; using F = penta::FilterModel;
    constexpr double rate = 192000;
    const auto serial = FilterRouting::serial;
    // Gain in dB at some frequencies, from the answer to one quiet sample.
    const auto gains = [&] (std::vector<F> models, FilterRouting routing, std::vector<FilterFrame> frames, const std::vector<double>& hz)
    {
        models.resize (3, F::off);
        frames.resize (3);
        penta::FilterBank bank;
        bank.prepare (rate);
        std::vector<float> l (1 << 16), q (1 << 16);
        l[0] = 1.0e-3f;
        for (size_t i = 0; i < l.size(); i += 128) bank.process (models.data(), routing, frames.data(), frames.data(), rate, l.data() + i, q.data() + i, 128);
        std::vector<double> out;
        for (double f : hz)
        {
            std::complex<double> sum;
            for (size_t i = 0; i < l.size(); ++i) sum += std::polar (1000.0, -MathConstants<double>::twoPi * f * (double) i / rate) * (double) l[i];
            out.push_back (20 * std::log10 (std::abs (sum) + 1e-9));
        }
        return out;
    };
    FilterFrame f;
    f.hz = 1000;
    struct Slope { F model; double db; const char* name; };
    for (const auto& s : { Slope { F::lowPass12, 12, "LP 12" }, Slope { F::lowPass24, 24, "LP 24" }, Slope { F::lowPass36, 36, "LP 36" }, Slope { F::ladder, 24, "Ladder" }, Slope { F::sem, 12, "SEM" } })
    {
        const auto g = gains ({ s.model }, serial, { f }, { 50, 4000, 8000 });
        check (std::abs (g[0]) < 0.6 && std::abs (g[1] - g[2] - s.db) < 1.2, String (s.name) + " falls by " + String (g[1] - g[2], 1) + " dB per octave, " + String (g[0], 2) + " dB below");
    }
    for (const auto& s : { Slope { F::highPass12, 12, "HP 12" }, Slope { F::highPass24, 24, "HP 24" } })
    {
        const auto g = gains ({ s.model }, serial, { f }, { 20000, 125, 62.5 });
        check (std::abs (g[0]) < 0.3 && std::abs (g[1] - g[2] - s.db) < 0.7, String (s.name) + " falls by " + String (g[1] - g[2], 1) + " dB per octave");
    }
    {
        const auto g = gains ({ F::notch }, serial, { f }, { 1000, 50, 20000 });
        check (g[0] < -40 && std::abs (g[1]) < 0.1 && std::abs (g[2]) < 0.1, "Notch removes only its own frequency (" + String (g[0], 0) + " dB)");
        const auto d = gains ({ F::diode }, serial, { f }, { 20, 8000, 16000 });
        check (std::abs (d[0]) < 1.5 && d[1] - d[2] > 18, "Diode ladder is a low pass (" + String (d[1] - d[2], 1) + " dB per octave)");
    }
    {
        auto c = f;
        c.resonance = 0.9f;
        const auto g = gains ({ F::comb }, serial, { c }, { 1000, 1500, 2000, 2500, 8000 });
        check (g[0] > g[1] + 12 && g[2] > g[3] + 12, "Comb peaks at every multiple of the cutoff");
        c.morph = 0.6f;
        const auto d = gains ({ F::comb }, serial, { c }, { 1000, 980, 1020, 8000 });
        check (d[0] > d[1] && d[0] > d[2] && d[3] < g[4] - 3, "and stays in tune when damped");
    }
    {
        auto v = f;
        v.resonance = 0.7f;
        const std::vector<double> hz { 800, 1150, 280, 2250 };
        const auto a = gains ({ F::formant }, serial, { v }, hz);
        v.morph = 0.5f;
        const auto i = gains ({ F::formant }, serial, { v }, hz);
        check (a[0] > a[2] + 6 && a[1] > a[3] + 6 && i[2] > i[0] + 6 && i[3] > i[1] + 6, "Formant speaks a and i");
    }
    {
        auto m = f;
        const std::vector<double> hz { 60, 1000, 16000 };
        const auto low = gains ({ F::stateVariable }, serial, { m }, hz);
        m.morph = 0.5f;
        const auto mid = gains ({ F::stateVariable }, serial, { m }, hz), notch = gains ({ F::sem }, serial, { m }, hz);
        m.morph = 1;
        const auto high = gains ({ F::stateVariable }, serial, { m }, hz);
        check (low[0] > -1 && low[2] < -40 && mid[1] > -1 && mid[0] < -20 && mid[2] < -20 && high[2] > -1 && high[0] < -40, "State variable moves from low through band to high");
        check (notch[1] < -30 && notch[0] > -1 && notch[2] > -1, "SEM has a notch in the middle");
    }
    {
        auto a = f, b = f;
        a.hz = 500; b.hz = 3000; b.output = 0.5f;
        const std::vector<double> hz { 700 };
        const double one = gains ({ F::lowPass12 }, serial, { a }, hz)[0], two = gains ({ F::highPass12 }, serial, { b }, hz)[0];
        check (std::abs (gains ({ F::lowPass12, F::highPass12 }, serial, { a, b }, hz)[0] - one - two) < 0.02, "serial routing sends one filter into the next");
        check (std::abs (gains ({ F::lowPass12, F::lowPass12 }, FilterRouting::parallel, { a, a }, hz)[0] - one - 6.0206) < 0.02, "parallel routing adds them");
        check (std::abs (gains ({ F::lowPass12, F::highPass12, F::highPass12 }, FilterRouting::split, { a, b, b }, hz)[0] - one - two - 6.0206) < 0.02
                   && std::abs (gains ({ F::highPass12, F::highPass12, F::lowPass12 }, FilterRouting::join, { b, b, a }, hz)[0] - one - two - 6.0206) < 0.02, "and both hybrids do as they say");
    }
    for (auto model : { F::ladder, F::diode })
    {
        penta::FilterBank bank;
        bank.prepare (rate);
        auto s = f;
        s.hz = 880; s.resonance = 1;
        std::vector<float> l (1 << 18), q (1 << 18);
        l[0] = 0.1f;
        const F m[] { model, F::off, F::off };
        const FilterFrame fs[] { s, s, s };
        for (size_t i = 0; i < l.size(); i += 128) bank.process (m, serial, fs, fs, rate, l.data() + i, q.data() + i, 128);
        int rises = 0;
        double first = 0, last = 0;
        float top = 0;
        for (size_t i = l.size() / 2; i < l.size(); ++i)
        {
            top = jmax (top, std::abs (l[i]));
            if (l[i - 1] <= 0 && l[i] > 0) { last = (double) i - l[i] / (l[i] - l[i - 1]); if (rises++ == 0) first = last; }
        }
        const double cents = rises > 2 ? 1200 * std::log2 ((rises - 1) * rate / (last - first) / 880) : 9999;
        check (std::abs (cents) < 10 && top > 0.05f && top < 5, String (model == F::ladder ? "Ladder" : "Diode ladder") + " sings by itself at full resonance, " + String (cents, 1) + " cents from its cutoff, level " + String (top, 2));
    }
    {
        bool ok = true;
        float top = 0;
        Random rnd (3);
        for (int t = 0; t < 300; ++t)
        {
            const double rates[] { 44100, 48000, 96000, 192000 }, fs = rates[t % 4];
            penta::FilterBank bank;
            bank.prepare (fs);
            F m[3];
            for (auto& x : m) x = (F) rnd.nextInt (14);
            FilterFrame a[3], b[3];
            float l[128], q[128];
            for (int k = 0; k < 150; ++k)
            {
                for (int i = 0; i < 3; ++i) { a[i] = b[i]; if (rnd.nextInt (3) == 0) b[i] = { 20 * std::pow (1000.0f, rnd.nextFloat()), rnd.nextInt (3) ? rnd.nextFloat() : 1.0f, rnd.nextFloat(), rnd.nextFloat(), 1, 1 }; }
                for (int i = 0; i < 128; ++i) { l[i] = 2 * rnd.nextFloat() - 1; q[i] = rnd.nextBool() ? 1.0f : -1.0f; }
                bank.process (m, (FilterRouting) (t % 4), a, b, fs, l, q, 1 + rnd.nextInt (128));
                for (int i = 0; i < 128; ++i) { ok = ok && std::isfinite (l[i]) && std::isfinite (q[i]); top = jmax (top, std::abs (l[i]), std::abs (q[i])); }
            }
        }
        check (ok && top < 1.0e4f, "300 random chains with jumping settings stay finite (largest value " + String (top, 1) + ")");
    }
    for (int model : { 1, 9, 11, 12 })
    {
        Rig r;
        r.plain();
        r.set (ids::filterMode, (float) model); r.set (ids::cutoff, 3000); r.set (ids::resonance, 0.4f);
        r.set (ids::filter (0, 0, penta::flt::drive), 0.6f);
        const double db = stray (r, 84);
        check (db < -60, "driven " + r.p.state.getParameter (ids::filterMode)->getCurrentValueAsText() + ": worst stray component " + String (db, 1) + " dB");
    }
}

void testModulators()
{
    section ("Envelopes, LFOs and slots");
    using penta::Envelope; using penta::EnvelopePoints; using penta::LfoShape; using penta::PointEnvelope;
    namespace slot = penta::slot; namespace lfo = penta::lfo;
    {
        Envelope e;
        e.prepare (1000);
        e.update ({ 0.1f, 0.1f, 0.5f, 0.1f, 0.2f });
        e.noteOn();
        std::vector<float> v;
        for (int i = 0; i < 600; ++i) v.push_back (e.next());
        check (v[150] == 1 && v[290] == 1 && v[340] < 0.95f && std::abs (v[550] - 0.5f) < 0.01f, "hold keeps the peak for its time");

        Envelope loop;
        loop.prepare (1000);
        loop.update ({ 0.05f, 0.05f, 0.0f, 0.1f, 0, 0, true });
        loop.noteOn();
        int tops = 0;
        for (int i = 0; i < 1000; ++i) if (loop.next() == 1) ++tops;
        loop.noteOff();
        for (int i = 0; i < 110; ++i) loop.next();
        check (tops >= 9 && tops <= 11 && ! loop.isActive(), "a loop repeats attack and decay until the key is up (" + String (tops) + " times in a second)");

        const auto half = [] (float curve) { Envelope c; c.prepare (1000); c.update ({ 0.001f, 1, 0, 1, 0, curve }); c.noteOn(); for (int i = 0; i < 501; ++i) c.next(); return c.getLevel(); };
        const float a = half (-1), b = half (0), c = half (1);
        check (a < b && b < c && c > 0.35f, "curve bends the fall (" + String (a, 3) + ", " + String (b, 3) + ", " + String (c, 3) + " half way)");
    }
    {
        EnvelopePoints s;
        s.count = 4; s.sustain = 2; s.loop = 0;
        s.point[0] = { 0.1f, 1, 0 }; s.point[1] = { 0.1f, 0.2f, 0 }; s.point[2] = { 0.1f, 0.6f, 0 }; s.point[3] = { 0.1f, 0, 0 };
        PointEnvelope e;
        e.prepare (1000);
        e.update (s, false);
        e.noteOn();
        std::vector<float> v;
        for (int i = 0; i < 500; ++i) v.push_back (e.next());
        e.noteOff();
        for (int i = 0; i < 110; ++i) v.push_back (e.next());
        check (std::abs (v[50] - 0.5f) < 0.02f && std::abs (v[100] - 1) < 0.02f && std::abs (v[200] - 0.2f) < 0.02f && v[450] == 0.6f && std::abs (v[550] - 0.3f) < 0.02f && ! e.isActive(), "a drawn envelope passes its points, waits, and ends after release");
        PointEnvelope l;
        l.prepare (1000);
        l.update (s, true);
        l.noteOn();
        float low = 1, high = 0, step = 0, old = 0;
        for (int i = 0; i < 2000; ++i) { const float x = l.next(); if (i > 1000) { low = jmin (low, x); high = jmax (high, x); } step = jmax (step, std::abs (x - old)); old = x; }
        check (low < 0.25f && high > 0.55f && step < 0.02f, "and loops without jumps");
        auto p = s;
        p.insert (1, { 0.05f, 0.9f, 0 });
        const bool grew = p.numPoints() == 5 && p.sustainPoint() == 3;
        p.remove (1);
        check (grew && p.numPoints() == 4 && p.sustainPoint() == 2 && p.point[1].level == 0.2f, "adding and removing points keeps the sustain in place");
    }
    {
        bool ok = true, uneven = false;
        float jump = 0;
        for (int shape = 0; shape < 9; ++shape) for (int i = 0; i < 4000; ++i) ok = ok && std::abs (penta::lfoValue ((LfoShape) shape, i * 0.013, 9)) <= 1.0001f;
        for (int i = 0; i < 4000; ++i) jump = jmax (jump, std::abs (penta::lfoValue (LfoShape::smoothRandom, (i + 1) * 0.005, 9) - penta::lfoValue (LfoShape::smoothRandom, i * 0.005, 9)));
        for (int k = 0; k < 20; ++k) uneven = uneven || penta::lfoValue (LfoShape::random, k + 0.05, 9) != penta::lfoValue (LfoShape::random, k + 0.95, 9);
        const float drawn[] { 1, 1, -1, -1 };
        ok = ok && penta::lfoValue (LfoShape::drawn, 0.1, 1, drawn, 4) == 1 && penta::lfoValue (LfoShape::drawn, 0.6, 1, drawn, 4) == -1;
        check (ok && jump < 0.03f && uneven && penta::lfoValue (LfoShape::reverseSaw, 0.75, 1) == 0.5f, "all nine LFO shapes behave");
    }

    // The rest is heard: LFO 4, a square at 5 Hz, opens and closes the layer volume through slot 26.
    const auto gate = [] (const std::function<void (Rig&)>& more, int samples = 48000, Conductor* conductor = nullptr)
    {
        Rig r (48000, 480);
        r.plain();
        r.set (ids::lfo (0, 3, lfo::shape), 3); r.set (ids::lfo (0, 3, lfo::rate), 5); r.set (ids::layer (0, penta::layer::volume), -60);
        r.set (ids::mod (0, 25, slot::source), penta::mod::lfo4); r.set (ids::mod (0, 25, slot::destination), 4); r.set (ids::mod (0, 25, slot::amount), 1);
        more (r);
        r.p.setPlayHead (conductor);
        std::vector<bool> open;
        for (int pos = 0; pos < samples; pos += 480)
        {
            MidiBuffer m;
            if (pos == 0) m = note (60);
            AudioBuffer<float> b (2, 480);
            r.p.processBlock (b, m);
            open.push_back (b.getMagnitude (0, 480) > 0.05f);
            if (conductor != nullptr) conductor->beat += conductor->bpm / 60 * 480 / 48000;
        }
        r.p.setPlayHead (nullptr);
        return open;
    };
    const auto changes = [] (const std::vector<bool>& v) { int n = 0; for (size_t i = 1; i < v.size(); ++i) if (v[i] != v[i - 1]) ++n; return n; };
    check (changes (gate ([] (Rig&) {})) == 9, "LFO 4 through slot 26 opens the sound five times a second");
    check (changes (gate ([] (Rig& r) { r.set (ids::mod (0, 25, slot::on), 0); })) == 0, "a slot can be switched off");
    {
        const auto v = gate ([] (Rig& r) { r.set (ids::lfo (0, 3, lfo::oneShot), 1); r.set (ids::lfo (0, 3, lfo::phase), 0.5f); });
        check (! v[5] && v[15] && v[80], "phase and one shot: it opens half a cycle later, then stays");
    }
    {
        const auto v = gate ([] (Rig& r) { r.set (ids::lfo (0, 3, lfo::delay), 0.45f); });
        check (std::none_of (v.begin() + 1, v.begin() + 44, [] (bool x) { return x; }) && changes (v) >= 4, "delay holds the LFO back");
    }
    {
        Conductor c;
        c.bpm = 150; c.playing = true; c.beat = 7.5; // a beat lasts 40 blocks; the song is in the closed half of one
        const auto v = gate ([] (Rig& r) { r.set (ids::lfo (0, 3, lfo::sync), 8); r.set (ids::lfo (0, 3, lfo::retrigger), 0); }, 48000, &c);
        check (! v[10] && v[30] && ! v[50] && v[70], "a free, synchronised LFO follows the song position");
        Conductor d;
        d.bpm = 90;
        const int n = changes (gate ([] (Rig& r) { r.set (ids::lfo (0, 3, lfo::sync), 11); }, 96000, &d));
        check (n == 11 || n == 12, "synchronised to eighths at 90 bpm (" + String (n) + " changes in two seconds)");
    }
    {
        using namespace penta::mod;
        using penta::Polarity;
        check (shape (-1, lfo1, Polarity::unipolar, 0) == 0 && shape (0, velocity, Polarity::bipolar, 0) == -1 && shape (0.3f, velocity, Polarity::unipolar, 0) == 0.3f
                   && shape (0.5f, velocity, Polarity::source, 1) < 0.1f && shape (-0.5f, lfo1, Polarity::source, -1) < -0.8f, "polarity and curve");
        const auto rise = [] (float lag)
        {
            Rig r;
            r.plain();
            r.set (ids::layer (0, penta::layer::volume), -60); r.set (ids::mod (0, 0, slot::source), modWheel); r.set (ids::mod (0, 0, slot::destination), 4);
            r.set (ids::mod (0, 0, slot::amount), 1); r.set (ids::mod (0, 0, slot::lag), lag);
            r.run (4800, note (60));
            MidiBuffer m;
            m.addEvent (MidiMessage::controllerEvent (1, 1, 127), 0);
            const auto a = r.run (96000, m);
            return a.getMagnitude (4800, 1200) / a.getMagnitude (94000, 1200);
        };
        const float quick = rise (0), slow = rise (0.3f);
        check (quick > 0.95f && slow < 0.45f && slow > 0.2f, "lag slows a slot down (" + String (slow, 2) + " after a tenth of a second)");
    }
    {
        Rig a, b;
        auto s = penta::ModShapes::initial();
        s.lfo[2][5] = -0.7f; s.envelope[4].point[1].level = 0.33f;
        a.p.shapes.set (1, s);
        MemoryBlock d;
        a.p.getStateInformation (d);
        b.p.setStateInformation (d.getData(), (int) d.getSize());
        check (b.p.shapes.get (1) == s && b.p.shapes.get (0) == penta::ModShapes::initial(), "drawn shapes are saved with the project");
        a.p.undo.clear();
        auto t = s;
        t.lfo[0][0] = 1;
        a.p.undo.changeShapes (a.p.shapes, 1, s, t);
        a.p.undo.undo();
        const bool back = a.p.shapes.get (1) == s;
        a.p.undo.redo();
        check (back && a.p.shapes.get (1) == t, "and can be undone and redone");
    }
    {
        Rig r;
        r.plain();
        r.set (ids::env (0, 0, penta::env::type), 1); r.set (ids::release, 5);
        r.run (24000, note (57));
        const float on = peak (r.run (2400));
        MidiBuffer m;
        m.addEvent (MidiMessage::noteOff (1, 57), 0);
        r.run (24000, m);
        check (on > 0.05f && peak (r.run (2400)) == 0, "a drawn volume envelope ends the note");
    }
    {
        Rig r; // the handles of envelope 1 on the MAIN page
        std::unique_ptr<AudioProcessorEditor> base (r.p.createEditor());
        std::function<penta::EnvelopeEditor* (Component&)> find = [&] (Component& c) -> penta::EnvelopeEditor*
        {
            if (auto* e = dynamic_cast<penta::EnvelopeEditor*> (&c)) return e;
            for (auto* k : c.getChildren()) if (auto* e = find (*k)) return e;
            return nullptr;
        };
        auto* e = find (*base);
        const auto drag = [&] (Point<float> from, Point<float> to)
        {
            const auto now = Time::getCurrentTime();
            const auto event = [&] (Point<float> at) { return MouseEvent (Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, e, e, now, from, now, 1, at != from); };
            e->mouseDown (event (from)); e->mouseDrag (event (to)); e->mouseUp (event (to));
        };
        const auto attackNow = [&] { return r.p.state.getRawParameterValue (ids::attack)->load(); };
        const auto area = e->getLocalBounds().toFloat().reduced (12, 10);
        const auto w = [] (float s) { return 0.35f + std::log10 (1 + s * 50); };
        const float before = attackNow(), y = area.getBottom() - 0.9f * area.getHeight();
        const float x = area.getX() + area.getWidth() * w (0.005f) / (w (0.005f) + w (0.6f) + 0.6f + w (0.35f));
        drag ({ x, y }, { x + 60, y });
        const float later = attackNow();
        r.p.undo.undo();
        check (later > before * 2 && std::abs (attackNow() - before) < 0.0005f, "dragging a handle sets the attack (" + String (later * 1000, 1) + " ms), and undo takes it back");

        r.set (ids::env (0, 0, penta::env::type), 1);
        const auto old = r.p.shapes.get (0).envelope[0];
        float total = 0;
        for (int i = 0; i < old.numPoints(); ++i) total += w (old.point[i].time);
        const float px = area.getX() + area.getWidth() * w (old.point[0].time) / jmax (3.0f, total);
        drag ({ px, y }, { px + 40, y + 30 });
        const auto now = r.p.shapes.get (0).envelope[0];
        check (now.point[0].time > old.point[0].time && now.point[0].level < 0.9f, "and a point can be moved");
    }
}
