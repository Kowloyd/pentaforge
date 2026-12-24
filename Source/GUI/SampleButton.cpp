#include "SampleButton.h"

namespace penta
{
using namespace juce;

String describe (const SampleMapPtr& m)
{
    if (m == nullptr || m->zones.empty()) return "Choose a sample";
    const auto& audio = *m->zones.front().audio;
    auto text = audio.name;
    if (m->zones.size() > 1) text << " (" << static_cast<int> (m->zones.size()) << " zones)";
    return audio.missing() ? "Missing: " + text : text;
}

SampleButton::SampleButton (EditorContext& c, int l, int o) : context (c), layer (l), oscillator (o)
{
    button.setTooltip ("Open the granular page");
    button.onClick = [this] { if (context.editSamples) context.editSamples (oscillator); };
    addAndMakeVisible (button);
    timerCallback();
    startTimerHz (10);
}

void SampleButton::timerCallback()
{
    const int now = context.samples.getRevision();
    if (now == revision) return;
    revision = now;
    button.setButtonText (describe (context.samples.get (layer, oscillator)));
}
}
