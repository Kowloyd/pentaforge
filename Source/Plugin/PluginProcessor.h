#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Core/ParameterManager.h"
#include "../Core/ParameterUndo.h"
#include "../Core/SynthEngine.h"
#include "../Utilities/AudioToGui.h"

class PentaforgeProcessor final : public juce::AudioProcessor
{
public:
    PentaforgeProcessor();

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter (penta::ids::global (penta::global::bypass)); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Pentaforge"; }
    bool acceptsMidi() const override           { return true; }
    bool producesMidi() const override          { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override                             { return 1; }
    int getCurrentProgram() override                          { return 0; }
    void setCurrentProgram (int) override                     {}
    const juce::String getProgramName (int) override          { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState state;
    penta::ParameterUndo undo;
    penta::WavetableStore wavetables;
    penta::SampleStore samples;
    penta::FmPatchStore patches;
    penta::ModShapeStore shapes;
    penta::SharedStore<penta::SeqPattern> sequences;
    penta::AudioToGui toGui;
    penta::NoteQueue screenKeys;
    std::atomic<float> editorScale { 0.0f }; // 0: not chosen yet

    /** Problems found while loading a project, for the editor to show once. */
    juce::StringArray takeLoadProblems();

private:
    juce::CriticalSection problemLock;
    juce::StringArray loadProblems;
    static constexpr int kStateVersion = 6; // 2 added wavetables, 3 samples, 4 FM patches, 5 modulation shapes, 6 sequences
    penta::ParameterManager parameters;
    penta::SynthEngine synth;
    std::vector<float> monoScratch; // second channel when the host asks for mono

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PentaforgeProcessor)
};
