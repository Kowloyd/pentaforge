#include "TableChoice.h"
#include "../Engines/Wavetable/FactoryTables.h"
#include "../WavetableEditor/WavetableTools.h"

namespace penta
{
using namespace juce;
namespace { constexpr int kFirstFile = 1000; }

TableChoice::TableChoice (EditorContext& c, int l, int o) : context (c), layer (l), oscillator (o)
{
    box.setTitle ("Wavetable");
    box.onChange = [this] { choose(); };
    addAndMakeVisible (box);
    fill();
    startTimerHz (10);
}

void TableChoice::fill()
{
    box.clear (dontSendNotification);
    box.addSectionHeading ("Factory");
    box.addItemList (FactoryTables::names(), 1);
    files = tools::userFiles();
    if (! files.isEmpty()) box.addSectionHeading ("Yours");
    for (int i = 0; i < files.size(); ++i) box.addItem (files[i].getFileNameWithoutExtension(), kFirstFile + i);
    revision = -1;
    timerCallback();
}

void TableChoice::timerCallback()
{
    const int now = context.tables.getRevision();
    if (now == revision) return;
    revision = now;
    const auto t = context.tables.get (layer, oscillator);
    if (t->factoryIndex >= 0) box.setSelectedId (t->factoryIndex + 1, dontSendNotification);
    else { box.setSelectedId (0, dontSendNotification); box.setText (t->name, dontSendNotification); }
}

void TableChoice::choose()
{
    const int id = box.getSelectedId();
    if (id <= 0) return;
    WavetablePtr t;
    if (id < kFirstFile) t = FactoryTables::get (id - 1);
    else
    {
        const auto file = files[id - kFirstFile];
        tools::Audio audio;
        String how, problem = tools::readAudio (file, audio);
        if (problem.isEmpty() && (t = tools::importAudio (file.getFileNameWithoutExtension(), audio, how)) == nullptr) problem = how;
        if (problem.isNotEmpty())
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, file.getFileName(), problem, "OK", this);
            revision = -1; // show the table that is still loaded
            return;
        }
    }
    context.undo.changeTable (context.tables, layer, oscillator, context.tables.get (layer, oscillator), t);
}
}
