#pragma once
#include "LayerView.h"
#include "../SampleButton.h"
#include "../ShapeEditors.h"
#include "../TableChoice.h"

namespace penta
{
/** The three oscillators with the connections between them drawn as arrows. */
class RoutingPanel final : public Panel
{
public:
    RoutingPanel (State&, int layer, EditorContext&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();

private:
    struct Card
    {
        Card (State&, int layer, int oscillator, EditorContext&);
        WaveformDisplay display;
        Choice engine, wave, output;
        TableChoice table;
        SampleButton sample;
        Choice resonator;
        juce::TextButton fm { "MATRIX..." };
        Knob level;
        juce::Rectangle<int> area;
    };
    struct Connection
    {
        Connection (State&, int layer, int link);
        Choice mode;
        juce::String modeID;
        int shown = 0;
    };
    State& state;
    juce::OwnedArray<Card> cards;
    juce::OwnedArray<Connection> links;
    Knob amount12, amount23;
    Fader amount13;
};

class MainPage final : public LayerView
{
public:
    MainPage (State&, int layer, EditorContext&);
    void resized() override;

private:
    void refresh() override;
    RoutingPanel routing;
    Panel filter, env, out { "OUTPUT, BOTH LAYERS" };
    FilterDisplay response;
    EnvelopeEditor curve;
    ScopeDisplay scope;
    LfoLights lights;
    Choice mode;
    juce::TextButton allFilters { "ALL FILTERS" };
    Knob cutoff, resonance, drive, envAmount, keyTrack, attack, decay, sustain, release, velocity, volume;
};
}
