#pragma once
#include "../Displays.h"

namespace penta
{
/** A page that edits one layer. refresh() greys out controls that currently have no effect. */
class LayerView : public juce::Component, private juce::Timer
{
public:
    LayerView (State& s, int l) : state (s), layer (l) { setLayerAccent (*this, l); startTimerHz (15); }

protected:
    virtual void refresh() = 0;
    void visibilityChanged() override { if (isVisible()) refresh(); }
    static void showIn (juce::Component& parent, std::initializer_list<juce::Component*> list) { for (auto* c : list) parent.addAndMakeVisible (c); }
    State& state;
    const int layer;

private:
    void timerCallback() override { if (isShowing()) refresh(); }
};

/** Holds the same page for both layers and shows the one being edited. */
template <typename View> class BothLayers final : public juce::Component
{
public:
    template <typename... Args> explicit BothLayers (State& s, Args&... args) : a (s, 0, args...), b (s, 1, args...)
    {
        addAndMakeVisible (a);
        addChildComponent (b);
    }
    void resized() override { a.setBounds (getLocalBounds()); b.setBounds (getLocalBounds()); }
    View& forLayer (int l)  { return l == 0 ? a : b; }
    void showLayer (int l)  { a.setVisible (l == 0); b.setVisible (l == 1); }

private:
    View a, b;
};
}
