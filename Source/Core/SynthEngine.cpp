#include "SynthEngine.h"

namespace penta
{
void SynthEngine::prepare (double rate)
{
    sampleRate = rate;
    voices.prepare (rate);
    for (int l = 0; l < kNumLayers; ++l) { layers[l].values = &params.layers[l]; layers[l].patches = patches[l]; layers[l].shapes = &shapes[l]; }
    for (int l = 0; l < kNumLayers; ++l) sequencers[l].prepare (rate, l, *this);
    for (auto& f : layerFx) f.prepare (rate);
    masterFx.prepare (rate);
    reset();
}

void SynthEngine::reset() noexcept
{
    voices.reset();
    for (auto& s : sequencers) s.reset();
    for (auto& f : layerFx) f.reset();
    masterFx.reset();
    for (auto& l : layers) for (int i = 0; i < kNumLfos; ++i) l.lfoStart[i] = l.lfoEnd[i] = 0.0;
    snap = true;
}

void SynthEngine::valuesChanged() noexcept
{
    for (int l = 0; l < kNumLayers; ++l) layers[l].slots.find (params.layers[l]);
    voices.setMpe (static_cast<MpeMode> (juce::roundToInt (params.global[global::mpe])), juce::roundToInt (params.global[global::mpeLower]),
                   juce::roundToInt (params.global[global::mpeUpper]), params.global[global::mpeBend]);
    const int total = juce::roundToInt (params.global[global::polyphony]);
    if (! params.dual()) { voices.setVoices (total, 0); return; }
    const int all = juce::jmax (2, total); // both layers need at least one voice
    const int a = juce::jlimit (1, all - 1, juce::roundToInt (params.global[global::voicesA]));
    voices.setVoices (a, all - a);
}

void SynthEngine::setTables (const WavetableStore::InUse& t) noexcept
{
    for (int l = 0; l < kNumLayers; ++l) { layers[l].tables = t.now[l]; layers[l].previousTables = t.previous[l]; }
}

void SynthEngine::setSamples (const SampleStore::InUse& s) noexcept
{
    for (int l = 0; l < kNumLayers; ++l) { layers[l].samples = s.now[l]; layers[l].previousSamples = s.previous[l]; }
}

void SynthEngine::updatePatches (const FmPatchStore& store) noexcept
{
    const int revision = store.getRevision(); // read first: a change during the copy is then picked up next time
    if (revision == patchRevision) return;
    patchRevision = revision;
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o) store.read (l, o, patches[l][o]);
}

void SynthEngine::updateShapes (const ModShapeStore& store) noexcept
{
    const int revision = store.getRevision();
    if (revision == shapeRevision) return;
    shapeRevision = revision;
    for (int l = 0; l < kNumLayers; ++l) store.read (l, shapes[l]);
}

void SynthEngine::setTransport (double bpm, double beat, bool playing) noexcept
{
    tempo = juce::jlimit (20.0, 999.0, bpm);
    songBeat = beat;
    songPlaying = playing;
    voices.setTempo (tempo);
    for (int l = 0; l < kNumLayers; ++l) sequencers[l].beginBlock (params.layers[l], patterns[l], tempo, beat, playing, l == 0 || params.dual());
}

void SynthEngine::updateSequences (const SharedStore<SeqPattern>& store) noexcept
{
    const int revision = store.getRevision();
    if (revision == sequenceRevision) return;
    sequenceRevision = revision;
    for (int l = 0; l < kNumLayers; ++l) store.read (l, patterns[l]);
}

void SynthEngine::startNote (const GeneratedNote& n) noexcept
{
    voices.noteOn ({ n.layer, n.key, n.channel, n.velocity, n.id, n.fine, n.glideFrom, n.glideSeconds });
}

void SynthEngine::noteOff (int key, int channel) noexcept
{
    voices.noteOff (key, channel);
    for (auto& s : sequencers) s.keyUp (key, channel);
}

void SynthEngine::noteOn (int key, int channel, float velocity, bool ignoreLayerChannel) noexcept
{
    const int strength = juce::roundToInt (velocity * 127.0f);
    for (int l = 0; l < (params.dual() ? 2 : 1); ++l)
    {
        const auto& p = params.layers[l].layer;
        const auto inside = [&p] (int v, int low, int high) // works whichever way round the limits are set
        {
            return v >= juce::roundToInt (juce::jmin (p[low], p[high])) && v <= juce::roundToInt (juce::jmax (p[low], p[high]));
        };
        const int wantedChannel = juce::roundToInt (p[layer::channel]);
        if ((ignoreLayerChannel || wantedChannel == 0 || voices.getZones().reaches (wantedChannel, channel))
            && inside (key, layer::keyLow, layer::keyHigh) && inside (strength, layer::velocityLow, layer::velocityHigh))
        {
            if (recorder != nullptr) recorder->push ({ l, key, velocity, sequencers[l].getStep() });
            if (! sequencers[l].takesNotes()) voices.noteOn ({ l, key, channel, velocity });
            sequencers[l].keyDown (key, channel, velocity); // the automation lanes follow the keys as well
        }
    }
}

void SynthEngine::handleMidi (const juce::MidiMessage& m) noexcept
{
    const int ch = m.getChannel();
    if (ch == 0) return;
    if (m.isNoteOn())                noteOn (m.getNoteNumber(), ch, m.getFloatVelocity());
    else if (m.isNoteOff())          noteOff (m.getNoteNumber(), ch);
    else if (m.isPitchWheel())       voices.channel (ch).bend = static_cast<float> (m.getPitchWheelValue() - 8192) / 8192.0f;
    else if (m.isChannelPressure())  voices.channel (ch).pressure = static_cast<float> (m.getChannelPressureValue()) / 127.0f;
    else if (m.isAftertouch())       voices.setPolyPressure (m.getNoteNumber(), ch, static_cast<float> (m.getAfterTouchValue()) / 127.0f);
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        for (int c = 1; c <= kNumMidiChannels; ++c)
            if (voices.getZones().reaches (ch, c)) for (auto& s : sequencers) s.releaseKeys (c);
        if (m.isAllNotesOff()) voices.releaseAll (ch); else voices.silenceAll (ch);
    }
    else if (m.isController())
    {
        const int value = m.getControllerValue();
        if (m.getControllerNumber() == 1)   voices.channel (ch).wheel = static_cast<float> (value) / 127.0f;
        if (m.getControllerNumber() == 11)  voices.channel (ch).expression = static_cast<float> (value) / 127.0f;
        if (m.getControllerNumber() == 74)  voices.channel (ch).slide = juce::jlimit (-1.0f, 1.0f, static_cast<float> (value - 64) / 63.0f);
        if (m.getControllerNumber() == 64)  setPedal (ch, value >= 64);
        if (m.getControllerNumber() == 121)
        {
            setPedal (ch, false);
            auto& c = voices.channel (ch);
            c.bend = c.wheel = c.pressure = c.slide = 0.0f;
            c.expression = 1.0f;
        }
    }
}

void SynthEngine::setPedal (int channel, bool down) noexcept
{
    voices.setSustain (channel, down);
    for (int c = 1; c <= kNumMidiChannels; ++c)
        if (voices.getZones().reaches (channel, c)) for (auto& s : sequencers) s.pedal (c, down);
}

Frame SynthEngine::targetFor (int l) const noexcept
{
    const auto& v = params.layers[l];
    Frame f {};
    const float layerPitch = v.layer[layer::octave] * 12.0f + v.layer[layer::transpose] + v.layer[layer::detune] * 0.01f;
    for (int o = 0; o < kNumOscs; ++o)
    {
        const auto& p = v.osc[o];
        const auto set = [&f, o] (int item, float x) { f[(size_t) fr::oscItem (o, item)] = x; };
        set (fr::pitch, layerPitch + p[osc::octave] * 12.0f + p[osc::semi] + p[osc::fine] * 0.01f);
        set (fr::width, p[osc::width]);   set (fr::level, p[osc::level]);   set (fr::pan, p[osc::pan]);
        set (fr::sub, p[osc::sub]);       set (fr::noise, p[osc::noise]);   set (fr::detune, p[osc::detune]);
        set (fr::spread, p[osc::spread]); set (fr::drift, p[osc::drift]);   set (fr::drive, p[osc::drive]);
        set (fr::position, p[osc::position]); set (fr::spectrum, p[osc::spectrum]); set (fr::warp, p[osc::warpAmount]);
        set (fr::grPosition, p[osc::grPosition]);       set (fr::grSpeed, p[osc::grSpeed]);
        set (fr::grSize, std::log2 (p[osc::grSize]));   set (fr::grDensity, std::log2 (p[osc::grDensity]));
        set (fr::grPosRandom, p[osc::grPosRandom]);     set (fr::grPitch, p[osc::grPitch]);
        set (fr::grPitchRandom, p[osc::grPitchRandom]); set (fr::grScatter, p[osc::grScatter]);
        set (fr::grSpread, p[osc::grSpread]);           set (fr::grShape, p[osc::grShape]);
        set (fr::rsExcitation, p[osc::rsExcitation]);   set (fr::rsHardness, p[osc::rsHardness]);
        set (fr::rsPosition, p[osc::rsPosition]);       set (fr::rsResonance, p[osc::rsResonance]);
        set (fr::rsDecay, std::log2 (p[osc::rsDecay])); set (fr::rsDamping, p[osc::rsDamping]);
        set (fr::rsMaterial, p[osc::rsMaterial]);       set (fr::rsInharmonicity, p[osc::rsInharmonicity]);
        set (fr::rsDensity, p[osc::rsDensity]);         set (fr::rsSpread, p[osc::rsSpread]);
        set (fr::rsFeedback, p[osc::rsFeedback]);
        set (fr::fmDepth, p[osc::fmDepth]);             set (fr::fmFeedback, p[osc::fmFeedback]);
        set (fr::fmTime, std::log2 (p[osc::fmTime]));   set (fr::fmSpread, p[osc::fmSpread]);
        for (int k = 0; k < kNumOperators; ++k) set (fr::fmLevel1 + k, p[osc::fmLevel1 + k]);
    }
    for (int k = 0; k < kNumLinks; ++k) f[(size_t) (fr::link + k)] = v.linkAmount[k];
    for (int k = 0; k < kNumFilters; ++k)
    {
        const auto& p = v.filter[k];
        const auto set = [&f, k] (int item, float x) { f[(size_t) fr::filter (k, item)] = x; };
        set (fr::cutoff, std::log2 (p[flt::cutoff])); set (fr::resonance, p[flt::resonance]); set (fr::keyTrack, p[flt::keyTrack]);
        set (fr::filterDrive, p[flt::drive]);         set (fr::morph, p[flt::morph]);         set (fr::envAmount, p[flt::envAmount]);
        set (fr::modAmount, p[flt::modAmount]);       set (fr::input, p[flt::input]);         set (fr::output, p[flt::output]);
    }
    for (int s = 0; s < kNumFxSlots; ++s)
    {
        f[(size_t) fr::fx (s, fr::fxMix)] = v.fx[s][fxp::mix];
        for (int k = 0; k < kNumFxControls; ++k) f[(size_t) fr::fx (s, fr::fxControl1 + k)] = v.fx[s][fxp::c1 + k];
    }
    f[fr::layerPan] = v.layer[layer::pan];
    const float balance = params.dual() ? params.global[global::balance] : 0.0f;
    f[fr::volume] = juce::Decibels::decibelsToGain (v.layer[layer::volume], kSilenceDb) * juce::jmin (1.0f, 1.0f + (l == 0 ? -balance : balance));
    return f;
}

/** Each layer through its own chain, then both together through the master chain. The sum ends up in the first buffer. */
void SynthEngine::applyEffects (float (&l)[kNumLayers][kChunkSize], float (&r)[kNumLayers][kChunkSize], int n) noexcept
{
    FxSettings settings[kNumFxSlots];
    for (int layer = 0; layer < kNumLayers; ++layer)
    {
        const auto* note = voices.newest (layer); // effects belong to the layer, so its newest note modulates them
        const Frame& f = note != nullptr ? note->getFrame() : layers[layer].end;
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            const auto* p = params.layers[layer].fx[s];
            settings[s].type = static_cast<FxType> (juce::roundToInt (p[fxp::type]));
            settings[s].stereo = static_cast<FxStereo> (juce::roundToInt (p[fxp::stereo]));
            settings[s].mix = f[(size_t) fr::fx (s, fr::fxMix)];
            for (int k = 0; k < kNumFxControls; ++k) settings[s].control[k] = f[(size_t) fr::fx (s, fr::fxControl1 + k)];
        }
        layerFx[layer].process (settings, tempo, l[layer], r[layer], n);
    }
    for (int i = 0; i < n; ++i) { l[0][i] += l[1][i]; r[0][i] += r[1][i]; }
    for (int s = 0; s < kNumFxSlots; ++s)
    {
        const auto* p = params.masterFx[s];
        settings[s].type = static_cast<FxType> (juce::roundToInt (p[fxp::type]));
        settings[s].stereo = static_cast<FxStereo> (juce::roundToInt (p[fxp::stereo]));
        settings[s].mix = p[fxp::mix];
        for (int k = 0; k < kNumFxControls; ++k) settings[s].control[k] = p[fxp::c1 + k];
    }
    masterFx.process (settings, tempo, l[0], r[0], n);
}

void SynthEngine::render (float* left, float* right, int numSamples) noexcept
{
    const Frame targets[kNumLayers] { targetFor (0), targetFor (1) };
    const float volumeTarget = juce::Decibels::decibelsToGain (params.global[global::volume], kSilenceDb);
    const float bypassTarget = params.bypassed() ? 0.0f : 1.0f;
    if (snap)
    {
        for (int l = 0; l < kNumLayers; ++l) layers[l].end = targets[l];
        volume = volumeTarget;
        bypassGain = bypassTarget;
        snap = false;
    }

    for (int pos = 0; pos < numSamples;)
    {
        int n = juce::jmin (kChunkSize, numSamples - pos);
        for (auto& s : sequencers) { s.fire(); n = s.samplesToNext (n); } // the next note begins exactly on its sample
        const auto a = static_cast<float> (1.0 - std::exp (-n / (0.005 * sampleRate))); // 5 ms smoothing
        const auto glide = [a] (float& now, float to) { now += a * (to - now); if (std::abs (to - now) < 1.0e-6f) now = to; };

        for (int l = 0; l < kNumLayers; ++l)
        {
            auto& c = layers[l];
            c.start = c.end;
            for (int i = 0; i < kNumLanes; ++i) c.laneStart[i] = sequencers[l].getLane (i);
            sequencers[l].advance (n);
            for (int i = 0; i < kNumLanes; ++i) c.laneEnd[i] = sequencers[l].getLane (i);
            for (size_t i = 0; i < c.end.size(); ++i) glide (c.end[i], targets[l][i]);
            for (int i = 0; i < kNumLfos; ++i)
            {
                const auto* p = params.layers[l].lfo[i];
                const double beats = kLfoBeats[juce::jlimit (0, kNumLfoSyncs - 1, static_cast<int> (p[lfo::sync]))];
                c.lfoRate[i] = beats > 0.0 ? tempo / (60.0 * beats) : static_cast<double> (p[lfo::rate]);
                c.lfoStart[i] = c.lfoEnd[i];
                if (beats > 0.0 && songPlaying) // follows the song, also when it jumps
                {
                    c.lfoStart[i] = songBeat / beats;
                    c.lfoEnd[i] = c.lfoStart[i];
                }
                c.lfoEnd[i] += c.lfoRate[i] * n / sampleRate;
            }
        }
        songBeat += tempo / 60.0 * n / sampleRate;
        float busL[kNumLayers][kChunkSize] {}, busR[kNumLayers][kChunkSize] {};
        voices.render (layers, params.global[global::tuning], params.global[global::bendRange], busL, busR, n);
        applyEffects (busL, busR, n);
        for (int i = 0; i < n; ++i)
        {
            left[pos + i] = busL[0][i];
            right[pos + i] = busR[0][i];
        }

        const float g0 = volume * bypassGain;
        glide (volume, volumeTarget);
        glide (bypassGain, bypassTarget);
        if (std::abs (bypassGain - bypassTarget) < 1.0e-4f) bypassGain = bypassTarget;
        const float dg = (volume * bypassGain - g0) / static_cast<float> (n);
        for (int i = 0; i < n; ++i)
        {
            const float g = g0 + dg * static_cast<float> (i + 1);
            left[pos + i] *= g;
            right[pos + i] *= g;
        }
        pos += n;
    }
    if (params.bypassed() && bypassGain <= 0.0f)
        voices.silenceAll (0);
}
}
