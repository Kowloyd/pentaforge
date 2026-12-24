#include "KeyboardView.h"

namespace penta
{
using namespace juce;

KeyboardView::KeyboardView (NoteQueue& q, AudioToGui& s) : queue (q), source (s)
{
    setTitle ("Keyboard");
    startTimerHz (30);
}

KeyboardView::~KeyboardView() { stop(); }

bool KeyboardView::isBlack (int n) { return ((1 << (n % 12)) & 0b010101001010) != 0; }

Rectangle<float> KeyboardView::keyBounds (int note) const
{
    static constexpr float place[12] { 0, 0.68f, 1, 1.72f, 2, 3, 3.66f, 4, 4.7f, 5, 5.74f, 6 };
    const float w = static_cast<float> (getWidth()) / kWhiteKeys;
    const float x = (static_cast<float> ((note - kLowest) / 12) * 7.0f + place[note % 12]) * w;
    const auto h = static_cast<float> (getHeight());
    return isBlack (note) ? Rectangle<float> (x, 0.0f, w * 0.6f, h * 0.62f) : Rectangle<float> (x, 0.0f, w, h);
}

int KeyboardView::noteAt (Point<float> p) const
{
    for (bool black : { true, false })
        for (int n = kLowest; n <= kHighest; ++n)
            if (isBlack (n) == black && keyBounds (n).contains (p)) return n;
    return -1;
}

void KeyboardView::play (const MouseEvent& e)
{
    const int note = noteAt (e.position);
    if (note == playing) return;
    stop();
    if (note < 0) return;
    // Lower on the key is louder, as on the usual on-screen keyboards.
    queue.push ({ note, jlimit (0.15f, 1.0f, 0.3f + 0.8f * e.position.y / keyBounds (note).getHeight()) });
    playing = note;
}

void KeyboardView::stop()
{
    if (playing >= 0) queue.push ({ playing, 0.0f });
    playing = -1;
}

void KeyboardView::timerCallback()
{
    bool changed = false;
    for (size_t n = 0; n < shown.size(); ++n)
    {
        const bool now = source.heldNotes[n].load (std::memory_order_relaxed);
        changed = changed || now != shown[n];
        shown[n] = now;
    }
    if (changed) repaint();
}

void KeyboardView::paint (Graphics& g)
{
    for (bool black : { false, true })
        for (int n = kLowest; n <= kHighest; ++n)
        {
            if (isBlack (n) != black) continue;
            const auto r = keyBounds (n).reduced (black ? 0.0f : 0.8f, 0.0f);
            g.setColour (shown[static_cast<size_t> (n)] ? colours::petrol : black ? Colour (0xff17191b) : Colour (0xffd3d8db));
            g.fillRoundedRectangle (r, 2.5f);
            if (n % 12 == 0)
            {
                g.setColour (Colour (0xff3a4046));
                g.setFont (font (14.0f));
                g.drawText ("C" + String (n / 12 - 1), r.withTop (r.getBottom() - 22.0f), Justification::centred);
            }
        }
}
}
