// Loads the built VST3 through a plugin host, plays it, and saves and restores its state.
#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (argc < 2) { std::cout << "usage: PentaforgeHostTest <plugin.vst3>\n"; return 2; }
    int bad = 0;
    const auto check = [&bad] (bool ok, const String& s) { if (! ok) ++bad; std::cout << (ok ? "  ok    " : "  FAIL  ") << s << std::endl; };

    VST3PluginFormat format;
    OwnedArray<PluginDescription> found;
    format.findAllTypesForFile (found, File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getFullPathName());
    check (found.size() == 1 && found[0]->isInstrument, "scanned as one instrument");
    if (found.isEmpty()) return 1;

    String error;
    auto p = format.createInstanceFromDescription (*found[0], 48000.0, 512, error);
    check (p != nullptr, "loads " + error);
    if (p == nullptr) return 1;
    p->enableAllBuses();
    p->prepareToPlay (48000.0, 512);
    AudioBuffer<float> b (jmax (2, p->getTotalNumOutputChannels()), 512);
    const auto play = [&] (int blocks, bool on, bool off)
    {
        float top = 0;
        for (int i = 0; i < blocks; ++i)
        {
            MidiBuffer m; b.clear();
            if (i == 0 && on) m.addEvent (MidiMessage::noteOn (1, 60, 1.0f), 0);
            if (i == 0 && off) m.addEvent (MidiMessage::noteOff (1, 60), 0);
            p->processBlock (b, m); top = b.getMagnitude (0, 512);
        }
        return top;
    };
    check (play (40, true, false) > 0.02f, "sounds on note-on");
    check (play (200, false, true) == 0.0f, "is silent after note-off");

    AudioProcessorParameter* cutoff = nullptr;
    for (auto* q : p->getParameters()) if (q->getName (100) == "A Filter1 Cutoff") cutoff = q;
    check (cutoff != nullptr, "exposes named parameters (" + String (p->getParameters().size()) + " in total)");
    if (cutoff != nullptr)
    {
        cutoff->setValue (0.25f); play (4, false, false);
        MemoryBlock state; p->getStateInformation (state);
        cutoff->setValue (0.9f); play (4, false, false);
        p->setStateInformation (state.getData(), (int) state.getSize()); play (4, false, false);
        MessageManager::getInstance()->runDispatchLoopUntil (200);
        check (std::abs (cutoff->getValue() - 0.25f) < 0.01f, "host automation and project state (" + String (cutoff->getValue(), 3) + ")");
    }
    std::unique_ptr<AudioProcessorEditor> e (p->createEditorAndMakeActive());
    check (e != nullptr, "opens its window");
    e.reset();
    p->releaseResources();
    return bad;
}
