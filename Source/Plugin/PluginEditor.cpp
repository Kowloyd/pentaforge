#include "PluginEditor.h"
#include "../GUI/Pages/FilterPage.h"
#include "../GUI/Pages/FmPage.h"
#include "../GUI/Pages/FxPage.h"
#include "../GUI/Pages/GranularPage.h"
#include "../GUI/Pages/LayersPage.h"
#include "../GUI/Pages/MainPage.h"
#include "../GUI/Pages/MatrixPage.h"
#include "../GUI/Pages/ModulationPage.h"
#include "../GUI/Pages/OscillatorPage.h"
#include "../GUI/Pages/ResonatorPage.h"
#include "../GUI/Pages/SequencerPage.h"
#include "../GUI/Pages/WavetablePage.h"
#include "../GUI/Pages/SystemPage.h"

using namespace juce;
namespace colours = penta::colours;

namespace { constexpr int kScales[] { 50, 60, 75, 90, 100, 110, 125, 150 }; }

PentaforgeEditor::PentaforgeEditor (PentaforgeProcessor& p)
    : AudioProcessorEditor (p), processor (p), context { p.wavetables, p.undo, p.toGui, p.samples, p.patches, p.shapes, p.sequences, {}, {}, {}, {}, {} }, bypassAttachment (p.state, penta::ids::global (penta::global::bypass), bypass),
      keyboard (p.screenKeys, p.toGui)
{
    setLookAndFeel (&look);
    addAndMakeVisible (canvas);
    canvas.setBounds (0, 0, kWidth, kHeight);

    // Only pages that work are listed. A new page is one more line here.
    addLayerPage<penta::MainPage> ("MAIN", context);
    addLayerPage<penta::OscillatorPage> ("OSC", context);
    addLayerPage<penta::WavetablePage> ("TABLE", context);
    const int tableIndex = pages.size() - 1;
    context.editTable = [this, tableIndex] (int oscillator)
    {
        static_cast<penta::BothLayers<penta::WavetablePage>*> (pages[tableIndex])->forLayer (layer).showOscillator (oscillator);
        showPage (tableIndex);
    };
    addLayerPage<penta::GranularPage> ("GRAIN", context);
    const int sampleIndex = pages.size() - 1;
    context.editSamples = [this, sampleIndex] (int oscillator)
    {
        static_cast<penta::BothLayers<penta::GranularPage>*> (pages[sampleIndex])->forLayer (layer).showOscillator (oscillator);
        showPage (sampleIndex);
    };
    addLayerPage<penta::ResonatorPage> ("RESO", context);
    const int resonatorIndex = pages.size() - 1;
    context.editResonator = [this, resonatorIndex] (int oscillator)
    {
        static_cast<penta::BothLayers<penta::ResonatorPage>*> (pages[resonatorIndex])->forLayer (layer).showOscillator (oscillator);
        showPage (resonatorIndex);
    };
    addLayerPage<penta::FmPage> ("FM", context);
    const int fmIndex = pages.size() - 1;
    context.editFm = [this, fmIndex] (int oscillator)
    {
        static_cast<penta::BothLayers<penta::FmPage>*> (pages[fmIndex])->forLayer (layer).showOscillator (oscillator);
        showPage (fmIndex);
    };
    addLayerPage<penta::FilterPage> ("FILTER");
    const int filterIndex = pages.size() - 1;
    context.editFilters = [this, filterIndex] { showPage (filterIndex); };
    addLayerPage<penta::ModulationPage> ("MOD", context);
    addLayerPage<penta::MatrixPage> ("MATRIX");
    addLayerPage<penta::SequencerPage> ("SEQ", context);
    addLayerPage<penta::FxPage> ("FX", context);
    addPage ("LAYERS", new penta::LayersPage (p.state));
    addPage ("SYSTEM", new penta::SystemPage (p.state));

    for (int l = 0; l < penta::kNumLayers; ++l)
    {
        layerButtons[l].setButtonText (l == 0 ? "LAYER A" : "LAYER B");
        penta::setLayerAccent (layerButtons[l], l);
        layerButtons[l].onClick = [this, l] { showLayer (l); };
        canvas.addAndMakeVisible (layerButtons[l]);
    }
    layerButtons[1].setTooltip ("Available in Dual mode (LAYERS page)");

    bypass.setComponentID (penta::ids::global (penta::global::bypass));
    bypass.setClickingTogglesState (true);
    undo.onClick = [this] { processor.undo.undo(); };
    redo.onClick = [this] { processor.undo.redo(); };
    for (int s : kScales) scale.addItem (String (s) + " %", s);
    scale.setTitle ("Window size");
    scale.setTooltip ("Window size");
    scale.onChange = [this] { if (scale.getSelectedId() > 0) setScale (static_cast<float> (scale.getSelectedId()) * 0.01f); };

    cpu.setTooltip ("Share of the available audio time in use");
    for (auto* l : { &cpu, &voices })
    {
        l->setFont (penta::font (15.0f));
        l->setBorderSize ({ 0, 0, 0, 0 });
        l->setJustificationType (Justification::centredRight);
    }
    for (Component* c : std::initializer_list<Component*> { &undo, &redo, &bypass, &scale, &cpu, &voices, &keyboard })
        canvas.addAndMakeVisible (c);

    auto head = Rectangle<int> (kWidth, 70).reduced (18, 15);
    head.removeFromLeft (170);
    for (auto* t : tabs) t->setBounds (head.removeFromLeft (GlyphArrangement::getStringWidthInt (penta::font (17.0f, true), t->getButtonText()) + 17).withTrimmedRight (4));
    head.removeFromLeft (8);
    for (auto& b : layerButtons) b.setBounds (head.removeFromLeft (80).withTrimmedRight (5));
    scale.setBounds (head.removeFromRight (90));
    head.removeFromRight (8);
    bypass.setBounds (head.removeFromRight (90));
    head.removeFromRight (8);
    redo.setBounds (head.removeFromRight (66));
    head.removeFromRight (6);
    undo.setBounds (head.removeFromRight (66));
    head.removeFromRight (8);
    cpu.setBounds (head.removeFromTop (head.getHeight() / 2));
    voices.setBounds (head);
    keyboard.setBounds (18, kHeight - 148, kWidth - 36, 130);
    showLayer (0);
    showPage (0);

    setResizable (true, true);
    setResizeLimits (kWidth / 2, kHeight / 2, kWidth * 3 / 2, kHeight * 3 / 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (kWidth) / kHeight);

    float start = processor.editorScale;
    if (start <= 0.0f) // first opening: the largest size that fits the screen comfortably
    {
        start = 1.0f;
        if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
            while (start > 0.5f && (kHeight * start > d->userBounds.getHeight() * 0.88f || kWidth * start > d->userBounds.getWidth() * 0.95f))
                start -= 0.05f;
    }
    setScale (start);
    sendLookAndFeelChange(); // value boxes were created before they had a parent, so they need our style now
    timerCallback();
    startTimerHz (10);
}

PentaforgeEditor::~PentaforgeEditor() { setLookAndFeel (nullptr); }

void PentaforgeEditor::addPage (const String& name, Component* page)
{
    pages.add (page);
    canvas.addChildComponent (page);
    page->setBounds (18, 76, kWidth - 36, kHeight - 76 - 148 - 14);
    auto* tab = tabs.add (new TextButton (name));
    canvas.addAndMakeVisible (tab);
    const int index = pages.size() - 1;
    tab->onClick = [this, index] { showPage (index); };
}

template <typename View, typename... Args> void PentaforgeEditor::addLayerPage (const String& name, Args&... args)
{
    auto* page = new penta::BothLayers<View> (processor.state, args...);
    addPage (name, page);
    layerListeners.push_back ([page] (int l) { page->showLayer (l); });
}

void PentaforgeEditor::showLayer (int l)
{
    layer = l;
    for (auto& f : layerListeners) f (l);
    for (int i = 0; i < penta::kNumLayers; ++i) layerButtons[i].setToggleState (i == l, dontSendNotification);
}

void PentaforgeEditor::showPage (int index)
{
    for (int i = 0; i < pages.size(); ++i)
    {
        pages[i]->setVisible (i == index);
        tabs[i]->setToggleState (i == index, dontSendNotification);
    }
}

void PentaforgeEditor::setScale (float s)
{
    s = jlimit (0.5f, 1.5f, s);
    setSize (roundToInt (kWidth * s), roundToInt (kHeight * s));
}

void PentaforgeEditor::resized()
{
    const float s = static_cast<float> (getWidth()) / kWidth;
    canvas.setTransform (AffineTransform::scale (s));
    processor.editorScale = s;
    const int percent = roundToInt (s * 100.0f);
    scale.setSelectedId (0, dontSendNotification);
    scale.setText (String (percent) + " %", dontSendNotification);
}

void PentaforgeEditor::timerCallback()
{
    cpu.setText ("CPU " + String (roundToInt (processor.toGui.cpuLoad.load() * 100.0f)) + " %", dontSendNotification);
    voices.setText ("VOICES " + String (processor.toGui.activeVoices.load()) + "/16", dontSendNotification);
    if (const auto problems = processor.takeLoadProblems(); ! problems.isEmpty())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Loading this project", problems.joinIntoString ("\n"), "OK", this);

    const bool dual = penta::currentChoice (processor.state, penta::ids::global (penta::global::mode)) == 1;
    layerButtons[1].setEnabled (dual);
    if (! dual && layer == 1) showLayer (0);
    processor.samples.deleteUnused(); // replaced samples can be large
    undo.setEnabled (processor.undo.canUndo());
    redo.setEnabled (processor.undo.canRedo());
}

void PentaforgeEditor::paint (Graphics& g) { g.fillAll (colours::background); }

void PentaforgeEditor::Canvas::paint (Graphics& g)
{
    g.setColour (colours::text);
    g.setFont (penta::font (25.0f, true));
    g.drawText ("PENTAFORGE", 18, 15, 220, 40, Justification::centredLeft);
}
