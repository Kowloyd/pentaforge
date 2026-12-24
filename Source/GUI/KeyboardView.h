#pragma once
#include "PentaLookAndFeel.h"
#include "../Utilities/AudioToGui.h"

namespace penta
{
/** Playable keyboard that also shows notes arriving over MIDI. It talks to the audio
    thread through a lock-free queue instead of a mutex. */
class KeyboardView final : public juce::Component, private juce::Timer
{
public:
    KeyboardView (NoteQueue&, AudioToGui&);
    ~KeyboardView() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { play (e); }
    void mouseDrag (const juce::MouseEvent& e) override { play (e); }
    void mouseUp (const juce::MouseEvent&) override     { stop(); }

private:
    static constexpr int kLowest = 24, kHighest = 108, kWhiteKeys = 50; // C1 to C8
    static bool isBlack (int note);
    juce::Rectangle<float> keyBounds (int note) const;
    int noteAt (juce::Point<float>) const;
    void play (const juce::MouseEvent&);
    void stop();
    void timerCallback() override;

    NoteQueue& queue;
    AudioToGui& source;
    std::array<bool, 128> shown {};
    int playing = -1;
};
}
