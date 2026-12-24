#pragma once
#include "PluginProcessor.h"
#include "../GUI/Displays.h"
#include "../GUI/KeyboardView.h"
#include "../GUI/PentaLookAndFeel.h"

/** Window frame: a fixed 1500 x 1000 design, scaled as a whole from 50 % to 150 %. */
class PentaforgeEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int kWidth = 1500, kHeight = 1000;

    explicit PentaforgeEditor (PentaforgeProcessor&);
    ~PentaforgeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void setScale (float);
    void showPage (int index);
    void showLayer (int layer);
    int getNumPages() const { return pages.size(); }

private:
    struct Canvas final : juce::Component { void paint (juce::Graphics&) override; };

    void addPage (const juce::String& name, juce::Component*);
    template <typename View, typename... Args> void addLayerPage (const juce::String& name, Args&...);
    void timerCallback() override;

    PentaforgeProcessor& processor;
    penta::EditorContext context;
    penta::PentaLookAndFeel look;
    juce::TooltipWindow tooltips { this };
    Canvas canvas;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::OwnedArray<juce::Component> pages;
    std::vector<std::function<void (int)>> layerListeners;
    juce::TextButton layerButtons[penta::kNumLayers];
    int layer = 0;
    juce::TextButton undo { "UNDO" }, redo { "REDO" }, bypass { "BYPASS" };
    juce::TextButton previous { "<" }, preset, next { ">" }, compare[2];
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment;
    juce::ComboBox scale;
    juce::Label cpu, voices;
    penta::KeyboardView keyboard;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PentaforgeEditor)
};
