#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../Randomize/ParameterLocks.h"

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

/** The parameters with everything that is kept outside of them. */
ValueTree PentaforgeProcessor::collect()
{
    auto tree = state.copyState();
    const auto put = [&tree] (const ValueTree& child)
    {
        tree.removeChild (tree.getChildWithName (child.getType()), nullptr);
        tree.appendChild (child, nullptr);
    };
    put (wavetables.save());
    put (samples.save());
    put (patches.save());
    put (shapes.save());
    put (sequences.save());
    return tree;
}

/** The reverse. Returns messages about what could not be found. */
StringArray PentaforgeProcessor::distribute (ValueTree tree)
{
    const auto take = [&tree] (const char* type)
    {
        auto child = tree.getChildWithName (type); // projects from before it existed have none
        tree.removeChild (child, nullptr);         // held by the stores, not by the parameters
        return child;
    };
    auto problems = wavetables.load (take (penta::WavetableStore::kTreeType));
    problems.addArray (samples.load (take (penta::SampleStore::kTreeType)));
    patches.load (take (penta::FmPatchStore::kTreeType));
    shapes.load (take (penta::ModShapeStore::kTreeType));
    sequences.load (take (penta::SeqPattern::kTreeType));
    state.replaceState (tree);
    return problems;
}

void PentaforgeProcessor::getStateInformation (MemoryBlock& dest)
{
    auto tree = collect();
    tree.setProperty ("stateVersion", kStateVersion, nullptr);
    tree.setProperty ("editorScale", editorScale.load(), nullptr);
    tree.setProperty ("presetKey", presetKey, nullptr);
    tree.setProperty ("presetName", presetName, nullptr);
    if (const auto xml = tree.createXml()) copyXmlToBinary (*xml, dest);
}

void PentaforgeProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return; // damaged or foreign data: keep current sound

    auto tree = ValueTree::fromXml (*xml);
    editorScale = static_cast<float> (tree.getProperty ("editorScale", 0.0f));
    presetKey = tree.getProperty ("presetKey").toString();
    presetName = tree.getProperty ("presetName", "Project").toString();
    const auto problems = distribute (tree);
    {
        const ScopedLock s (problemLock);
        loadProblems = problems;
    }
    undo.clear();
}

//==============================================================================
namespace
{
/** Belong to the instrument and the player rather than to a sound. */
StringArray setupParameters()
{
    using namespace penta;
    StringArray list;
    for (int p : { global::volume, global::tuning, global::bendRange, global::polyphony, global::bypass, global::mpe, global::mpeLower, global::mpeUpper, global::mpeBend }) list.add (ids::global (p));
    return list;
}
}

ValueTree PentaforgeProcessor::getSound()
{
    auto tree = collect();
    tree.removeAllProperties (nullptr);
    for (const auto& id : setupParameters()) tree.removeChild (tree.getChildWithProperty ("id", id), nullptr);
    return tree;
}

StringArray PentaforgeProcessor::setSound (const ValueTree& sound)
{
    auto tree = sound.createCopy();
    const auto now = state.copyState();
    if (now.hasProperty (penta::ParameterLocks::kProperty)) tree.setProperty (penta::ParameterLocks::kProperty, now.getProperty (penta::ParameterLocks::kProperty), nullptr);
    for (const auto& id : setupParameters())
    {
        tree.removeChild (tree.getChildWithProperty ("id", id), nullptr);
        ValueTree node ("PARAM");
        node.setProperty ("id", id, nullptr);
        node.setProperty ("value", state.getRawParameterValue (id)->load(), nullptr);
        tree.appendChild (node, nullptr);
    }
    return distribute (tree);
}

String PentaforgeProcessor::loadPreset (int index)
{
    if (! isPositiveAndBelow (index, static_cast<int> (presets.all().size()))) return {};
    const auto preset = presets.all()[static_cast<size_t> (index)];
    StringArray problems;
    const auto sound = presets.read (preset, problems);
    if (! sound.isValid()) return problems.joinIntoString ("\n");
    const auto before = getSound();
    problems.addArray (setSound (sound));
    undo.changeSound (before, getSound(), [this] (const ValueTree& t) { setSound (t); }, "Preset " + preset.name);
    presetKey = preset.key();
    presetName = preset.name;
    return problems.joinIntoString ("\n");
}

void PentaforgeProcessor::stepPreset (int direction)
{
    const int count = static_cast<int> (presets.all().size());
    if (count == 0) return;
    const int now = presets.indexOf (presetKey);
    loadPreset (now < 0 ? 0 : (now + direction + count) % count);
}

void PentaforgeProcessor::randomise (int layer, bool bothLayers)
{
    const auto before = getSound();
    penta::Randomizer randomizer ({ state, wavetables, samples, patches, shapes, sequences }, random);
    for (int l = 0; l < penta::kNumLayers; ++l)
        if (bothLayers || l == layer) randomizer.run (l, randomOptions);
    undo.changeSound (before, getSound(), [this] (const ValueTree& t) { setSound (t); }, "Random");
}

void PentaforgeProcessor::compare (int slot)
{
    if (slot == compareSlot) return;
    const auto current = getSound();
    if (otherSound.isValid()) setSound (otherSound); // the first time both are the same
    otherSound = current;
    compareSlot = slot;
}

StringArray PentaforgeProcessor::takeLoadProblems()
{
    const ScopedLock s (problemLock);
    return std::exchange (loadProblems, {});
}

AudioProcessorEditor* PentaforgeProcessor::createEditor() { return new PentaforgeEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PentaforgeProcessor(); }
