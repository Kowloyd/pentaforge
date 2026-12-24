// Effects, presets and RANDOM. Included by TestMain.cpp, whose helpers it uses.
#pragma once

struct FxBench
{
    explicit FxBench (double sampleRate = 48000) : rate (sampleRate) { chain->prepare (rate); }
    void use (penta::FxType t, float mix)
    {
        settings[0].type = t;
        settings[0].mix = mix;
        for (int k = 0; k < penta::kNumFxControls; ++k) { const auto& c = penta::fxInfo (t).control[k]; settings[0].control[k] = c.name != nullptr ? c.positionOf (c.standard) : 0.5f; }
    }
    void control (int k, float value) { settings[0].control[k] = penta::fxInfo (settings[0].type).control[k].positionOf (value); }
    /** fn (sample) gives the left and right input. */
    template <typename Fn> AudioBuffer<float> run (int samples, Fn&& fn)
    {
        AudioBuffer<float> b (2, samples);
        for (int i = 0; i < samples; ++i) { const auto [l, r] = fn (i); b.setSample (0, i, l); b.setSample (1, i, r); }
        for (int i = 0; i < samples; i += 32) chain->process (settings, tempo, b.getWritePointer (0, i), b.getWritePointer (1, i), jmin (32, samples - i));
        return b;
    }
    AudioBuffer<float> silence (int samples) { return run (samples, [] (int) { return std::pair (0.0f, 0.0f); }); }
    std::unique_ptr<penta::FxChain> chain { std::make_unique<penta::FxChain>() };
    penta::FxSettings settings[penta::kNumFxSlots];
    double rate, tempo = 120;
};

void testEffects()
{
    section ("Effects");
    using penta::FxType;
    const auto sine = [] (double hz, float level) { return [=] (int i) { const auto x = (float) (level * std::sin (MathConstants<double>::twoPi * hz * i / 48000)); return std::pair (x, x); }; };
    {
        StringArray bad, dull;
        float loudest = 0;
        for (int t = 1; t < penta::kNumFxTypes; ++t)
        {
            FxBench b;
            b.use ((FxType) t, 1.0f);
            Random rnd (t);
            b.silence (24000); // the effect comes in
            const auto noise = [&] (int) { return std::pair (0.4f * (rnd.nextFloat() * 2 - 1), 0.4f * (rnd.nextFloat() * 2 - 1)); };
            const auto a = b.run (48000, noise);
            Random again (t);
            float change = 0;
            for (int i = 0; i < 48000; ++i) { const float x = 0.4f * (again.nextFloat() * 2 - 1), y = 0.4f * (again.nextFloat() * 2 - 1); change = jmax (change, std::abs (a.getSample (0, i) - x), std::abs (a.getSample (1, i) - y)); }
            if (! finite (a)) bad.add (penta::fxNames()[t]);
            if (change < 0.01f && (FxType) t != FxType::eq) dull.add (penta::fxNames()[t]); // the EQ is flat at first
            loudest = jmax (loudest, peak (a));
        }
        check (bad.isEmpty() && dull.isEmpty() && loudest < 6, "all " + String (penta::kNumFxTypes - 1) + " effects do something and stay bounded (" + String (loudest, 2) + ") " + bad.joinIntoString (", ") + dull.joinIntoString (", "));
    }
    {
        bool ok = true;
        float top = 0;
        Random rnd (77);
        for (int round = 0; round < 160; ++round)
        {
            const double rates[] { 44100, 48000, 96000, 192000 };
            FxBench b (rates[round % 4]);
            for (auto& s : b.settings) { s.type = (FxType) rnd.nextInt (penta::kNumFxTypes); s.stereo = (penta::FxStereo) rnd.nextInt (5); s.mix = rnd.nextFloat(); for (auto& c : s.control) c = rnd.nextInt (4) ? rnd.nextFloat() : (float) rnd.nextInt (2); }
            for (int part = 0; part < 4; ++part)
            {
                const auto a = b.run (12000, [&] (int) { return std::pair (rnd.nextFloat() * 2 - 1, rnd.nextFloat() * 2 - 1); });
                ok = ok && finite (a);
                top = jmax (top, peak (a));
                for (auto& s : b.settings) for (auto& c : s.control) if (rnd.nextInt (3) == 0) c = rnd.nextFloat();
            }
        }
        check (ok && top < 1.0e5f, "160 random chains with changing settings stay finite (largest value " + String (top, 1) + ")");
    }
    {
        FxBench b;
        b.use (FxType::stereoDelay, 1);
        b.control (0, 0.25f); b.control (1, 0.5f); b.control (2, 20000); b.control (3, 0); b.control (4, 20);
        b.silence (24000);
        const auto a = b.run (48000, [] (int i) { const float x = i == 100 ? 1.0f : 0.0f; return std::pair (x, x); });
        const auto at = [&] (int i) { return a.getMagnitude (0, i - 3, 7); };
        check (at (100) < 0.01f && at (12100) > 0.6f && at (24100) > 0.3f && at (24100) < at (12100) && at (18000) < 0.01f, "delay: echoes after 250 ms, each weaker");
        b.control (5, 6); // eighths at 120 bpm are the same time
        b.silence (48000);
        const auto c = b.run (24000, [] (int i) { const float x = i == 100 ? 1.0f : 0.0f; return std::pair (x, x); });
        check (c.getMagnitude (0, 12097, 7) > 0.6f, "synchronised to the tempo");
    }
    {
        const auto fall = [] (float seconds)
        {
            FxBench b;
            b.use (FxType::hall, 1);
            b.control (1, seconds); b.control (2, 20000); b.control (5, 0);
            b.silence (24000);
            // Low noise: high tones fade sooner, in rooms as well as here
            b.run (4800, [r = Random (3), x = 0.0f, y = 0.0f] (int) mutable { x += 0.05f * (r.nextFloat() - 0.5f - x); y += 0.05f * (x - y); return std::pair (8 * y, -8 * y); });
            const auto a = b.silence (96000);
            return 20 * std::log10 (a.getRMSLevel (0, 48000 + 9600, 4800) / a.getRMSLevel (0, 9600, 4800)); // dB in one second
        };
        const double two = fall (2), six = fall (6);
        check (std::abs (two + 30) < 6 && std::abs (six + 10) < 3, "reverb falls by 60 dB in its decay time (" + String (two, 1) + " and " + String (six, 1) + " dB per second for 2 and 6 s)");
    }
    {
        FxBench b;
        b.use (FxType::frequencyShifter, 1);
        b.control (0, 100); b.control (2, 0); b.control (5, 20000);
        b.silence (24000);
        const auto s = spectrum (b.run (8192 + kFft, sine (1000, 0.5f)), 8192);
        const auto level = [&] (double hz) { float top = 0; const int k = roundToInt (hz * kFft / 48000); for (int i = k - 4; i <= k + 4; ++i) top = jmax (top, s[(size_t) i]); return top; };
        const float up = level (1100), down = level (900);
        check (jmax (up, down) > 100 * jmin (up, down) && jmax (up, down) > 100 * level (1000), "frequency shifter leaves one side only");
    }
    {
        FxBench b;
        b.use (FxType::compressor, 1);
        b.control (0, -20); b.control (1, 4); b.control (4, 0); b.control (5, 0);
        b.silence (24000);
        const auto loud = b.run (48000, sine (500, 1.0f)).getMagnitude (0, 40000, 8000);
        check (std::abs (20 * std::log10 (loud) + 15) < 1.5, "compressor turns 0 dB into " + String (20 * std::log10 (loud), 1) + " dB at 4:1 above -20");
        FxBench e;
        e.use (FxType::eq, 1);
        e.control (2, 12); e.control (3, 1000);
        e.silence (24000);
        check (std::abs (20 * std::log10 (e.run (48000, sine (1000, 0.1f)).getMagnitude (0, 40000, 8000) / 0.1f) - 12) < 0.3, "EQ lifts its middle frequency by 12 dB");
    }
    {
        FxBench b;
        b.use (FxType::spectral, 1);
        b.control (0, 0);
        b.silence (24000);
        const auto a = b.run (48000, sine (1000, 0.5f));
        check (std::abs (a.getMagnitude (0, 24000, 24000) - 0.5f) < 0.04f, "spectral processor passes a plain sound unchanged (" + String (a.getMagnitude (0, 24000, 24000), 3) + ")");
    }
    {
        FxBench b;
        b.use (FxType::saturation, 1);
        b.silence (9600);
        float worst = 0, old = 0;
        double phase = 0;
        for (int k = 0; k < 40; ++k)
        {
            b.use ((FxType) (1 + k * 7 % 23), k % 3 == 0 ? 0.3f : 0.9f);
            b.settings[0].mix = 0; // only the change itself is judged
            const auto a = b.run (9600, [&] (int) { phase += 110.0 / 48000; const auto x = (float) (0.5 * std::sin (MathConstants<double>::twoPi * phase)); return std::pair (x, x); });
            for (int i = 0; i < 9600; ++i) { worst = jmax (worst, std::abs (a.getSample (0, i) - old)); old = a.getSample (0, i); }
        }
        check (worst < 0.03f, "changing the effect does not click (sharpest step " + String (worst, 4) + ")");
    }
    {
        Rig r;
        r.plain();
        r.set (ids::fx (0, 0, penta::fxp::type), 14); r.set (ids::fx (0, 0, penta::fxp::mix), 0);
        r.set (ids::mod (0, 0, penta::slot::source), penta::mod::modWheel); r.set (ids::mod (0, 0, penta::slot::destination), (float) penta::mod::destinationNames().indexOf ("FX 1 mix")); r.set (ids::mod (0, 0, penta::slot::amount), 1);
        r.run (24000, note (57));
        const auto dry = r.run (4800);
        MidiBuffer m;
        m.addEvent (MidiMessage::controllerEvent (1, 1, 127), 0);
        r.run (24000, m);
        check (difference (dry, r.run (4800)) > 0.05f, "the matrix reaches the effects");
    }
}

/** Prints how loud every preset is, for Tools/make_presets.py: the loudest 0.4 s, and the highest sample, in dB. */
void printPresetLevels()
{
    Rig r (48000, 512);
    const auto& all = penta::FactoryPresets::all();
    for (size_t i = 0; i < all.size(); ++i)
    {
        r.p.loadPreset ((int) i);
        r.p.reset();
        MidiBuffer m;
        for (int k : { 48, 55, 60 }) m.addEvent (MidiMessage::noteOn (1, k, 0.8f), 0);
        const auto a = r.run (240000, m); // slow sounds need their time
        float loudest = 1e-6f;
        for (int at = 0; at + 19200 <= 240000; at += 4800) loudest = jmax (loudest, std::sqrt (0.5f * (square (a.getRMSLevel (0, at, 19200)) + square (a.getRMSLevel (1, at, 19200)))));
        std::cout << "LEVEL|" << all[i].name << "|" << String (Decibels::gainToDecibels (loudest), 2) << "|" << String (Decibels::gainToDecibels (peak (a)), 2) << std::endl;
    }
}

void testPresets()
{
    section ("Presets");
    const auto& all = penta::FactoryPresets::all();
    check (all.size() == 300, String ((int) all.size()) + " factory presets");
    {
        std::map<String, int> count;
        std::set<String> names;
        for (auto& e : all) { ++count[e.category]; names.insert (e.name); }
        const int wanted[] { 45, 40, 40, 35, 30, 35, 25, 30, 20 };
        bool ok = names.size() == all.size();
        for (int i = 0; i < 9; ++i) ok = ok && count[penta::FactoryPresets::categories()[i]] == wanted[i];
        check (ok, "with different names, and the right number in every category");
    }
    {
        Rig r;
        std::set<String> known;
        for (auto* q : r.p.getParameters()) known.insert (dynamic_cast<RangedAudioParameter*> (q)->getParameterID());
        StringArray problems, unknown;
        for (auto& e : all)
            for (const auto child : penta::FactoryPresets::makeSound (e, "PentaforgeState", problems))
                if (child.hasType ("PARAM") && known.count (child.getProperty ("id").toString()) == 0) unknown.addIfNotAlreadyThere (child.getProperty ("id").toString());
        check (problems.isEmpty() && unknown.isEmpty(), "every line is understood " + problems.joinIntoString ("; ") + unknown.joinIntoString (", "));
    }
    {
        // Every preset is played: a chord of three notes for two seconds, then the keys are released.
        Rig r (48000, 512);
        StringArray silent, loud, broken, heavy;
        float quietest = 100, loudest = 0;
        double worst = 0;
        std::vector<AudioBuffer<float>> firsts;
        for (size_t i = 0; i < all.size(); ++i)
        {
            const auto problem = r.p.loadPreset ((int) i);
            r.p.reset();
            MidiBuffer m;
            for (int k : { 48, 55, 60 }) { m.addEvent (MidiMessage::noteOn (1, k, 0.8f), 0); m.addEvent (MidiMessage::noteOff (1, k), 86000); }
            const auto t0 = Time::getMillisecondCounterHiRes();
            const auto a = r.run (96000, m);
            const double load = (Time::getMillisecondCounterHiRes() - t0) / 20;
            const float top = peak (a);
            if (problem.isNotEmpty() || ! finite (a)) broken.add (all[i].name + " " + problem);
            if (top < 0.02f) silent.add (all[i].name);
            if (top > 1.0f) loud.add (all[i].name + " (" + String (top, 2) + ")");
            if (load > 60) heavy.add (all[i].name + " (" + String (load, 0) + " %)");
            quietest = jmin (quietest, top);
            loudest = jmax (loudest, top);
            worst = jmax (worst, load);
        }
        check (broken.isEmpty(), "all load and stay finite " + broken.joinIntoString (", "));
        check (silent.isEmpty(), "all are heard (the quietest reaches " + String (quietest, 3) + ") " + silent.joinIntoString (", "));
        check (loud.isEmpty(), "none is far too loud (the loudest reaches " + String (loudest, 2) + ") " + loud.joinIntoString (", "));
        check (heavy.isEmpty(), "three notes need at most " + String (worst, 1) + " % of one core " + heavy.joinIntoString (", "));
    }
    {
        Rig r;
        r.set (ids::cutoff, 777); r.set (ids::tuning, 432);
        const auto before = r.p.getSound();
        r.p.loadPreset (3);
        const bool changed = std::abs (r.p.state.getRawParameterValue (ids::cutoff)->load() - 777) > 1, kept = std::abs (r.p.state.getRawParameterValue (ids::tuning)->load() - 432) < 0.1f;
        r.p.undo.undo();
        check (changed && kept && std::abs (r.p.state.getRawParameterValue (ids::cutoff)->load() - 777) < 1, "loading changes the sound but not the tuning, and can be undone");
        r.p.compare (1);
        r.set (ids::cutoff, 3000);
        r.p.compare (0);
        const float first = r.p.state.getRawParameterValue (ids::cutoff)->load();
        r.p.compare (1);
        check (std::abs (first - 777) < 1 && std::abs (r.p.state.getRawParameterValue (ids::cutoff)->load() - 3000) < 5, "COMPARE keeps two sounds");
    }
    {
        // Files, under a name that nobody else uses
        Rig r;
        const String name = "Test " + Uuid().toString().substring (0, 8);
        auto& m = r.p.presets;
        r.set (ids::cutoff, 1234);
        const auto saved = m.save (name, "Tests", { "one", "two" }, r.p.getSound(), false), twice = m.save (name, "Tests", {}, r.p.getSound(), false);
        const auto found = m.find (name + " two", {});
        const auto own = [&] { for (auto& p : m.all()) if (p.name.startsWith (name)) return p; return penta::PresetInfo(); };
        r.set (ids::cutoff, 9000);
        if (! found.empty()) r.p.loadPreset (found[0]);
        check (saved.isEmpty() && twice.isNotEmpty() && found.size() == 1 && std::abs (r.p.state.getRawParameterValue (ids::cutoff)->load() - 1234) < 1, "save, search and load; an existing name is not replaced by accident");
        m.setFavourite (own(), true);
        const bool favourite = ! m.find (name, "*").empty();
        const auto renamed = m.rename (own(), name + " B");
        check (favourite && renamed.isEmpty() && own().name == name + " B" && own().favourite, "favourites survive a new name");
        const auto file = own().file;
        m.setFavourite (own(), false);
        file.deleteFile();
        m.scan();
        check (m.find (name, {}).empty() && m.remove (m.all()[0]).isNotEmpty(), "factory presets cannot be deleted");
    }
}

void testRandomizer()
{
    section ("Randomize");
    StringArray silent, broken;
    float loudest = 0;
    const int trials = SystemStats::getEnvironmentVariable ("PENTAFORGE_WHY", {}).isNotEmpty() ? 400 : 80;
    for (int i = 0; i < trials; ++i)
    {
        Rig r (48000, 512);
        r.p.randomOptions.complexity = (float) (i % 5) * 0.25f;
        r.p.randomOptions.experimental = i % 2 == 1;
        r.p.randomOptions.harmonicity = i % 3 == 0 ? 0.2f : 0.9f;
        r.p.random.setSeed (1000 + i);
        r.p.randomise (0, false);
        MidiBuffer m;
        for (int k : { 48, 55, 64 }) m.addEvent (MidiMessage::noteOn (1, k, 0.8f), 0);
        const auto a = r.run (72000, m);
        if (! finite (a)) broken.add (String (i));
        if (peak (a) < 0.003f)
        {
            silent.add (String (i));
            if (SystemStats::getEnvironmentVariable ("PENTAFORGE_WHY", {}).isNotEmpty())
            {
                std::cout << "QUIET " << i << " " << peak (a);
                for (auto* q : r.p.getParameters())
                {
                    const auto id = dynamic_cast<RangedAudioParameter*> (q)->getParameterID();
                    if (id.startsWith ("a_") && (id.endsWith ("_engine") || id.endsWith ("_level") || id.contains ("flt1_mode") || id.contains ("flt1_cut") || id.contains ("flt2_mode") || id.contains ("flt3_mode") || id.contains ("flt_") || id.contains ("env1_") || id.contains ("rs_model") || id.contains ("rs_exc") || (id.contains ("fx") && id.endsWith ("_type")))) std::cout << " " << id.substring (2) << "=" << q->getCurrentValueAsText();
                }
                std::cout << std::endl;
            }
        }
        loudest = jmax (loudest, peak (a));
    }
    check (broken.isEmpty() && silent.size() <= 2, "80 random sounds are finite and heard (loudest " + String (loudest, 2) + ") " + silent.joinIntoString (", "));
    Rig r;
    r.set (ids::cutoff, 555);
    penta::ParameterLocks::set (r.p.state, ids::cutoff, true);
    const auto wave = r.p.state.getRawParameterValue (ids::osc (0, 1, penta::osc::fine))->load();
    r.p.randomise (0, false);
    const bool kept = std::abs (r.p.state.getRawParameterValue (ids::cutoff)->load() - 555) < 0.5f, changed = std::abs (r.p.state.getRawParameterValue (ids::osc (0, 1, penta::osc::fine))->load() - wave) > 0.05f;
    MemoryBlock d;
    r.p.getStateInformation (d);
    Rig other;
    other.p.setStateInformation (d.getData(), (int) d.getSize());
    check (kept && changed && penta::ParameterLocks::isLocked (other.p.state, ids::cutoff), "locked parameters stay, also after saving");
    r.p.undo.undo();
    check (std::abs (r.p.state.getRawParameterValue (ids::osc (0, 1, penta::osc::fine))->load() - wave) < 0.05f, "one undo step takes everything back");
}

void testFactorySamples()
{
    section ("Factory samples");
    bool ok = true;
    float worst = 0;
    for (int i = 0; i < penta::FactorySamples::names().size(); ++i)
    {
        const auto a = penta::FactorySamples::get (i);
        const auto& x = a->levels[0].channel[0];
        float top = 0, step = 0;
        for (size_t k = 1; k < x.size(); ++k) { top = jmax (top, std::abs (x[k])); step = jmax (step, std::abs (x[k] - x[k - 1])); }
        worst = jmax (worst, std::abs (x.front() - x.back()) / jmax (0.001f, step));
        ok = ok && a->length == (int) x.size() && top > 0.2f && top <= 0.71f && penta::FactorySamples::find (a->path) == a;
    }
    check (ok && worst < 1.5f, String (penta::FactorySamples::names().size()) + " sounds, all with a loop that does not click (" + String (worst, 2) + ")");
    Rig a, b;
    a.p.samples.set (0, 1, penta::FactorySamples::map (3));
    MemoryBlock d;
    a.p.getStateInformation (d);
    b.p.setStateInformation (d.getData(), (int) d.getSize());
    const auto m = b.p.samples.get (0, 1);
    check (m != nullptr && ! m->zones[0].audio->missing() && b.p.takeLoadProblems().isEmpty(), "projects find them without any file");
}
