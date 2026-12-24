#include "GranularPage.h"
#include "../../SampleManager/FactorySamples.h"

namespace penta
{
using namespace juce;
namespace
{
String title (int l, const char* t) { return String (l == 0 ? "LAYER A  /  " : "LAYER B  /  ") + t; }
String noteName (int n) { return MidiMessage::getMidiNoteName (n, true, true, 4); }
void drawWell (Graphics& g, Rectangle<float> r)
{
    g.setColour (colours::well);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
}
struct Item { int parameter; const char* caption; };
constexpr Item kChoices[] { { osc::grMode, "MODE" }, { osc::grWindow, "WINDOW" }, { osc::grStereo, "STEREO" }, { osc::grSync, "SYNC" }, { osc::grFreeze, "FREEZE" }, { osc::grReverse, "DIRECTION" } };
constexpr Item kKnobs[] { { osc::grPosition, "POSITION" }, { osc::grSpeed, "STRETCH SPEED" }, { osc::grSize, "GRAIN SIZE" }, { osc::grDensity, "DENSITY" }, { osc::grPitch, "PITCH" },
                          { osc::grPosRandom, "POS. RANDOM" }, { osc::grPitchRandom, "PITCH RANDOM" }, { osc::grScatter, "SCATTER" }, { osc::grSpread, "SPREAD" }, { osc::grShape, "SHAPE" } };
}

//==============================================================================
void SampleView::show (SampleMapPtr m, int current)
{
    if (dragged != Marker::none) return; // do not pull the marker out of the user's hand
    map = std::move (m);
    index = current;
    zone = map != nullptr && isPositiveAndBelow (index, static_cast<int> (map->zones.size())) ? map->zones[static_cast<size_t> (index)] : SampleZone();
    repaint();
}

void SampleView::setPosition (float p, float r)
{
    if (approximatelyEqual (p, position) && approximatelyEqual (r, random)) return;
    position = p;
    random = r;
    repaint();
}

float SampleView::xFor (int frame) const
{
    const auto r = plot();
    return r.getX() + r.getWidth() * static_cast<float> (frame) / static_cast<float> (jmax (1, zone.audio->length));
}
int SampleView::frameAt (float x) const
{
    const auto r = plot();
    return roundToInt (jlimit (0.0, 1.0, static_cast<double> (x - r.getX()) / r.getWidth()) * zone.audio->length);
}
int& SampleView::valueOf (Marker m)
{
    switch (m)
    {
        case Marker::end:       return zone.end;
        case Marker::loopStart: return zone.loopStart;
        case Marker::loopEnd:   return zone.loopEnd;
        case Marker::none:
        case Marker::start:     break;
    }
    return zone.start;
}

SampleView::Marker SampleView::nearest (float x) const
{
    if (zone.audio == nullptr || zone.audio->missing()) return Marker::none;
    Marker best = Marker::none;
    float closest = 12.0f;
    const auto consider = [&] (Marker m, int frame)
    {
        const float d = std::abs (x - xFor (frame));
        if (d < closest) { closest = d; best = m; }
    };
    if (zone.loop) // checked first, so a loop marker on top of a border can be picked up
    {
        consider (Marker::loopStart, zone.loopStart);
        consider (Marker::loopEnd, zone.loopEnd);
    }
    consider (Marker::start, zone.start);
    consider (Marker::end, zone.end);
    return best;
}

void SampleView::mouseMove (const MouseEvent& e)
{
    setMouseCursor (nearest (e.position.x) != Marker::none ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
}
void SampleView::mouseDown (const MouseEvent& e) { dragged = nearest (e.position.x); }
void SampleView::mouseDrag (const MouseEvent& e)
{
    if (dragged == Marker::none) return;
    valueOf (dragged) = frameAt (e.position.x);
    // The marker being moved stops at its partner instead of pushing it away.
    if (dragged == Marker::start)     zone.start = jmin (zone.start, zone.end - 32);
    if (dragged == Marker::end)       zone.end = jmax (zone.end, zone.start + 32);
    if (dragged == Marker::loopStart) zone.loopStart = jlimit (zone.start, jmax (zone.start, zone.loopEnd - 32), zone.loopStart);
    if (dragged == Marker::loopEnd)   zone.loopEnd = jlimit (jmin (zone.end, zone.loopStart + 32), zone.end, zone.loopEnd);
    repaint();
}
void SampleView::mouseUp (const MouseEvent&)
{
    if (dragged == Marker::none) return;
    dragged = Marker::none;
    zone.repair();
    if (onChange) onChange (zone);
}

void SampleView::paint (Graphics& g)
{
    drawWell (g, getLocalBounds().toFloat());
    const auto r = plot();
    if (zone.audio == nullptr || zone.audio->missing())
    {
        g.setColour (zone.audio == nullptr ? colours::dim : colours::warn);
        g.setFont (font (18.0f));
        g.drawFittedText (zone.audio == nullptr ? String ("Double-click a file on the right, or drop a WAV or AIFF here")
                                                : zone.audio->name + " is missing. Press LOCATE to find it.", r.toNearestInt(), Justification::centred, 2);
        return;
    }
    const auto accent = findColour (accentId, true), bright = findColour (accentBrightId, true);
    const float x0 = xFor (zone.start), x1 = xFor (zone.end);
    g.setColour (accent.withAlpha (0.12f));
    g.fillRect (Rectangle<float>::leftTopRightBottom (x0, r.getY(), x1, r.getBottom()));
    drawSampleOutline (g, r, *zone.audio, 0, zone.audio->length, accent);

    g.setColour (colours::dim.withAlpha (0.5f)); // other pieces of the same file
    for (int i = 0; i < static_cast<int> (map->zones.size()); ++i)
        if (i != index && map->zones[static_cast<size_t> (i)].audio == zone.audio)
            g.fillRect (xFor (map->zones[static_cast<size_t> (i)].start), r.getY(), 1.0f, r.getHeight());

    const float px = x0 + (x1 - x0) * position, width = 0.5f * (x1 - x0) * random;
    g.setColour (colours::text.withAlpha (0.18f));
    g.fillRect (Rectangle<float>::leftTopRightBottom (jmax (x0, px - width), r.getY(), jmin (x1, px + width), r.getBottom()));
    g.setColour (colours::text);
    g.fillRect (px - 1.0f, r.getY(), 2.0f, r.getHeight());

    g.setFont (font (14.0f, true));
    const auto marker = [&] (int frame, const char* text, bool before, Colour c)
    {
        const float x = xFor (frame);
        g.setColour (c);
        g.fillRect (x - 1.0f, r.getY() - 14.0f, 2.0f, r.getHeight() + 14.0f);
        g.drawText (text, Rectangle<float> (before ? x - 74.0f : x + 4.0f, r.getY() - 17.0f, 70.0f, 15.0f), before ? Justification::right : Justification::left);
    };
    marker (zone.start, "START", false, bright);
    marker (zone.end, "END", true, bright);
    if (zone.loop)
    {
        marker (zone.loopStart, "LOOP", false, colours::text);
        marker (zone.loopEnd, "LOOP", true, colours::text);
    }
}

//==============================================================================
TextList::TextList (const String& listTitle, const String& textWhenEmpty) : emptyText (textWhenEmpty)
{
    list.setModel (this);
    list.setRowHeight (24);
    list.setTitle (listTitle);
    list.setColour (ListBox::backgroundColourId, colours::well);
    list.setColour (ListBox::outlineColourId, colours::panelEdge);
    list.setOutlineThickness (1);
    addAndMakeVisible (list);
}
void TextList::setRows (StringArray r)
{
    const ScopedValueSetter<bool> quiet (updating, true);
    rows = std::move (r);
    list.updateContent();
    list.repaint();
    repaint();
}
void TextList::select (int row)
{
    const ScopedValueSetter<bool> quiet (updating, true);
    if (isPositiveAndBelow (row, rows.size())) list.selectRow (row); else list.deselectAllRows();
}
void TextList::paintListBoxItem (int row, Graphics& g, int w, int h, bool chosen)
{
    if (! isPositiveAndBelow (row, rows.size())) return;
    if (chosen) g.fillAll (findColour (accentDarkId, true));
    g.setColour (chosen ? colours::text : colours::dim);
    g.setFont (font (16.0f));
    g.drawText (rows[row], 8, 0, w - 16, h, Justification::centredLeft);
}
void TextList::paintOverChildren (Graphics& g)
{
    if (! rows.isEmpty()) return;
    g.setColour (colours::dim);
    g.setFont (font (15.0f));
    g.drawFittedText (emptyText, getLocalBounds().reduced (10), Justification::centred, 2);
}

//==============================================================================
GranularPage::GrainControls::GrainControls (State& s, int l, int o)
{
    for (const auto& c : kChoices)
    {
        addAndMakeVisible (choices.add (new Choice (s, ids::osc (l, o, c.parameter), c.caption)));
        auto* t = titles.add (new Label ({}, c.caption));
        t->setFont (font (15.0f, true));
        t->setColour (Label::textColourId, colours::dim);
        t->setBorderSize ({ 0, 0, 0, 0 });
        addAndMakeVisible (t);
    }
    for (const auto& k : kKnobs) addAndMakeVisible (knobs.add (new Knob (s, ids::osc (l, o, k.parameter), k.caption)));
}
void GranularPage::GrainControls::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (52);
    for (int i = 0; i < choices.size(); ++i)
    {
        auto cell = Rectangle<int> (top.getX() + top.getWidth() * i / choices.size(), top.getY(), top.getWidth() / choices.size(), top.getHeight()).withTrimmedRight (10);
        titles[i]->setBounds (cell.removeFromTop (20));
        choices[i]->setBounds (cell.removeFromTop (30));
    }
    r.removeFromTop (8);
    const auto first = r.removeFromTop (r.getHeight() / 2);
    layoutRow (first, { knobs[0], knobs[1], knobs[2], knobs[3], knobs[4] });
    layoutRow (r, { knobs[5], knobs[6], knobs[7], knobs[8], knobs[9] });
}

//==============================================================================
GranularPage::GranularPage (State& s, int l, EditorContext& c)
    : LayerView (s, l), context (c), viewPanel (title (l, "SAMPLE")), grainPanel (title (l, "GRAINS"))
{
    showIn (*this, { &viewPanel, &grainPanel, &browserPanel, &zonePanel });
    showIn (viewPanel, { &view, &memory });
    showIn (browserPanel, { &files, &path, &status });
    showIn (zonePanel, { &zones, &root, &low, &high, &tune, &gain, &slicing });
    for (int o = 0; o < kNumOscs; ++o) grainPanel.addChildComponent (controls.add (new GrainControls (s, l, o)));

    for (int o = 0; o < kNumOscs; ++o)
        oscButtons[o] = &button (browserPanel, "OSC " + String (o + 1), "Edit the samples of oscillator " + String (o + 1), [this, o] { showOscillator (o); });
    homeButton    = &button (browserPanel, "MY SAMPLES", "Your sample folder, where collected samples go", [this] { SampleLibrary::folder().createDirectory(); browse (SampleLibrary::folder()); });
    factoryButton = &button (browserPanel, "FACTORY", "Sounds that come with the instrument", [this]
    {
        PopupMenu menu;
        for (int i = 0; i < FactorySamples::names().size(); ++i) menu.addItem (i + 1, FactorySamples::names()[i]);
        const Component::SafePointer<GranularPage> safe (this);
        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (*factoryButton), [safe] (int result)
        {
            if (safe == nullptr || result <= 0) return;
            safe->context.undo.changeSamples (safe->context.samples, safe->layer, safe->oscillator, FactorySamples::map (result - 1));
            safe->say ("Loaded " + FactorySamples::names()[result - 1]);
            safe->refresh();
        });
    });
    upButton      = &button (browserPanel, "UP", "The folder above this one", [this] { browse (folder.getParentDirectory()); });
    replaceButton = &button (browserPanel, "LOAD", "Use the selected file instead of what is there now", [this] { openRow (files.selected()); });
    addButton     = &button (browserPanel, "ADD ZONE", "Add the selected file as one more zone", [this]
    {
        const int row = files.selected();
        if (isPositiveAndBelow (row, entries.size()) && SampleLibrary::isAudioFile (entries[row])) addFiles ({ entries[row] }, false);
    });

    loopButton    = &button (zonePanel, "LOOP", "Repeat between the loop markers", [this] { changeZone ([] (SampleZone& z) { z.loop = ! z.loop; }); });
    reverseButton = &button (zonePanel, "REVERSE", "Play this zone backwards", [this] { changeZone ([] (SampleZone& z) { z.reverse = ! z.reverse; }); });
    detectButton  = &button (zonePanel, "FIND ROOT", "Read the root note and tuning from the sound", [this]
    {
        if (zone() == nullptr) return;
        SampleZone z (*zone());
        if (! SampleLibrary::detectRoot (z)) { say ("No clear pitch was found in this sample", true); return; }
        changeZone ([&z] (SampleZone& target) { target.root = z.root; target.tune = z.tune; });
        say ("Root note " + noteName (z.root));
    });
    removeButton  = &button (zonePanel, "REMOVE", "Remove this zone", [this]
    {
        if (zone() == nullptr) return;
        auto z = map()->zones;
        z.erase (z.begin() + selectedZone);
        change (std::move (z));
    });
    mapButton     = &button (zonePanel, "AUTO MAP", "Spread the zones over the keyboard by their root notes", [this] { if (const auto m = map()) change (SampleLibrary::autoMapped (m->zones)); });
    locateButton  = &button (zonePanel, "LOCATE", "Look for missing samples in another folder", [this] { locate(); });
    collectButton = &button (zonePanel, "COLLECT", "Copy these samples into your sample folder", [this]
    {
        if (const auto m = map())
        {
            StringArray problems;
            if (auto copied = SampleLibrary::collected (*m, problems)) context.undo.changeSamples (context.samples, layer, oscillator, copied);
            say (problems, "Copied into " + SampleLibrary::folder().getFullPathName());
            refresh();
        }
    });
    packButton    = &button (zonePanel, "PACKAGE", "Write the zones and their samples into one file", [this] { package(); });

    view.onChange = [this] (const SampleZone& changed) { changeZone ([&changed] (SampleZone& z) { z = changed; }); };
    files.onOpen = [this] (int row) { openRow (row); };
    zones.onSelect = [this] (int row) { selectedZone = row; revision = -1; refresh(); };

    struct Setting { Slider& slider; const char* name; double low, high, step; std::function<void (SampleZone&, double)> apply; std::function<String (double)> text; };
    const auto asNote = [] (double v) { return noteName (roundToInt (v)); };
    const Setting settings[] {
        { root, "Root ", 0, 127, 1, [] (SampleZone& z, double v) { z.root = roundToInt (v); }, asNote },
        { low, "From ", 0, 127, 1, [] (SampleZone& z, double v) { z.low = roundToInt (v); z.high = jmax (z.high, z.low); }, asNote },
        { high, "To ", 0, 127, 1, [] (SampleZone& z, double v) { z.high = roundToInt (v); z.low = jmin (z.low, z.high); }, asNote },
        { tune, "Tune ", -100, 100, 1, [] (SampleZone& z, double v) { z.tune = static_cast<float> (v); }, [] (double v) { return String (roundToInt (v)) + " ct"; } },
        { gain, "Gain ", -36, 12, 0.5, [] (SampleZone& z, double v) { z.gain = static_cast<float> (v); }, [] (double v) { return String (v, 1) + " dB"; } } };
    for (const auto& x : settings)
    {
        x.slider.setSliderStyle (Slider::LinearBar);
        x.slider.setRange (x.low, x.high, x.step);
        x.slider.setTitle (String (x.name).trim());
        x.slider.setColour (Slider::trackColourId, colours::track);
        x.slider.setChangeNotificationOnlyOnRelease (true); // one undo step per move
        const String prefix (x.name);
        const auto text = x.text;
        x.slider.textFromValueFunction = [prefix, text] (double v) { return prefix + text (v); };
        x.slider.valueFromTextFunction = [prefix] (const String& t)
        {
            const auto typed = (t.startsWithIgnoreCase (prefix) ? t.substring (prefix.length()) : t).trim();
            for (int n = 0; n < 128; ++n) if (typed.equalsIgnoreCase (noteName (n))) return static_cast<double> (n);
            return typed.getDoubleValue();
        };
        x.slider.updateText();
        x.slider.onValueChange = [this, &slider = x.slider, apply = x.apply] { changeZone ([&] (SampleZone& z) { apply (z, slider.getValue()); }); };
    }

    slicing.setTextWhenNothingSelected ("Slice...");
    slicing.setTitle ("Slice");
    slicing.addItem ("Slice at hits", 1);
    for (int n : { 4, 8, 16, 32 }) slicing.addItem ("Slice into " + String (n), n);
    slicing.onChange = [this]
    {
        const int id = slicing.getSelectedId();
        if (id == 0) return;
        slicing.setSelectedId (0, dontSendNotification); // an action rather than a setting
        slice (id == 1 ? 0 : id);
    };

    for (auto* t : { &path, &status, &memory })
    {
        t->setFont (font (15.0f));
        t->setColour (Label::textColourId, colours::dim);
        t->setBorderSize ({ 0, 0, 0, 0 });
        t->setMinimumHorizontalScale (0.75f);
    }
    memory.setJustificationType (Justification::centredRight);
    const auto own = SampleLibrary::folder();
    browse (own.isDirectory() ? own : File::getSpecialLocation (File::userMusicDirectory));
    showOscillator (0);
}

TextButton& GranularPage::button (Panel& parent, const String& text, const String& tip, std::function<void()> action)
{
    auto* b = buttons.add (new TextButton (text));
    b->setTooltip (tip);
    b->onClick = std::move (action);
    parent.addAndMakeVisible (b);
    return *b;
}

void GranularPage::say (const String& t, bool problem)
{
    status.setText (t, dontSendNotification);
    status.setTooltip (t);
    status.setColour (Label::textColourId, problem ? colours::warn : colours::dim);
}
void GranularPage::say (const StringArray& problems, const String& success)
{
    say (problems.isEmpty() ? success : problems.joinIntoString (". "), ! problems.isEmpty());
}

void GranularPage::showOscillator (int o)
{
    oscillator = o;
    selectedZone = 0;
    for (int i = 0; i < kNumOscs; ++i)
    {
        oscButtons[i]->setToggleState (i == o, dontSendNotification);
        controls[i]->setVisible (i == o);
    }
    revision = -1;
    say ({});
    refresh();
}

const SampleZone* GranularPage::zone() const
{
    return shown != nullptr && isPositiveAndBelow (selectedZone, static_cast<int> (shown->zones.size())) ? &shown->zones[static_cast<size_t> (selectedZone)] : nullptr;
}

void GranularPage::refresh()
{
    refreshEnablement();
    const auto value = [this] (int p) { return state.getRawParameterValue (ids::osc (layer, oscillator, p))->load(); };
    view.setPosition (value (osc::grPosition), value (osc::grMode) < 0.5f ? value (osc::grPosRandom) : 0.0f);
    if (revision == context.samples.getRevision()) return;
    revision = context.samples.getRevision();

    shown = map();
    const int count = shown != nullptr ? static_cast<int> (shown->zones.size()) : 0;
    selectedZone = jlimit (0, jmax (0, count - 1), selectedZone);
    StringArray names;
    if (shown != nullptr)
        for (auto& z : shown->zones)
            names.add ((z.low == z.high ? noteName (z.low) : noteName (z.low) + " - " + noteName (z.high)) + "   " + (z.audio->missing() ? "Missing: " : "") + z.audio->name);
    zones.setRows (names);
    zones.select (count > 0 ? selectedZone : -1);
    view.show (shown, selectedZone);

    const auto* z = zone();
    const bool usable = z != nullptr && ! z->audio->missing();
    for (Component* c : std::initializer_list<Component*> { &root, &low, &high, &tune, &gain, loopButton, reverseButton, removeButton }) c->setEnabled (z != nullptr);
    detectButton->setEnabled (usable);
    slicing.setEnabled (usable);
    mapButton->setEnabled (count > 1);
    collectButton->setEnabled (count > 0);
    packButton->setEnabled (count > 0);
    locateButton->setEnabled (shown != nullptr && std::any_of (shown->zones.begin(), shown->zones.end(), [] (const SampleZone& x) { return x.audio->missing(); }));
    if (z != nullptr)
    {
        root.setValue (z->root, dontSendNotification);
        low.setValue (z->low, dontSendNotification);
        high.setValue (z->high, dontSendNotification);
        tune.setValue (z->tune, dontSendNotification);
        gain.setValue (z->gain, dontSendNotification);
    }
    loopButton->setToggleState (z != nullptr && z->loop, dontSendNotification);
    reverseButton->setToggleState (z != nullptr && z->reverse, dontSendNotification);

    String text (static_cast<double> (context.samples.bytesInUse()) / 1048576.0, 1);
    text << " MB of samples in memory";
    if (usable) text = String (z->audio->length / z->audio->sampleRate, 2) + " s, " + String (z->audio->sampleRate / 1000.0, 1) + " kHz, " + (z->audio->numChannels > 1 ? "stereo" : "mono") + "   |   " + text;
    memory.setText (text, dontSendNotification);
}

void GranularPage::refreshEnablement() // grain settings do nothing in Sampler mode, and density nothing when synced
{
    const auto now = [this] (int p) { return currentChoice (state, ids::osc (layer, oscillator, p)); };
    const bool clouds = now (osc::grMode) == 0;
    auto& c = *controls[oscillator];
    for (int i = 0; i < c.choices.size(); ++i)
    {
        const int p = kChoices[i].parameter;
        c.choices[i]->setEnabled (clouds || p == osc::grMode || p == osc::grReverse);
    }
    for (int i = 0; i < c.knobs.size(); ++i)
    {
        const int p = kKnobs[i].parameter;
        bool on = clouds || p == osc::grPosition || p == osc::grPitch;
        if (p == osc::grDensity) on = on && now (osc::grSync) == 0;
        if (p == osc::grSpeed)   on = on && now (osc::grFreeze) == 0;
        c.knobs[i]->setEnabled (on);
    }
}

void GranularPage::change (std::vector<SampleZone> z)
{
    for (auto& x : z) x.repair();
    context.undo.changeSamples (context.samples, layer, oscillator, z.empty() ? nullptr : std::make_shared<const SampleMap> (std::move (z)));
    refresh();
}

void GranularPage::changeZone (const std::function<void (SampleZone&)>& edit)
{
    const auto m = map();
    if (m == nullptr || ! isPositiveAndBelow (selectedZone, static_cast<int> (m->zones.size()))) return;
    auto z = m->zones;
    edit (z[static_cast<size_t> (selectedZone)]);
    change (std::move (z));
}

//==============================================================================
void GranularPage::browse (const File& where)
{
    if (! where.isDirectory()) return;
    folder = where;
    path.setText (where.getFullPathName(), dontSendNotification);
    entries.clear();
    auto folders = where.findChildFiles (File::findDirectories | File::ignoreHiddenFiles, false);
    folders.sort();
    auto sounds = where.findChildFiles (File::findFiles | File::ignoreHiddenFiles, false, "*.wav;*.aif;*.aiff;*" + String (SampleLibrary::kPackageExtension));
    sounds.sort();
    StringArray rows;
    for (auto& f : folders) { entries.add (f); rows.add ("[" + f.getFileName() + "]"); }
    for (auto& f : sounds)  { entries.add (f); rows.add (f.getFileName()); }
    files.setRows (rows);
    files.select (-1);
}

void GranularPage::openRow (int row)
{
    if (! isPositiveAndBelow (row, entries.size())) return;
    const auto f = entries[row]; // a copy: browse() replaces the list
    if (f.isDirectory()) browse (f);
    else addFiles ({ f }, true);
}

bool GranularPage::isInterestedInFileDrag (const StringArray& dropped)
{
    for (auto& f : dropped)
        if (! SampleLibrary::isAudioFile (File (f)) && ! File (f).hasFileExtension (SampleLibrary::kPackageExtension)) return false;
    return ! dropped.isEmpty();
}
void GranularPage::filesDropped (const StringArray& dropped, int, int)
{
    Array<File> list;
    for (auto& f : dropped) list.add (File (f));
    addFiles (list, true);
}

void GranularPage::addFiles (const Array<File>& list, bool replace)
{
    std::vector<SampleZone> z;
    if (const auto m = map(); m != nullptr && ! replace) z = m->zones;
    const auto before = z.size();
    StringArray problems;
    for (auto& f : list)
    {
        if (static_cast<int> (z.size()) >= SampleMap::kMaxZones) { problems.add ("Only " + String (SampleMap::kMaxZones) + " zones fit in one oscillator"); break; }
        if (f.hasFileExtension (SampleLibrary::kPackageExtension))
        {
            if (const auto unpacked = SampleLibrary::readPackage (f, problems)) z.insert (z.end(), unpacked->zones.begin(), unpacked->zones.end());
            continue;
        }
        String problem;
        if (auto a = SampleLibrary::load (f, problem)) z.push_back (SampleLibrary::wholeZone (std::move (a)));
        else problems.add (problem);
    }
    const auto added = z.size() - before;
    if (added > 0)
    {
        if (list.size() > 1) z = SampleLibrary::autoMapped (std::move (z)); // several files at once are meant as a keyboard map
        selectedZone = replace ? 0 : static_cast<int> (before);
        change (std::move (z));
    }
    say (problems, added == 1 ? "Loaded" : "Loaded " + String (static_cast<int> (added)) + " zones");
}

void GranularPage::slice (int pieces)
{
    const auto* z = zone();
    if (z == nullptr || z->audio->missing()) return;
    constexpr int firstKey = 36; // C2, where drum pads usually begin
    auto cut = pieces > 0 ? SampleLibrary::slicedEvenly (*z, pieces, firstKey) : SampleLibrary::slicedAtHits (*z, firstKey);
    const int count = static_cast<int> (cut.size());
    selectedZone = 0;
    change (std::move (cut));
    say (count == 1 ? "Only one piece was found" : String (count) + " pieces, from " + noteName (firstKey) + " to " + noteName (firstKey + count - 1));
}

void GranularPage::locate()
{
    dialog = std::make_unique<FileChooser> ("Choose a folder that contains the missing samples", folder);
    dialog->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [safe = SafePointer<GranularPage> (this)] (const FileChooser& c)
    {
        if (safe == nullptr || ! c.getResult().isDirectory()) return;
        const auto m = safe->map();
        if (m == nullptr) return;
        int found = 0;
        auto fixed = SampleLibrary::relocated (*m, c.getResult(), found);
        if (found > 0) safe->context.undo.changeSamples (safe->context.samples, safe->layer, safe->oscillator, fixed);
        safe->refresh();
        safe->say (found > 0 ? "Found samples for " + String (found) + " zones" : String ("None of the missing samples are in that folder"), found == 0);
    });
}

void GranularPage::package()
{
    const auto m = map();
    if (m == nullptr) return;
    const auto suggested = File::createFileWithoutCheckingPath (m->zones.front().audio->name).getFileNameWithoutExtension() + SampleLibrary::kPackageExtension;
    dialog = std::make_unique<FileChooser> ("Save a sample package", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (File::createLegalFileName (suggested)), "*" + String (SampleLibrary::kPackageExtension));
    dialog->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [safe = SafePointer<GranularPage> (this), m] (const FileChooser& c)
    {
        if (safe == nullptr || c.getResult() == File()) return;
        const auto file = c.getResult().withFileExtension (SampleLibrary::kPackageExtension);
        const auto problem = SampleLibrary::writePackage (*m, file);
        safe->say (problem.isEmpty() ? "Saved " + file.getFileName() : problem, problem.isNotEmpty());
    });
}

//==============================================================================
void GranularPage::inRow (Rectangle<int> r, std::initializer_list<Component*> items)
{
    const int n = static_cast<int> (items.size()), w = (r.getWidth() - 6 * (n - 1)) / n;
    for (auto* c : items) { c->setBounds (r.removeFromLeft (w)); r.removeFromLeft (6); }
}

void GranularPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    auto right = r.removeFromRight (470);
    r.removeFromRight (gap);
    viewPanel.setBounds (r.removeFromTop (340));
    r.removeFromTop (gap);
    grainPanel.setBounds (r);
    view.setBounds (viewPanel.content());
    memory.setBounds (viewPanel.getWidth() - 18 - 520, 12, 520, 22);
    for (auto* c : controls) c->setBounds (grainPanel.content());

    const auto next = [&] (Rectangle<int>& a, int height) { const auto row = a.removeFromTop (height); a.removeFromTop (6); return row; };
    browserPanel.setBounds (right.removeFromTop (376));
    right.removeFromTop (gap);
    zonePanel.setBounds (right);
    auto b = browserPanel.content();
    inRow (next (b, 30), { oscButtons[0], oscButtons[1], oscButtons[2] });
    auto place = next (b, 28);
    homeButton->setBounds (place.removeFromRight (120));
    place.removeFromRight (6);
    upButton->setBounds (place.removeFromRight (56));
    place.removeFromRight (6);
    path.setBounds (place);
    status.setBounds (b.removeFromBottom (22));
    b.removeFromBottom (6);
    inRow (b.removeFromBottom (30), { replaceButton, addButton, factoryButton });
    b.removeFromBottom (6);
    files.setBounds (b);

    auto z = zonePanel.content();
    auto bottom = z.removeFromBottom (4 * 30 + 3 * 6);
    z.removeFromBottom (6);
    zones.setBounds (z);
    inRow (next (bottom, 30), { &root, &low, &high });
    inRow (next (bottom, 30), { &tune, &gain, loopButton, reverseButton });
    inRow (next (bottom, 30), { &slicing, detectButton, mapButton, removeButton });
    inRow (bottom.removeFromTop (30), { locateButton, collectButton, packButton });
}
}
