#pragma once
#include "Controls.h"
#include "../Core/ParameterManager.h"
#include "../Core/ParameterUndo.h"
#include "../Utilities/AudioToGui.h"

namespace penta
{
/** What pages need besides parameters. */
struct EditorContext
{
    WavetableStore& tables;
    ParameterUndo& undo;
    AudioToGui& audio;
    SampleStore& samples;
    FmPatchStore& patches;
    std::function<void (int oscillator)> editTable;   // opens the wavetable editor for the current layer
    std::function<void (int oscillator)> editSamples; // opens the granular page
    std::function<void (int oscillator)> editResonator;
    std::function<void (int oscillator)> editFm;
};

/** Draws the outline of a sample: the highest and lowest value under every pixel. */
void drawSampleOutline (juce::Graphics&, juce::Rectangle<float>, const SampleAudio&, int firstFrame, int endFrame, juce::Colour);

/** Base for graphs of the current settings: repaints only when a value has changed. */
class ParameterDisplay : public juce::Component, private juce::Timer
{
public:
    ParameterDisplay (State&, int layer);

protected:
    void paint (juce::Graphics&) final;
    virtual void draw (juce::Graphics&, juce::Rectangle<float>, const LayerValues&) = 0;
    virtual int extraRevision() const { return 0; } // for displays that depend on more than parameters
    const int layer;

private:
    void timerCallback() override;
    ParameterManager parameters;
    ParameterValues now {}, last {};
    int lastRevision = 0;
};

/** An oscillator's basic cycle after its waveshaper, made with the engine's own functions. */
class WaveformDisplay final : public ParameterDisplay
{
public:
    WaveformDisplay (State& s, EditorContext& c, int l, int oscillator) : ParameterDisplay (s, l), tables (c.tables), samples (c.samples), patches (c.patches), index (oscillator) {}
    void setOscillator (int o) { index = o; repaint(); }
private:
    void draw (juce::Graphics&, juce::Rectangle<float>, const LayerValues&) override;
    int extraRevision() const override { return tables.getRevision() * 7919 + samples.getRevision() * 104729 + patches.getRevision(); }
    WavetableStore& tables;
    SampleStore& samples;
    FmPatchStore& patches;
    int index;
};

/** The modes of the Resonator engine: pitch from left to right, strength as height, and a
    brighter colour for those that ring longer. */
class ModesDisplay final : public ParameterDisplay
{
public:
    using ParameterDisplay::ParameterDisplay;
    void setOscillator (int o) { index = o; repaint(); }
private:
    void draw (juce::Graphics&, juce::Rectangle<float>, const LayerValues&) override;
    int index = 0;
};
void drawModes (juce::Graphics&, juce::Rectangle<float>, const float* oscillatorValues, juce::Colour weak, juce::Colour strong, bool labels);

/** The filter's gain curve, calculated from its real coefficients. */
class FilterDisplay final : public ParameterDisplay
{
public:
    using ParameterDisplay::ParameterDisplay;
private:
    void draw (juce::Graphics&, juce::Rectangle<float>, const LayerValues&) override;
};

/** An envelope, produced by running the real one. */
class EnvelopeDisplay final : public ParameterDisplay
{
public:
    enum class Which { amp, mod };
    EnvelopeDisplay (State& s, int l, Which w) : ParameterDisplay (s, l), which (w) {}
private:
    void draw (juce::Graphics&, juce::Rectangle<float>, const LayerValues&) override;
    Which which;
};

/** Four cycles of the LFO shape. */
class LfoDisplay final : public ParameterDisplay
{
public:
    using ParameterDisplay::ParameterDisplay;
private:
    void draw (juce::Graphics&, juce::Rectangle<float>, const LayerValues&) override;
};

/** Live output waveform and stereo peak meter. */
class ScopeDisplay final : public juce::Component, private juce::Timer
{
public:
    explicit ScopeDisplay (AudioToGui&);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    AudioToGui& source;
    std::array<float, 2048> samples {};
    std::array<float, 2> level {};
};
}
