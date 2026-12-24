#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Engines/FmMatrix/FmPatch.h"
#include "../Engines/Wavetable/WavetableStore.h"
#include "../Envelopes/ModShapes.h"
#include "../SampleManager/SampleStore.h"
#include "../Utilities/SharedStore.h"

namespace penta
{
/** Undo for edits made in the interface, to parameters and to wavetables: one step per gesture. Host automation sends no
    gestures from us, so playing back a song never fills or disturbs the history. */
class ParameterUndo final : private juce::AudioProcessorParameter::Listener
{
public:
    explicit ParameterUndo (juce::AudioProcessor& p) : processor (p)
    {
        for (auto* q : processor.getParameters()) q->addListener (this);
        before.resize (static_cast<size_t> (processor.getParameters().size()), 0.0f);
    }
    ~ParameterUndo() override
    {
        for (auto* q : processor.getParameters()) q->removeListener (this);
    }

    void undo()          { const juce::ScopedValueSetter<bool> s (replaying, true); history.undo(); }
    void redo()          { const juce::ScopedValueSetter<bool> s (replaying, true); history.redo(); }
    bool canUndo() const { return history.canUndo(); }
    bool canRedo() const { return history.canRedo(); }
    void clear()         { history.clearUndoHistory(); }

    /** Puts a new wavetable in place and remembers the old one. For a drag, set tables live and
        call this once at the end with the table from before the drag. */
    void changeTable (WavetableStore& store, int layer, int oscillator, WavetablePtr oldTable, WavetablePtr newTable)
    {
        if (oldTable == newTable || newTable == nullptr) return;
        history.beginNewTransaction ("Wavetable");
        history.perform (new TableChange (store, layer, oscillator, std::move (oldTable), std::move (newTable)));
    }

    /** The same for samples; a null map empties the slot. */
    void changeSamples (SampleStore& store, int layer, int oscillator, SampleMapPtr newMap)
    {
        auto oldMap = store.get (layer, oscillator);
        if (oldMap == newMap) return;
        history.beginNewTransaction ("Samples");
        history.perform (new SampleChange (store, layer, oscillator, std::move (oldMap), std::move (newMap)));
    }

    /** For a drag, set patches live and call this once at the end with the one from before. */
    void changePatch (FmPatchStore& store, int layer, int oscillator, const FmPatch& oldPatch, const FmPatch& newPatch)
    {
        if (oldPatch == newPatch) return;
        history.beginNewTransaction ("FM patch");
        history.perform (new PatchChange (store, layer, oscillator, oldPatch, newPatch));
    }

    void changeShapes (ModShapeStore& store, int layer, const ModShapes& oldShapes, const ModShapes& newShapes)
    {
        if (oldShapes == newShapes) return;
        history.beginNewTransaction ("Modulation shape");
        history.perform (new ShapeChange (store, layer, oldShapes, newShapes));
    }

    /** A completely new sound, for presets and RANDOM. apply puts one in place; the new one already is. */
    void changeSound (const juce::ValueTree& from, const juce::ValueTree& to, std::function<void (const juce::ValueTree&)> apply, const juce::String& name)
    {
        history.beginNewTransaction (name);
        history.perform (new SoundChange (from, to, std::move (apply)));
    }

    /** Several parameter changes as one step. */
    struct Group
    {
        Group (ParameterUndo& u, const juce::String& name) : owner (u) { owner.history.beginNewTransaction (name); owner.grouped = true; }
        ~Group() { owner.grouped = false; }
        ParameterUndo& owner;
    };

    /** For anything kept in a SharedStore. */
    template <typename T> void changeShared (SharedStore<T>& store, int layer, const T& from, const T& to, const juce::String& name)
    {
        if (from == to) return;
        history.beginNewTransaction (name);
        history.perform (new SharedChange<T> (store, layer, from, to));
    }

private:
    struct SoundChange final : juce::UndoableAction
    {
        SoundChange (juce::ValueTree a, juce::ValueTree b, std::function<void (const juce::ValueTree&)> f) : from (std::move (a)), to (std::move (b)), apply (std::move (f)) {}
        bool perform() override { if (done) apply (to); done = true; return true; }
        bool undo() override    { apply (from); return true; }
        juce::ValueTree from, to;
        std::function<void (const juce::ValueTree&)> apply;
        bool done = false; // the first time the sound is there already
    };

    template <typename T> struct SharedChange final : juce::UndoableAction
    {
        SharedChange (SharedStore<T>& s, int l, const T& a, const T& b) : store (s), layer (l), from (a), to (b) {}
        bool perform() override { store.set (layer, to); return true; }
        bool undo() override    { store.set (layer, from); return true; }
        SharedStore<T>& store;
        int layer;
        T from, to;
    };

    struct ShapeChange final : juce::UndoableAction
    {
        ShapeChange (ModShapeStore& s, int l, const ModShapes& a, const ModShapes& b) : store (s), layer (l), from (a), to (b) {}
        bool perform() override { store.set (layer, to); return true; }
        bool undo() override    { store.set (layer, from); return true; }
        ModShapeStore& store;
        int layer;
        ModShapes from, to;
    };

    struct PatchChange final : juce::UndoableAction
    {
        PatchChange (FmPatchStore& s, int l, int o, const FmPatch& a, const FmPatch& b) : store (s), layer (l), oscillator (o), from (a), to (b) {}
        bool perform() override { store.set (layer, oscillator, to); return true; }
        bool undo() override    { store.set (layer, oscillator, from); return true; }
        FmPatchStore& store;
        int layer, oscillator;
        FmPatch from, to;
    };

    struct SampleChange final : juce::UndoableAction
    {
        SampleChange (SampleStore& s, int l, int o, SampleMapPtr a, SampleMapPtr b) : store (s), layer (l), oscillator (o), from (std::move (a)), to (std::move (b)) {}
        bool perform() override { store.set (layer, oscillator, to); return true; }
        bool undo() override    { store.set (layer, oscillator, from); return true; }
        SampleStore& store;
        int layer, oscillator;
        SampleMapPtr from, to;
    };

    struct TableChange final : juce::UndoableAction
    {
        TableChange (WavetableStore& s, int l, int o, WavetablePtr a, WavetablePtr b) : store (s), layer (l), oscillator (o), from (std::move (a)), to (std::move (b)) {}
        bool perform() override { store.set (layer, oscillator, to); return true; }
        bool undo() override    { store.set (layer, oscillator, from); return true; }
        WavetableStore& store;
        int layer, oscillator;
        WavetablePtr from, to;
    };

    struct Change final : juce::UndoableAction
    {
        Change (juce::AudioProcessorParameter& q, float a, float b) : target (q), from (a), to (b) {}
        bool perform() override { apply (to); return true; }
        bool undo() override    { apply (from); return true; }
        void apply (float v)
        {
            if (juce::approximatelyEqual (target.getValue(), v)) return;
            target.beginChangeGesture(); // lets the host record the change
            target.setValueNotifyingHost (v);
            target.endChangeGesture();
        }
        juce::AudioProcessorParameter& target;
        float from, to;
    };

    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int index, bool starting) override
    {
        if (replaying) return;
        auto* q = processor.getParameters()[index];
        auto& old = before[static_cast<size_t> (index)];
        if (starting) { old = q->getValue(); return; }
        if (juce::approximatelyEqual (old, q->getValue())) return;
        if (! grouped) history.beginNewTransaction (q->getName (64));
        history.perform (new Change (*q, old, q->getValue()));
    }

    juce::AudioProcessor& processor;
    juce::UndoManager history;
    std::vector<float> before;
    bool replaying = false, grouped = false;
};
}
