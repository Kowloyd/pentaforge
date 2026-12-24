#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

PentaforgeProcessor::PentaforgeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "PentaforgeState", penta::ParameterManager::createLayout()),
      undo (*this),
      parameters (state)
{
}

void PentaforgeProcessor::prepareToPlay (double sampleRate, int maximumBlockSize)
{
    synth.setRecorder (&toGui.played);
    synth.prepare (sampleRate);
    monoScratch.assign (static_cast<size_t> (jmax (1, maximumBlockSize)), 0.0f);
}

void PentaforgeProcessor::reset() { synth.reset(); }

bool PentaforgeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return l.getMainInputChannelSet().isDisabled() && (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono());
}

double PentaforgeProcessor::getTailLengthSeconds() const 
{
    penta::ParameterValues v;
    parameters.read (v);
    const auto release = [&] (int l)
    {
        const auto* p = v.layers[l].env[0];
        if (p[penta::env::type] < 0.5f) return p[penta::env::release];
        const auto e = shapes.get (l).envelope[0];
        float total = 0.0f;
        for (int i = e.sustainPoint() + 1; i < e.numPoints(); ++i) total += e.point[i].time;
        return total;
    };
    bool effects = false;
    for (int s = 0; s < penta::kNumFxSlots; ++s)
        effects = effects || v.masterFx[s][penta::fxp::type] > 0.5f || v.layers[0].fx[s][penta::fxp::type] > 0.5f || (v.dual() && v.layers[1].fx[s][penta::fxp::type] > 0.5f);
    return jmax (release (0), v.dual() ? release (1) : 0.0f) + (effects ? 10.0 : 0.0); // room for echoes and reverbs
}

void PentaforgeProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    const auto started = Time::getHighResolutionTicks();
    const ScopedNoDenormals noDenormals;
    parameters.read (synth.values());
    synth.valuesChanged();
    synth.setTables (wavetables.acquire());
    synth.setSamples (samples.acquire());
    synth.updatePatches (patches);
    synth.updateShapes (shapes);
    synth.updateSequences (sequences);
    double tempo = 120.0, beat = 0.0; // when the host does not say
    bool playing = false;
    if (auto* transport = getPlayHead())
        if (const auto position = transport->getPosition())
        {
            if (const auto bpm = position->getBpm()) tempo = *bpm;
            if (const auto ppq = position->getPpqPosition()) { beat = *ppq; playing = position->getIsPlaying(); }
        }
    synth.setTransport (tempo, beat, playing);
    const int total = buffer.getNumSamples();

    penta::NoteQueue::Event key;
    while (screenKeys.pop (key))
    {
        if (key.velocity > 0.0f) synth.noteOn (key.note, 1, key.velocity, true);
        else                     synth.noteOff (key.note, 1);
    }

    if (total > 0 && buffer.getNumChannels() > 0)
    {
        const bool mono = buffer.getNumChannels() < 2;
        const int limit = mono ? static_cast<int> (monoScratch.size()) : total;
        auto* left = buffer.getWritePointer (0);
        auto* right = mono ? nullptr : buffer.getWritePointer (1);

        const auto renderTo = [&] (int from, int to)
        {
            while (from < to)
            {
                const int n = jmin (limit, to - from);
                auto* r = mono ? monoScratch.data() : right + from;
                synth.render (left + from, r, n);
                if (mono)
                    for (int i = 0; i < n; ++i) left[from + i] = 0.5f * (left[from + i] + r[i]);
                from += n;
            }
        };

        int pos = 0;
        for (const auto meta : midi) // notes start on their exact sample
        {
            const int at = jlimit (pos, total, meta.samplePosition);
            renderTo (pos, at);
            pos = at;
            if (meta.numBytes <= 3) // short messages never allocate; SysEx is ignored
                synth.handleMidi (meta.getMessage());
        }
        renderTo (pos, total);
        toGui.pushAudio (left, mono ? left : right, total);
        for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, total);
    }
    wavetables.release();
    samples.release();
    midi.clear();

    toGui.activeVoices.store (synth.voices.countActive(), std::memory_order_relaxed);
    for (int l = 0; l < penta::kNumLayers; ++l) toGui.sequencerStep[l].store (synth.getSequencerStep (l), std::memory_order_relaxed);
    for (int l = 0; l < penta::kNumLayers; ++l)
        for (int i = 0; i < penta::kNumLfos; ++i) toGui.lfo[l][i].store (synth.voices.getLfo (l, i), std::memory_order_relaxed);
    for (int n = 0; n < 128; ++n)
        toGui.heldNotes[static_cast<size_t> (n)].store (synth.voices.isNoteHeld (n), std::memory_order_relaxed);

    if (total > 0 && getSampleRate() > 0.0)
    {
        const auto used = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - started);
        const auto load = static_cast<float> (used * getSampleRate() / total);
        const auto old = toGui.cpuLoad.load (std::memory_order_relaxed);
        toGui.cpuLoad.store (old + 0.1f * (load - old), std::memory_order_relaxed);
    }
}

void PentaforgeProcessor::getStateInformation (MemoryBlock& dest)
{
    auto tree = state.copyState();
    tree.setProperty ("stateVersion", kStateVersion, nullptr);
    tree.setProperty ("editorScale", editorScale.load(), nullptr);
    tree.removeChild (tree.getChildWithName (penta::WavetableStore::kTreeType), nullptr);
    tree.appendChild (wavetables.save(), nullptr);
    tree.removeChild (tree.getChildWithName (penta::SampleStore::kTreeType), nullptr);
    tree.appendChild (samples.save(), nullptr);
    tree.removeChild (tree.getChildWithName (penta::FmPatchStore::kTreeType), nullptr);
    tree.appendChild (patches.save(), nullptr);
    tree.removeChild (tree.getChildWithName (penta::ModShapeStore::kTreeType), nullptr);
    tree.appendChild (shapes.save(), nullptr);
    tree.removeChild (tree.getChildWithName (penta::SeqPattern::kTreeType), nullptr);
    tree.appendChild (sequences.save(), nullptr);
    if (const auto xml = tree.createXml()) copyXmlToBinary (*xml, dest);
}

void PentaforgeProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return; // damaged or foreign data: keep current sound

    auto tree = ValueTree::fromXml (*xml);
    editorScale = static_cast<float> (tree.getProperty ("editorScale", 0.0f));
    {
        auto problems = wavetables.load (tree.getChildWithName (penta::WavetableStore::kTreeType)); // projects before version 2 have none
        problems.addArray (samples.load (tree.getChildWithName (penta::SampleStore::kTreeType)));
        const ScopedLock s (problemLock);
        loadProblems = problems;
    }
    tree.removeChild (tree.getChildWithName (penta::WavetableStore::kTreeType), nullptr); // held by the stores, not by the parameters
    tree.removeChild (tree.getChildWithName (penta::SampleStore::kTreeType), nullptr);
    patches.load (tree.getChildWithName (penta::FmPatchStore::kTreeType));
    tree.removeChild (tree.getChildWithName (penta::FmPatchStore::kTreeType), nullptr);
    shapes.load (tree.getChildWithName (penta::ModShapeStore::kTreeType));
    tree.removeChild (tree.getChildWithName (penta::ModShapeStore::kTreeType), nullptr);
    sequences.load (tree.getChildWithName (penta::SeqPattern::kTreeType));
    tree.removeChild (tree.getChildWithName (penta::SeqPattern::kTreeType), nullptr);
    state.replaceState (tree);
    undo.clear();
}

StringArray PentaforgeProcessor::takeLoadProblems()
{
    const ScopedLock s (problemLock);
    return std::exchange (loadProblems, {});
}

AudioProcessorEditor* PentaforgeProcessor::createEditor() { return new PentaforgeEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PentaforgeProcessor(); }
