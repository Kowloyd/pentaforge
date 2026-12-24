#pragma once
#include "GranularPage.h"
#include "../../Plugin/PluginProcessor.h"

namespace penta
{
/** Finds, loads and organises presets. */
class PresetsPage final : public juce::Component, private juce::Timer
{
public:
    explicit PresetsPage (PentaforgeProcessor&);
    void resized() override;

    // Also used by the tests
    void setSearch (const juce::String& text);
    int getNumShown() const { return static_cast<int> (shown.size()); }

private:
    void timerCallback() override;
    void fill();
    void choose (int row);
    const PresetInfo* current() const;
    juce::StringArray typedTags() const;
    void save (bool asNew);
    void report (const juce::String& problem, const juce::String& success);
    void ask (const juce::String& question, const juce::String& button, std::function<void()> yes);
    void importFile();
    void exportFile();

    PentaforgeProcessor& processor;
    Panel groupPanel { "CATEGORIES" }, listPanel { "PRESETS" }, detailPanel { "THIS PRESET" };
    TextList groups { "Categories", {} }, list { "Presets", "Nothing fits this search" };
    juce::TextEditor search, name, tags;
    juce::ComboBox category;
    juce::Label nameTitle, categoryTitle, tagsTitle, count, status;
    juce::TextButton favourite { "FAVOURITE" }, saveButton { "SAVE" }, saveAs { "SAVE AS" }, rename { "RENAME" }, remove { "DELETE" }, import { "IMPORT" }, exportButton { "EXPORT" }, any { "RANDOM PRESET" };
    juce::StringArray groupKeys;
    std::vector<int> shown; // numbers in the manager's list
    int revision = -1;
    juce::String shownKey { "?" };
    std::unique_ptr<juce::FileChooser> dialog;
};
}
