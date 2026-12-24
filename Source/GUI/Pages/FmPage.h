#pragma once
#include "LayerView.h"
#include "../NumberField.h"
#include "../SampleButton.h"
#include "../TableChoice.h"

namespace penta
{
/** The connections as a grid: a row drives the columns, and the last column is what is heard.
    Drag a cell up to connect. */
class FmMatrixView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onStart, onEnd;
    std::function<void (const FmPatch&)> onChange;
    std::function<void()> onSelect;
    void show (const FmPatch&);
    int selectedFrom() const { return row; }
    int selectedTo() const   { return column; } // kNumOperators: the output

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> cell (int from, int to) const;
    float& valueOf (int from, int to);
    FmPatch patch;
    int row = 1, column = 0;
    float startValue = 0.0f;
    bool dragging = false;
};

/** The FM Matrix engine: six operators and their connections. */
class FmPage final : public LayerView
{
public:
    FmPage (State&, int layer, EditorContext&);
    void resized() override;
    void showOscillator (int);

private:
    /** Parameters of one oscillator; one set exists for each, and one is visible. */
    struct Controls final : juce::Component
    {
        Controls (State&, int layer, int oscillator);
        juce::OwnedArray<Fader> levels;
        juce::OwnedArray<Knob> knobs;
    };
    struct Row
    {
        juce::Label number;
        juce::ComboBox wave;
        juce::OwnedArray<NumberField> fields;
    };
    void refresh() override;
    void live (const std::function<void (FmPatch&)>&);  // changes the sound now
    void once (const std::function<void (FmPatch&)>&);  // the same as one undo step
    void begin() { before = context.patches.get (layer, oscillator); }
    void finish() { context.undo.changePatch (context.patches, layer, oscillator, before, context.patches.get (layer, oscillator)); }

    EditorContext& context;
    int oscillator = 0, revision = -1;
    FmPatch before;
    Panel matrixPanel, operatorPanel, soundPanel { "SOUND" };
    FmMatrixView matrix;
    juce::TextButton oscButtons[kNumOscs], types[4];
    juce::ComboBox algorithm;
    juce::Label selection, hint, headings[11], tableTitle, sampleTitle;
    juce::OwnedArray<Row> rows;
    juce::OwnedArray<Controls> controls;
    WaveformDisplay wave;
    juce::OwnedArray<TableChoice> tables;
    juce::OwnedArray<SampleButton> samples;
};
}
