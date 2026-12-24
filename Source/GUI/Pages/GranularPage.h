#pragma once
#include "LayerView.h"
#include "../../SampleManager/SampleLibrary.h"

namespace penta
{
/** The sample with its start, end and loop. Drag a marker to move it; the sound changes on release. */
class SampleView final : public juce::Component
{
public:
    std::function<void (const SampleZone&)> onChange;
    /** current is the zone being edited; the others are drawn as thin borders. */
    void show (SampleMapPtr, int current);
    void setPosition (float position, float random);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    enum class Marker { none, start, end, loopStart, loopEnd };
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (12.0f, 10.0f).withTrimmedTop (16.0f); }
    float xFor (int frame) const;
    int frameAt (float x) const;
    Marker nearest (float x) const;
    int& valueOf (Marker);
    SampleMapPtr map;
    int index = 0;
    SampleZone zone; // the copy being dragged
    Marker dragged = Marker::none;
    float position = 0.0f, random = 0.0f;
};

/** A plain list whose rows are texts. */
class TextList final : public juce::Component, private juce::ListBoxModel
{
public:
    TextList (const juce::String& title, const juce::String& textWhenEmpty);
    std::function<void (int)> onSelect, onOpen; // one click, and double click or Return
    void setRows (juce::StringArray);
    void select (int row);
    int selected() const { return list.getSelectedRow(); }
    void resized() override { list.setBounds (getLocalBounds()); }

private:
    int getNumRows() override { return rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void selectedRowsChanged (int row) override                          { if (! updating && onSelect && row >= 0) onSelect (row); }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { if (onOpen) onOpen (row); }
    void returnKeyPressed (int row) override                             { if (onOpen && row >= 0) onOpen (row); }
    void paintOverChildren (juce::Graphics&) override;
    juce::StringArray rows;
    juce::String emptyText;
    juce::ListBox list;
    bool updating = false;
};

/** Everything about the Granular engine: grain settings, the sample browser and the zones. */
class GranularPage final : public LayerView, public juce::FileDragAndDropTarget
{
public:
    GranularPage (State&, int layer, EditorContext&);
    void resized() override;
    void showOscillator (int);

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

    // Also used by the tests
    void addFiles (const juce::Array<juce::File>&, bool replace);
    void slice (int pieces); // 0: at each hit
    juce::String getStatus() const { return status.getText(); }

private:
    void refresh() override;
    void refreshEnablement();
    SampleMapPtr map() const { return context.samples.get (layer, oscillator); }
    void change (std::vector<SampleZone>);
    void changeZone (const std::function<void (SampleZone&)>&);
    const SampleZone* zone() const;
    void browse (const juce::File&);
    void openRow (int);
    void say (const juce::String&, bool problem = false);
    void say (const juce::StringArray& problems, const juce::String& success);
    void locate();
    void package();
    juce::TextButton& button (Panel&, const juce::String&, const juce::String& tip, std::function<void()>);
    static void inRow (juce::Rectangle<int>, std::initializer_list<juce::Component*>);

    EditorContext& context;
    int oscillator = 0, selectedZone = 0, revision = -1;
    juce::File folder;
    juce::Array<juce::File> entries; // what the browser rows stand for
    SampleMapPtr shown; // keeps zone() valid between refreshes

    /** The parameters of one oscillator; one set exists for each, and one is visible. */
    struct GrainControls final : juce::Component
    {
        GrainControls (State&, int layer, int oscillator);
        void resized() override;
        juce::OwnedArray<Choice> choices;
        juce::OwnedArray<juce::Label> titles;
        juce::OwnedArray<Knob> knobs;
    };
    Panel viewPanel, grainPanel, browserPanel { "SAMPLES" }, zonePanel { "ZONES" };
    SampleView view;
    juce::OwnedArray<GrainControls> controls;
    TextList files { "Files", "No WAV or AIFF files here" }, zones { "Zones", "Add a sample above, or drop one here" };
    juce::Label path, status, memory;
    juce::Slider root, low, high, tune, gain;
    juce::ComboBox slicing;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::TextButton* oscButtons[kNumOscs] {};
    juce::TextButton *upButton, *homeButton, *addButton, *replaceButton, *loopButton, *reverseButton, *removeButton, *mapButton, *detectButton, *locateButton, *collectButton, *packButton, *factoryButton;
    std::unique_ptr<juce::FileChooser> dialog;
};
}
