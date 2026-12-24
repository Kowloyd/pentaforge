#include "SystemPage.h"
#include "../../Core/ParameterManager.h"

namespace penta
{
SystemPage::SystemPage (State& s)
    : tuning (s, ids::global (global::tuning), "TUNING (A4)"), bend (s, ids::global (global::bendRange), "BEND RANGE"), polyphony (s, ids::global (global::polyphony), "POLYPHONY")
{
    for (auto* p : { &tuningPanel, &voicePanel, &about }) addAndMakeVisible (p);
    tuningPanel.addAndMakeVisible (tuning);
    tuningPanel.addAndMakeVisible (bend);
    voicePanel.addAndMakeVisible (polyphony);
    about.addAndMakeVisible (info);
    info.setFont (font (18.0f));
    info.setColour (juce::Label::textColourId, colours::dim);
    info.setJustificationType (juce::Justification::topLeft);
    info.setText (juce::String ("Pentaforge ") + PENTAFORGE_VERSION + "\nPhase 6: all five engines (Analog, Wavetable, Granular, Resonator, FM Matrix), two layers, routing, modulation\nBuilt with "
                      + juce::SystemStats::getJUCEVersion(), juce::dontSendNotification);
}

void SystemPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    auto top = r.removeFromTop (240);
    r.removeFromTop (gap);
    tuningPanel.setBounds (top.removeFromLeft (860));
    top.removeFromLeft (gap);
    voicePanel.setBounds (top);
    about.setBounds (r.removeFromTop (170));
    layoutRow (tuningPanel.content().withSizeKeepingCentre (400, 150), { &tuning, &bend });
    polyphony.setBounds (voicePanel.content().withSizeKeepingCentre (200, 150));
    info.setBounds (about.content());
}
}
