#pragma once
#include "Displays.h"

namespace penta
{
/** An envelope, produced by running the real one, with handles to change it. AHDSR handles set
    parameters. In Points mode: drag points and the lines between them, double-click to add or
    remove a point, right-click for sustain and loop. */
class EnvelopeEditor final : public ParameterDisplay
{
public:
    EnvelopeEditor (State&, EditorContext&, int layer, int envelope);
    void setEnvelope (int e) { index = e; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    struct Handle { juce::Point<float> at; int across, down; }; // which parameters it moves; -1 for none
    void draw (juce::Graphics&, juce::Rectangle<float>, const LayerValues&) override;
    void drawPoints (juce::Graphics&, juce::Rectangle<float>, const EnvelopePoints&);
    int extraRevision() const override { return context.shapes.getRevision(); }
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (12.0f, 10.0f); }
    bool usesPoints() const { return currentChoice (state, ids::env (layer, index, env::type)) == 1; }
    std::vector<Handle> handles (const float* values) const;
    std::vector<juce::Point<float>> places (const EnvelopePoints&, float& unit) const;
    void change (const std::function<void (EnvelopePoints&)>&);
    void showPointMenu (int point);

    State& state;
    EditorContext& context;
    int index;
    // While dragging
    int held = -1, heldLine = -1;
    float unitAtStart = 1.0f, timeAtStart = 0.0f, levelAtStart = 0.0f;
    std::vector<juce::RangedAudioParameter*> gestures;
    ModShapes before;
};

/** The LFO shape. In Drawn mode one cycle is shown, and the mouse draws it. */
class LfoEditor final : public ParameterDisplay
{
public:
    LfoEditor (State&, EditorContext&, int layer);
    void setLfo (int i) { index = i; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void draw (juce::Graphics&, juce::Rectangle<float>, const LayerValues&) override;
    int extraRevision() const override { return context.shapes.getRevision(); }
    bool isDrawn() const { return currentChoice (state, ids::lfo (layer, index, lfo::shape)) == static_cast<int> (LfoShape::drawn); }

    State& state;
    EditorContext& context;
    int index = 0;
    bool drawing = false;
    juce::Point<float> last;
    ModShapes before;
};

/** Six small bars that follow the LFOs of the newest note. */
class LfoLights final : public juce::Component, private juce::Timer
{
public:
    LfoLights (AudioToGui& a, int l) : audio (a), layer (l) { startTimerHz (30); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { if (isShowing()) repaint(); }
    AudioToGui& audio;
    const int layer;
};
}
