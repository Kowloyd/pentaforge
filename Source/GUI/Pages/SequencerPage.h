#pragma once
#include "LayerView.h"
#include "../MatrixControls.h"
#include "../StepEditor.h"

namespace penta
{
/** A drop-down with its name in front. */
struct NamedChoice final : juce::Component
{
    NamedChoice (State&, const juce::String& parameterID, const juce::String& name, int nameWidth = 96);
    void resized() override;
    void enablementChanged() override;
    juce::Label title;
    Choice choice;
    const int width;
};

/** The 32-step sequencer, the arpeggiator and their clock. */
class SequencerPage final : public LayerView
{
public:
    SequencerPage (State&, int layer, EditorContext&);
    ~SequencerPage() override;
    void resized() override;

private:
    void refresh() override;
    void showField (int);
    void edit (const std::function<void (SeqPattern&)>&, const juce::String& name);
    void setRecording (bool);
    void takeRecordedNotes();
    void openFile();
    void saveFile();
    void say (const juce::String&, bool isProblem);

    EditorContext& context;
    Panel seqPanel, arpPanel, clockPanel { "CLOCK" };
    StepEditor steps;
    ChoiceRow mode, start;
    juce::TextButton record { "RECORD" }, randomise { "RANDOM" }, clear { "CLEAR" }, load { "LOAD" }, save { "SAVE" };
    juce::TextButton fields[kNumSeqFields]; // the first one, ON, has the row of step buttons instead
    NamedChoice seqRate, direction;
    Knob length, seqSwing;
    juce::Label hint;

    Toggle arpOn;
    NamedChoice arpMode, arpRate, arpVelocity, arpLength;
    ChoiceRow latch;
    Knob octaves, gate, arpSwing;
    ChoiceRow clockSource;
    Knob tempo;
    std::unique_ptr<juce::FileChooser> dialog;
    bool recording = false;
    juce::String message;
    juce::uint32 messageUntil = 0;
};
}
