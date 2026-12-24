#include "SystemPage.h"
#include "../../Core/ParameterManager.h"
#include "../../Mpe/MpeZones.h"

namespace penta
{
SystemPage::SystemPage (State& s)
    : state (s), tuning (s, ids::global (global::tuning), "TUNING (A4)"), bend (s, ids::global (global::bendRange), "BEND RANGE"), polyphony (s, ids::global (global::polyphony), "POLYPHONY"),
      mpeMode (s, ids::global (global::mpe)), mpeLower (s, ids::global (global::mpeLower), "LOWER CHANNELS"), mpeUpper (s, ids::global (global::mpeUpper), "UPPER CHANNELS"),
      mpeBend (s, ids::global (global::mpeBend), "NOTE BEND")
{
    for (auto* p : { &tuningPanel, &voicePanel, &mpePanel, &about }) addAndMakeVisible (p);
    tuningPanel.addAndMakeVisible (tuning);
    tuningPanel.addAndMakeVisible (bend);
    voicePanel.addAndMakeVisible (polyphony);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &mpeMode, &mpeLower, &mpeUpper, &mpeBend, &mpeInfo }) mpePanel.addAndMakeVisible (c);
    about.addAndMakeVisible (info);
    for (auto* l : { &info, &mpeInfo })
    {
        l->setFont (font (18.0f));
        l->setColour (juce::Label::textColourId, colours::dim);
        l->setBorderSize ({ 0, 0, 0, 0 });
        l->setJustificationType (juce::Justification::topLeft);
    }
    mpeInfo.setText ("Each note then has its own bend, pressure and slide (CC 74), which are sources in the MATRIX. The lower zone is led by channel 1, the upper one by 16. "
                     "In Dual mode, give Layer A channel 1 and Layer B channel 16 on the LAYERS page to play them from separate zones.", juce::dontSendNotification);
    info.setText (juce::String ("Pentaforge ") + PENTAFORGE_VERSION + "\nFive engines, two layers, three filters, six envelopes, six LFOs, 40 modulation slots,\nan arpeggiator, a 32-step sequencer and five effects per layer, five master effects, 300 factory presets\nBuilt with "
                      + juce::SystemStats::getJUCEVersion(), juce::dontSendNotification);
    timerCallback();
    startTimerHz (10);
}

void SystemPage::timerCallback()
{
    const auto mode = static_cast<MpeMode> (currentChoice (state, ids::global (global::mpe)));
    mpeLower.setEnabled (mode == MpeMode::lower || mode == MpeMode::both);
    mpeUpper.setEnabled (mode == MpeMode::upper || mode == MpeMode::both);
    mpeBend.setEnabled (mode != MpeMode::off);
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
    mpePanel.setBounds (r.removeFromTop (260));
    r.removeFromTop (gap);
    about.setBounds (r.removeFromTop (170));
    layoutRow (tuningPanel.content().withSizeKeepingCentre (400, 150), { &tuning, &bend });
    polyphony.setBounds (voicePanel.content().withSizeKeepingCentre (200, 150));

    auto m = mpePanel.content();
    auto left = m.removeFromLeft (620);
    mpeMode.setBounds (left.removeFromTop (38));
    left.removeFromTop (14);
    mpeInfo.setBounds (left);
    m.removeFromLeft (30);
    layoutRow (m.withSizeKeepingCentre (m.getWidth(), 150), { &mpeLower, &mpeUpper, &mpeBend });
    info.setBounds (about.content());
}
}
