#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace penta
{
/** Undo for edits made in the interface: one step per gesture. Host automation sends no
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

private:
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
        history.beginNewTransaction (q->getName (64));
        history.perform (new Change (*q, old, q->getValue()));
    }

    juce::AudioProcessor& processor;
    juce::UndoManager history;
    std::vector<float> before;
    bool replaying = false;
};
}
