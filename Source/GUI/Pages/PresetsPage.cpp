#include "PresetsPage.h"
#include "../../Presets/FactoryPresets.h"

namespace penta
{
using namespace juce;

PresetsPage::PresetsPage (PentaforgeProcessor& p) : processor (p)
{
    for (auto* x : { &groupPanel, &listPanel, &detailPanel }) addAndMakeVisible (x);
    groupPanel.addAndMakeVisible (groups);
    for (Component* c : std::initializer_list<Component*> { &search, &count, &list, &any }) listPanel.addAndMakeVisible (c);
    for (Component* c : std::initializer_list<Component*> { &nameTitle, &name, &categoryTitle, &category, &tagsTitle, &tags, &favourite, &saveButton, &saveAs, &rename, &remove, &import, &exportButton, &status })
        detailPanel.addAndMakeVisible (c);

    const auto style = [] (Label& l, const String& text, bool heading)
    {
        l.setText (text, dontSendNotification);
        l.setFont (font (heading ? 16.0f : 15.0f, heading));
        l.setColour (Label::textColourId, colours::dim);
        l.setBorderSize ({ 0, 0, 0, 0 });
    };
    style (nameTitle, "NAME", true);
    style (categoryTitle, "CATEGORY", true);
    style (tagsTitle, "TAGS, WITH COMMAS BETWEEN THEM", true);
    style (count, {}, false);
    style (status, {}, false);
    status.setJustificationType (Justification::topLeft);
    count.setJustificationType (Justification::centredRight);
    for (auto* e : { &search, &name, &tags }) e->setFont (font (18.0f));
    search.setTextToShowWhenEmpty ("Search names, categories and tags", colours::dim);
    search.onTextChange = [this] { fill(); };
    category.setEditableText (true);
    category.addItemList (FactoryPresets::categories(), 1);

    StringArray titles { "All", "Favourites", "Yours" };
    groupKeys = { "", "*", "+" };
    for (const auto& c : FactoryPresets::categories()) { titles.add (c); groupKeys.add (c); }
    groups.setRows (titles);
    groups.select (0);
    groups.onSelect = [this] (int) { fill(); };
    list.onSelect = [this] (int row) { choose (row); };

    any.onClick = [this] { if (! shown.empty()) choose (Random::getSystemRandom().nextInt (static_cast<int> (shown.size()))); };
    favourite.onClick = [this] { if (const auto* x = current()) processor.presets.setFavourite (PresetInfo (*x), ! x->favourite); };
    saveButton.onClick = [this] { save (false); };
    saveAs.onClick = [this] { save (true); };
    rename.onClick = [this]
    {
        const auto* x = current();
        if (x == nullptr) return;
        const auto problem = processor.presets.rename (PresetInfo (*x), name.getText());
        if (problem.isEmpty())
        {
            processor.presetName = name.getText().trim();
            for (const auto& q : processor.presets.all()) if (! q.isFactory() && q.name == processor.presetName) processor.presetKey = q.key();
        }
        report (problem, "Renamed");
    };
    remove.onClick = [this]
    {
        const auto* x = current();
        if (x == nullptr) return;
        ask ("Move \"" + x->name + "\" to the bin?", "Move to bin", [this, preset = PresetInfo (*x)] { report (processor.presets.remove (preset), "Moved to the bin"); });
    };
    import.onClick = [this] { importFile(); };
    exportButton.onClick = [this] { exportFile(); };
    timerCallback();
    startTimerHz (8);
}

const PresetInfo* PresetsPage::current() const
{
    const int i = processor.presets.indexOf (processor.presetKey);
    return i >= 0 ? &processor.presets.all()[static_cast<size_t> (i)] : nullptr;
}

void PresetsPage::setSearch (const String& text) { search.setText (text, false); fill(); }

void PresetsPage::fill()
{
    const int group = jmax (0, groups.selected());
    shown = processor.presets.find (search.getText(), groupKeys[group]);
    StringArray rows;
    int marked = -1;
    for (size_t i = 0; i < shown.size(); ++i)
    {
        const auto& p = processor.presets.all()[static_cast<size_t> (shown[i])];
        rows.add ((p.favourite ? String::fromUTF8 ("\xe2\x98\x85  ") : String()) + p.name + (p.tags.isEmpty() ? String() : "     " + p.tags.joinIntoString (", ")));
        if (p.key() == processor.presetKey) marked = static_cast<int> (i);
    }
    list.setRows (rows);
    list.select (marked);
    count.setText (String (static_cast<int> (shown.size())) + " of " + String (static_cast<int> (processor.presets.all().size())), dontSendNotification);
}

void PresetsPage::choose (int row)
{
    if (! isPositiveAndBelow (row, static_cast<int> (shown.size()))) return;
    const int index = shown[static_cast<size_t> (row)];
    if (processor.presets.all()[static_cast<size_t> (index)].key() == processor.presetKey) return; // already there, perhaps edited
    const auto problem = processor.loadPreset (index);
    report (problem, {});
}

void PresetsPage::timerCallback()
{
    if (revision == processor.presets.getRevision() && shownKey == processor.presetKey) return;
    revision = processor.presets.getRevision();
    shownKey = processor.presetKey;
    fill();
    const auto* p = current();
    name.setText (p != nullptr ? p->name : processor.presetName, false);
    category.setText (p != nullptr ? p->category : String(), dontSendNotification);
    tags.setText (p != nullptr ? p->tags.joinIntoString (", ") : String(), false);
    const bool own = p != nullptr && ! p->isFactory();
    favourite.setEnabled (p != nullptr);
    favourite.setToggleState (p != nullptr && p->favourite, dontSendNotification);
    saveButton.setEnabled (own);
    rename.setEnabled (own);
    remove.setEnabled (own);
    exportButton.setEnabled (p != nullptr);
}

StringArray PresetsPage::typedTags() const
{
    auto t = StringArray::fromTokens (tags.getText(), ",", "");
    t.trim();
    t.removeEmptyStrings();
    return t;
}

void PresetsPage::save (bool asNew)
{
    const auto wanted = name.getText().trim();
    const auto write = [this, wanted] (bool replace)
    {
        const auto problem = processor.presets.save (wanted, category.getText(), typedTags(), processor.getSound(), replace);
        if (problem.isEmpty())
        {
            processor.presetName = wanted;
            for (const auto& q : processor.presets.all()) if (! q.isFactory() && q.name == wanted) processor.presetKey = q.key();
        }
        report (problem, "Saved " + wanted);
    };
    const auto* p = current();
    const bool sameFile = p != nullptr && ! p->isFactory() && p->name == wanted;
    if (processor.presets.exists (wanted) && (asNew || ! sameFile)) ask ("Replace the preset \"" + wanted + "\"?", "Replace", [write] { write (true); });
    else write (! asNew);
}

void PresetsPage::report (const String& problem, const String& success)
{
    status.setColour (Label::textColourId, problem.isEmpty() ? colours::dim : colours::warn);
    status.setText (problem.isEmpty() ? success : problem, dontSendNotification);
}

void PresetsPage::ask (const String& question, const String& button, std::function<void()> yes)
{
    const Component::SafePointer<PresetsPage> safe (this);
    AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon).withTitle ("Pentaforge").withMessage (question).withButton (button, 1).withButton (MessageBoxButtonOptions ("Cancel", 0).withRole (MessageBoxButtonRole::cancel)).withAssociatedComponent (this),
                            ModalCallbackFunction::create ([safe, yes = std::move (yes)] (int result) { if (safe != nullptr && result == 1) yes(); }));
}

void PresetsPage::importFile()
{
    dialog = std::make_unique<FileChooser> ("Import presets", File(), String ("*") + PresetManager::kExtension);
    dialog->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [safe = SafePointer<PresetsPage> (this)] (const FileChooser& c)
    {
        if (safe == nullptr || c.getResults().isEmpty()) return;
        StringArray problems;
        for (const auto& f : c.getResults()) problems.add (safe->processor.presets.import (f));
        problems.removeEmptyStrings();
        safe->report (problems.joinIntoString ("\n"), "Imported " + String (c.getResults().size()));
    });
}

void PresetsPage::exportFile()
{
    const auto* p = current();
    if (p == nullptr) return;
    const auto start = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (File::createLegalFileName (p->name) + PresetManager::kExtension);
    dialog = std::make_unique<FileChooser> ("Export this preset", start, String ("*") + PresetManager::kExtension);
    dialog->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [safe = SafePointer<PresetsPage> (this), preset = PresetInfo (*p)] (const FileChooser& c)
    {
        if (safe == nullptr || c.getResult() == File()) return;
        safe->report (safe->processor.presets.exportTo (preset, c.getResult().withFileExtension (PresetManager::kExtension)), "Exported " + preset.name);
    });
}

void PresetsPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    groupPanel.setBounds (r.removeFromLeft (290));
    r.removeFromLeft (gap);
    detailPanel.setBounds (r.removeFromRight (440));
    r.removeFromRight (gap);
    listPanel.setBounds (r);
    groups.setBounds (groupPanel.content());

    auto l = listPanel.content();
    search.setBounds (l.removeFromTop (34));
    l.removeFromTop (6);
    auto info = l.removeFromBottom (32);
    any.setBounds (info.removeFromLeft (190));
    count.setBounds (info);
    l.removeFromBottom (8);
    list.setBounds (l);

    auto d = detailPanel.content();
    const auto entry = [&d] (Label& title, Component& c) { title.setBounds (d.removeFromTop (24)); c.setBounds (d.removeFromTop (34)); d.removeFromTop (12); };
    entry (nameTitle, name);
    entry (categoryTitle, category);
    entry (tagsTitle, tags);
    const auto row = [&d] (std::initializer_list<Component*> buttons)
    {
        auto line = d.removeFromTop (36);
        const int w = line.getWidth() / static_cast<int> (buttons.size());
        for (auto* c : buttons) c->setBounds (line.removeFromLeft (w).withTrimmedRight (6));
        d.removeFromTop (8);
    };
    d.removeFromTop (6);
    row ({ &saveButton, &saveAs });
    row ({ &rename, &remove });
    row ({ &import, &exportButton });
    row ({ &favourite });
    d.removeFromTop (6);
    status.setBounds (d);
}
}
