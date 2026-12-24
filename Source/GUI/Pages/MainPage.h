#pragma once
#include "LayerView.h"

namespace penta
{
/** The three oscillators with the connections between them drawn as arrows. */
class RoutingPanel final : public Panel
{
public:
    RoutingPanel (State&, int layer);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();

private:
    struct Card
    {
        Card (State&, int layer, int oscillator);
        WaveformDisplay display;
        Choice wave, output;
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
    MainPage (State&, int layer, AudioToGui&);
    void resized() override;

private:
    void refresh() override { routing.refresh(); }
    RoutingPanel routing;
    Panel filter, env, out { "OUTPUT, BOTH LAYERS" };
    FilterDisplay response;
    EnvelopeDisplay curve;
    ScopeDisplay scope;
    ChoiceRow mode;
    Knob cutoff, resonance, keyTrack, attack, decay, sustain, release, velocity, volume;
};
}
