#pragma once
#include "LayerView.h"
#include "../TableChoice.h"
#include "../../WavetableEditor/WavetableTools.h"

namespace penta
{
/** Draw on it to change the current frame. */
class WaveCanvas final : public juce::Component
{
public:
    std::function<void()> onStart, onEnd;
    std::function<void (Wavetable::Frame)> onDraw;
    void show (Wavetable::FramePtr f) { frame = std::move (f); repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { if (onStart) onStart(); last = e.position; stroke (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { stroke (e.position); }
    void mouseUp (const juce::MouseEvent&) override     { if (onEnd) onEnd(); }
private:
    void stroke (juce::Point<float>);
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (12.0f, 10.0f); }
    Wavetable::FramePtr frame;
    juce::Point<float> last;
};

/** The first 64 harmonics as bars, on a scale of 60 dB. Drag to set them. */
class HarmonicCanvas final : public juce::Component
{
public:
    static constexpr int kBars = 64;
    std::function<void()> onStart, onEnd;
    std::function<void (Wavetable::Frame)> onDraw;
    void show (Wavetable::FramePtr);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { if (onStart) onStart(); last = e.position; stroke (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { stroke (e.position); }
    void mouseUp (const juce::MouseEvent&) override     { if (onEnd) onEnd(); }
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent&) override   { hovered = 0; repaint(); }
private:
    void stroke (juce::Point<float>);
    int barAt (float x) const;
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (12.0f, 10.0f).withTrimmedBottom (18.0f); }
    Wavetable::FramePtr frame;
    tools::Spectrum spectrum { 1 };
    juce::Point<float> last;
    int hovered = 0;
};

/** All frames, one behind the other. Click or drag to choose one. */
class FrameStack final : public juce::Component
{
public:
    std::function<void (int)> onChoose;
    void show (WavetablePtr, int selected);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { choose (e); }
    void mouseDrag (const juce::MouseEvent& e) override { choose (e); }
private:
    void choose (const juce::MouseEvent&);
    WavetablePtr table;
    int selected = 0;
};

class WavetablePage final : public LayerView, public juce::FileDragAndDropTarget
{
public:
    WavetablePage (State&, int layer, EditorContext&);
    void resized() override;
    void showOscillator (int);

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override { import (juce::File (files[0]), false); }

    // Also used by the tests
    void import (const juce::File&, bool resynthesise);
    void save();
    void setFrame (int);
    void makeFromFormula();
    juce::TextEditor formula, name;
    juce::String getStatus() const { return status.getText(); }

private:
    using FrameEdit = std::function<void (Wavetable::Frame&)>;
    void refresh() override;
    WavetablePtr table() const { return context.tables.get (layer, oscillator); }
    void change (WavetablePtr); // one undo step; null is ignored
    void processFrames (const FrameEdit&);
    void chooseFile (bool resynthesise);
    void exportFile();
    void write (const juce::File&);
    void say (const juce::String&, bool problem = false);
    juce::TextButton& button (Panel&, const juce::String& text, const juce::String& tip, std::function<void()>);
    static void inRow (juce::Rectangle<int>, std::initializer_list<juce::Component*>);

    EditorContext& context;
    int oscillator = 0, frame = 0, revision = -1;
    WavetablePtr beforeDrag;
    Wavetable::FramePtr clipboard;

    Panel wavePanel, harmonicPanel, tablePanel { "TABLE" }, framePanel { "FRAMES" }, shapePanel { "FORMULA AND PROCESSING" };
    WaveCanvas canvas;
    HarmonicCanvas harmonics;
    FrameStack stack;
    TableChoice chooser;
    juce::Slider frameSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Slider morphFrom { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, morphTo { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    juce::ComboBox count, size;
    juce::Label status, frameLabel, countLabel, sizeLabel, morphLabel, hint;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::TextButton* oscButtons[kNumOscs] {};
    juce::TextButton *saveButton, *importButton, *resynthButton, *exportButton, *copyButton, *pasteButton, *addButton, *removeButton,
                     *crossfadeButton, *spectralButton, *thisFrame, *allFrames, *makeButton, *smoothButton, *normaliseButton, *alignButton;
    std::unique_ptr<juce::FileChooser> dialog;
};
}
