#include "WavetablePage.h"

namespace penta
{
using namespace juce;
namespace
{
String title (int l, const char* t) { return String (l == 0 ? "LAYER A  /  " : "LAYER B  /  ") + t; }
void drawWell (Graphics& g, Rectangle<float> r)
{
    g.setColour (colours::well);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
}
}

//==============================================================================
void WaveCanvas::paint (Graphics& g)
{
    drawWell (g, getLocalBounds().toFloat());
    const auto r = plot();
    g.setColour (colours::track.withAlpha (0.6f));
    for (int i = 1; i < 4; ++i) g.drawVerticalLine (roundToInt (r.getX() + r.getWidth() * (float) i / 4.0f), r.getY(), r.getBottom());
    g.drawHorizontalLine (roundToInt (r.getCentreY()), r.getX(), r.getRight());
    if (frame == nullptr) return;
    Path p;
    const auto n = frame->size();
    for (size_t i = 0; i <= n; ++i)
    {
        const Point<float> pt (r.getX() + r.getWidth() * (float) i / (float) n, r.getCentreY() - jlimit (-1.0f, 1.0f, (*frame)[i % n]) * 0.5f * r.getHeight());
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    g.setColour (findColour (accentBrightId, true));
    g.strokePath (p, PathStrokeType (2.2f, PathStrokeType::curved));
}

void WaveCanvas::stroke (Point<float> to)
{
    if (frame == nullptr) return;
    const auto r = plot();
    Wavetable::Frame f (*frame);
    const int n = (int) f.size();
    const auto index = [&] (float x) { return jlimit (0, n - 1, (int) ((x - r.getX()) / r.getWidth() * (float) n)); };
    const auto value = [&] (float y) { return jlimit (-1.0f, 1.0f, (r.getCentreY() - y) / (0.5f * r.getHeight())); };
    auto a = last, b = to;
    if (a.x > b.x) std::swap (a, b);
    const int i0 = index (a.x), i1 = index (b.x);
    for (int i = i0; i <= i1; ++i) f[(size_t) i] = value (i1 > i0 ? a.y + (b.y - a.y) * (float) (i - i0) / (float) (i1 - i0) : to.y);
    last = to;
    if (onDraw) onDraw (std::move (f));
}

//==============================================================================
void HarmonicCanvas::show (Wavetable::FramePtr f)
{
    if (f == frame) return;
    frame = std::move (f);
    spectrum = tools::toSpectrum (*frame);
    repaint();
}
int HarmonicCanvas::barAt (float x) const { const auto r = plot(); return jlimit (1, kBars, 1 + (int) ((x - r.getX()) / r.getWidth() * kBars)); }
void HarmonicCanvas::mouseMove (const MouseEvent& e) { const int b = barAt (e.position.x); if (b != hovered) { hovered = b; repaint(); } }

void HarmonicCanvas::stroke (Point<float> to)
{
    if (frame == nullptr) return;
    const auto r = plot();
    const int a = barAt (last.x), b = barAt (to.x);
    for (int h = jmin (a, b); h <= jmax (a, b) && h < (int) spectrum.magnitude.size(); ++h)
    {
        const float t = a == b ? 1.0f : (float) (h - a) / (float) (b - a);
        const float up = jlimit (0.0f, 1.0f, (r.getBottom() - (last.y + t * (to.y - last.y))) / r.getHeight());
        spectrum.magnitude[(size_t) h] = up <= 0.005f ? 0.0f : Decibels::decibelsToGain (-60.0f + 60.0f * up, -100.0f);
    }
    last = to;
    hovered = b;
    auto f = tools::fromSpectrum (spectrum, (int) frame->size());
    frame = Wavetable::share (f); // keeps show() from recalculating phases while a harmonic is at zero
    if (onDraw) onDraw (std::move (f));
    repaint();
}

void HarmonicCanvas::paint (Graphics& g)
{
    drawWell (g, getLocalBounds().toFloat());
    const auto r = plot();
    g.setFont (font (13.0f));
    for (int db : { -20, -40 })
    {
        const float y = r.getY() - r.getHeight() * (float) db / 60.0f;
        g.setColour (colours::track.withAlpha (0.6f));
        g.drawHorizontalLine (roundToInt (y), r.getX(), r.getRight());
        g.setColour (colours::dim);
        g.drawText (String (db) + " dB", Rectangle<float> (r.getRight() - 60.0f, y - 15.0f, 58.0f, 14.0f), Justification::right);
    }
    const float w = r.getWidth() / kBars;
    for (int h = 1; h <= kBars; ++h)
    {
        const float db = h < (int) spectrum.magnitude.size() ? Decibels::gainToDecibels (spectrum.magnitude[(size_t) h], -60.0f) : -60.0f;
        const auto column = Rectangle<float> (r.getX() + w * (float) (h - 1), r.getY(), w, r.getHeight()).reduced (1.5f, 0.0f);
        g.setColour (h == hovered ? colours::track.withAlpha (0.7f) : colours::track.withAlpha (0.25f));
        g.fillRect (column);
        g.setColour (findColour (h == hovered ? accentBrightId : accentId, true));
        g.fillRect (column.withTop (r.getBottom() - r.getHeight() * jlimit (0.0f, 1.0f, 1.0f + db / 60.0f)));
        if (h == 1 || h % 8 == 0)
        {
            g.setColour (colours::dim);
            g.drawText (String (h), column.withY (r.getBottom() + 3.0f).withHeight (15.0f).expanded (12.0f, 0.0f), Justification::centred);
        }
    }
}

//==============================================================================
void FrameStack::show (WavetablePtr t, int s)
{
    if (t == table && s == selected) return;
    table = std::move (t);
    selected = s;
    repaint();
}
void FrameStack::choose (const MouseEvent& e)
{
    if (table == nullptr || ! onChoose) return;
    const float t = 1.0f - (e.position.y - 40.0f) / jmax (1.0f, (float) getHeight() - 60.0f);
    onChoose (jlimit (0, table->numFrames() - 1, roundToInt (t * (float) (table->numFrames() - 1))));
}
void FrameStack::paint (Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    drawWell (g, area);
    if (table == nullptr) return;
    const int n = table->numFrames(), shown = jmin (n, 40);
    const float waveWidth = area.getWidth() - 64.0f, height = area.getHeight() - 60.0f;
    const auto draw = [&] (int f, bool strong)
    {
        const float depth = n > 1 ? (float) f / (float) (n - 1) : 0.0f; // the last frame is at the back, up and to the right
        const float x0 = area.getX() + 12.0f + depth * 40.0f, y0 = area.getBottom() - 20.0f - depth * height;
        const auto& w = table->frame (f);
        Path p;
        for (int i = 0; i <= 96; ++i)
        {
            const Point<float> pt (x0 + waveWidth * (float) i / 96.0f, y0 - jlimit (-1.0f, 1.0f, w[(size_t) i * w.size() / 96 % w.size()]) * 16.0f);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        g.setColour (strong ? findColour (accentBrightId, true) : findColour (accentId, true).withAlpha (0.75f - 0.45f * depth));
        g.strokePath (p, PathStrokeType (strong ? 2.6f : 1.0f));
    };
    for (int i = shown; --i >= 0;) draw (shown > 1 ? i * (n - 1) / (shown - 1) : 0, false);
    draw (jmin (selected, n - 1), true);
}

//==============================================================================
WavetablePage::WavetablePage (State& s, int l, EditorContext& c)
    : LayerView (s, l), context (c), wavePanel (title (l, "WAVEFORM")), harmonicPanel (title (l, "HARMONICS 1 TO 64")), chooser (c, l, 0)
{
    showIn (*this, { &wavePanel, &harmonicPanel, &tablePanel, &framePanel, &shapePanel });
    showIn (wavePanel, { &canvas, &stack });
    showIn (harmonicPanel, { &harmonics });
    showIn (tablePanel, { &chooser, &name, &status });
    showIn (framePanel, { &frameSlider, &morphFrom, &morphTo, &count, &size, &frameLabel, &countLabel, &sizeLabel, &morphLabel });
    showIn (shapePanel, { &formula, &hint });

    for (int o = 0; o < kNumOscs; ++o)
        oscButtons[o] = &button (tablePanel, "OSC " + String (o + 1), "Edit the table of oscillator " + String (o + 1), [this, o] { showOscillator (o); });
    saveButton      = &button (tablePanel, "SAVE", "Save under this name in your wavetable folder", [this] { save(); });
    importButton    = &button (tablePanel, "IMPORT", "Read a wavetable or a recording (WAV, AIFF). You can also drop a file here", [this] { chooseFile (false); });
    resynthButton   = &button (tablePanel, "RESYNTH", "Rebuild a recording from its harmonics, following its pitch", [this] { chooseFile (true); });
    exportButton    = &button (tablePanel, "EXPORT", "Write a WAV file with 2048 samples per frame", [this] { exportFile(); });
    copyButton      = &button (framePanel, "COPY", "Copy this frame", [this] { clipboard = table()->frames[(size_t) frame]; });
    pasteButton     = &button (framePanel, "PASTE", "Replace this frame with the copied one", [this] { const auto t = table(); change (tools::withFrame (*t, frame, tools::resized (*clipboard, t->frameSize))); });
    addButton       = &button (framePanel, "ADD", "Insert a copy after this frame", [this] { change (tools::withInserted (*table(), frame)); setFrame (frame + 1); });
    removeButton    = &button (framePanel, "REMOVE", "Remove this frame", [this] { change (tools::withRemoved (*table(), frame)); });
    const auto morph = [this] (tools::Morph m) { change (tools::withMorph (*table(), (int) morphFrom.getValue() - 1, (int) morphTo.getValue() - 1, m)); };
    crossfadeButton = &button (framePanel, "CROSSFADE", "Fill the frames in between by blending the two waves", [morph] { morph (tools::Morph::crossfade); });
    spectralButton  = &button (framePanel, "SPECTRAL", "Fill the frames in between harmonic by harmonic", [morph] { morph (tools::Morph::spectral); });
    thisFrame       = &button (shapePanel, "THIS FRAME", "Formula and processing change only this frame", [this] { thisFrame->setToggleState (true, dontSendNotification); allFrames->setToggleState (false, dontSendNotification); });
    allFrames       = &button (shapePanel, "ALL FRAMES", "Formula and processing change every frame", [this] { thisFrame->setToggleState (false, dontSendNotification); allFrames->setToggleState (true, dontSendNotification); });
    makeButton      = &button (shapePanel, "MAKE", "Calculate the wave from the formula", [this] { makeFromFormula(); });
    smoothButton    = &button (shapePanel, "SMOOTH", "Soften corners; press again for more", [this] { processFrames ([] (auto& f) { tools::smooth (f); }); });
    normaliseButton = &button (shapePanel, "NORMALIZE", "Raise the peak to full level", [this] { processFrames ([] (auto& f) { tools::removeDC (f); tools::normalise (f); }); });
    alignButton     = &button (shapePanel, "ALIGN PHASE", "Start all harmonics together, so frames blend without cancelling", [this] { processFrames ([] (auto& f) { f = tools::alignedPhases (f); }); });
    allFrames->setToggleState (true, dontSendNotification);

    const auto start = [this] { refresh(); beforeDrag = table(); }; // refresh first: the table may have changed since the last timer tick
    const auto draw = [this] (Wavetable::Frame f) { context.tables.set (layer, oscillator, tools::withFrame (*table(), frame, std::move (f))); refresh(); };
    const auto end = [this] { context.undo.changeTable (context.tables, layer, oscillator, beforeDrag, table()); beforeDrag = nullptr; };
    canvas.onStart = harmonics.onStart = start;
    canvas.onDraw = harmonics.onDraw = draw;
    canvas.onEnd = harmonics.onEnd = end;
    stack.onChoose = [this] (int f) { setFrame (f); };

    frameSlider.setTitle ("Frame");
    frameSlider.setTextBoxStyle (Slider::TextBoxRight, false, 60, 26);
    frameSlider.onValueChange = [this] { setFrame ((int) frameSlider.getValue() - 1); };
    for (auto* m : { &morphFrom, &morphTo }) { m->setRange (1, 2, 1); m->setColour (Slider::trackColourId, colours::track); }
    morphTo.setValue (2, dontSendNotification); // stays at the last frame until moved
    morphFrom.setTitle ("Morph from frame");
    morphTo.setTitle ("Morph to frame");
    for (int n : { 64, 128, 256 }) count.addItem (String (n), n);
    for (int n : { 256, 512, 1024, 2048 }) size.addItem (String (n), n);
    count.setTitle ("Number of frames");
    size.setTitle ("Samples per frame");
    count.onChange = [this] { if (count.getSelectedId() > 0) change (tools::withFrameCount (*table(), count.getSelectedId())); };
    size.onChange = [this] { if (size.getSelectedId() > 0 && size.getSelectedId() != table()->frameSize) change (tools::withFrameSize (*table(), size.getSelectedId())); };

    const std::pair<Label*, const char*> labels[] { { &frameLabel, "FRAME" }, { &countLabel, "COUNT" }, { &sizeLabel, "SAMPLES" }, { &morphLabel, "MORPH" } };
    for (auto& [label, text] : labels)
    {
        label->setText (text, dontSendNotification);
        label->setFont (font (15.0f, true));
        label->setColour (Label::textColourId, colours::dim);
        label->setBorderSize ({ 0, 0, 0, 0 });
    }
    hint.setText ("x: place in the wave (0 to 1), y: place in the table. sin cos tan abs sqrt exp log tanh floor sign min max pow mod saw tri square", dontSendNotification);
    for (auto* t : { &hint, &status })
    {
        t->setFont (font (15.0f));
        t->setColour (Label::textColourId, colours::dim);
        t->setBorderSize ({ 0, 0, 0, 0 });
        t->setJustificationType (Justification::centredLeft);
        t->setMinimumHorizontalScale (0.8f);
    }
    for (auto* e : { &formula, &name }) { e->setFont (font (17.0f)); e->setIndents (8, 6); }
    formula.setTitle ("Formula");
    name.setTitle ("Name of the table");
    formula.setText ("sin(2*pi*x + 4*y*sin(6*pi*x))", false);
    formula.onReturnKey = [this] { makeFromFormula(); };
    showOscillator (0);
}

TextButton& WavetablePage::button (Panel& parent, const String& text, const String& tip, std::function<void()> action)
{
    auto* b = buttons.add (new TextButton (text));
    b->setTooltip (tip);
    b->onClick = std::move (action);
    parent.addAndMakeVisible (b);
    return *b;
}

void WavetablePage::say (const String& t, bool problem)
{
    status.setText (t, dontSendNotification);
    status.setColour (Label::textColourId, problem ? colours::warn : colours::dim);
}

void WavetablePage::showOscillator (int o)
{
    oscillator = o;
    for (int i = 0; i < kNumOscs; ++i) oscButtons[i]->setToggleState (i == o, dontSendNotification);
    chooser.setOscillator (o);
    revision = -1;
    say ({});
    refresh();
}

void WavetablePage::setFrame (int f)
{
    frame = jlimit (0, table()->numFrames() - 1, f);
    revision = -1;
    refresh();
}

void WavetablePage::refresh()
{
    pasteButton->setEnabled (clipboard != nullptr);
    if (revision == context.tables.getRevision()) return;
    revision = context.tables.getRevision();
    const auto t = table();
    const int n = t->numFrames();
    frame = jmin (frame, n - 1);
    canvas.show (t->frames[(size_t) frame]);
    harmonics.show (t->frames[(size_t) frame]);
    stack.show (t, frame);
    if (! name.hasKeyboardFocus (true)) name.setText (t->name, false);

    frameSlider.setEnabled (n > 1);
    frameSlider.setRange (1, jmax (2, n), 1);
    frameSlider.setValue (frame + 1, dontSendNotification);
    const bool wasFull = (int) morphTo.getValue() >= (int) morphTo.getMaximum();
    for (auto* m : { &morphFrom, &morphTo }) m->setRange (1, jmax (2, n), 1);
    if (wasFull) morphTo.setValue (n, dontSendNotification);
    count.setSelectedId (n == 64 || n == 128 || n == 256 ? n : 0, dontSendNotification);
    if (count.getSelectedId() == 0) count.setText (String (n), dontSendNotification);
    size.setSelectedId (t->frameSize, dontSendNotification);
    addButton->setEnabled (n < Wavetable::kMaxFrames);
    removeButton->setEnabled (n > 1);
    crossfadeButton->setEnabled (n > 2);
    spectralButton->setEnabled (n > 2);
}

void WavetablePage::change (WavetablePtr t)
{
    context.undo.changeTable (context.tables, layer, oscillator, table(), std::move (t));
    refresh();
}

void WavetablePage::processFrames (const FrameEdit& edit)
{
    const auto old = table();
    auto t = tools::edited (*old);
    for (int i = 0; i < t->numFrames(); ++i)
    {
        if (! allFrames->getToggleState() && i != frame) continue;
        Wavetable::Frame f (old->frame (i));
        edit (f);
        t->frames[(size_t) i] = Wavetable::share (std::move (f));
    }
    change (t);
}

void WavetablePage::makeFromFormula()
{
    Formula parsed;
    if (const auto problem = parsed.compile (formula.getText()); problem.isNotEmpty()) { say (problem, true); return; }
    const auto old = table();
    auto t = tools::edited (*old);
    const int n = t->numFrames();
    for (int i = 0; i < n; ++i)
        if (allFrames->getToggleState() || i == frame)
            t->frames[(size_t) i] = Wavetable::share (tools::fromFormula (parsed, t->frameSize, n > 1 ? (float) i / (float) (n - 1) : 0.0f));
    if (allFrames->getToggleState()) t->name = "Formula";
    change (t);
    say (allFrames->getToggleState() ? "Calculated " + String (n) + " frames" : "Calculated frame " + String (frame + 1));
}

bool WavetablePage::isInterestedInFileDrag (const StringArray& files)
{
    return files.size() == 1 && File (files[0]).hasFileExtension ("wav;aif;aiff");
}

void WavetablePage::import (const File& file, bool resynth)
{
    tools::Audio audio;
    if (const auto problem = tools::readAudio (file, audio); problem.isNotEmpty()) { say (problem, true); return; }
    String how;
    const auto tableName = file.getFileNameWithoutExtension();
    WavetablePtr t;
    if (! resynth) t = tools::importAudio (tableName, audio, how);
    else
    {
        t = tools::resynthesise (tableName, audio.samples, audio.sampleRate, 64);
        how = t != nullptr ? "Rebuilt 64 frames from the harmonics of the recording" : "No clear pitch was found in this recording";
    }
    if (t == nullptr) { say (how, true); return; }
    frame = 0;
    change (t);
    say (how);
}

void WavetablePage::chooseFile (bool resynth)
{
    dialog = std::make_unique<FileChooser> (resynth ? "Choose a recording to rebuild" : "Choose a wavetable or recording", File(), "*.wav;*.aif;*.aiff");
    dialog->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<WavetablePage> (this), resynth] (const FileChooser& c)
    {
        if (safe != nullptr && c.getResult() != File()) safe->import (c.getResult(), resynth);
    });
}

void WavetablePage::write (const File& file)
{
    const auto problem = tools::writeWav (*table(), file);
    say (problem.isEmpty() ? "Saved " + file.getFileName() : problem, problem.isNotEmpty());
}

void WavetablePage::exportFile()
{
    dialog = std::make_unique<FileChooser> ("Export wavetable", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (File::createLegalFileName (table()->name) + ".wav"), "*.wav");
    dialog->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [safe = SafePointer<WavetablePage> (this)] (const FileChooser& c)
    {
        if (safe != nullptr && c.getResult() != File()) safe->write (c.getResult().withFileExtension ("wav"));
    });
}

void WavetablePage::save()
{
    const auto wanted = File::createLegalFileName (name.getText().trim());
    if (wanted.isEmpty()) { say ("Type a name first", true); return; }
    const auto file = tools::userFolder().getChildFile (wanted + ".wav");
    const auto go = [safe = SafePointer<WavetablePage> (this), file, wanted]
    {
        if (safe == nullptr) return;
        auto t = tools::edited (*safe->table());
        t->name = wanted;
        safe->change (t);
        safe->write (file);
        safe->chooser.fill();
    };
    if (! file.existsAsFile()) { go(); return; }
    AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon).withTitle ("Replace wavetable?")
                                .withMessage ("\"" + wanted + "\" already exists in your folder.").withButton ("Replace", 1).withButton ("Cancel", 0).withAssociatedComponent (this),
                            [go] (int answer) { if (answer == 1) go(); });
}

void WavetablePage::inRow (Rectangle<int> r, std::initializer_list<Component*> items)
{
    const int n = (int) items.size(), w = (r.getWidth() - 6 * (n - 1)) / n;
    for (auto* c : items) { c->setBounds (r.removeFromLeft (w)); r.removeFromLeft (6); }
}

void WavetablePage::resized()
{
    constexpr int gap = 12, line = 32, space = 8;
    auto r = getLocalBounds();
    auto right = r.removeFromRight (470);
    r.removeFromRight (gap);
    wavePanel.setBounds (r.removeFromTop (420));
    r.removeFromTop (gap);
    harmonicPanel.setBounds (r);
    auto w = wavePanel.content();
    stack.setBounds (w.removeFromRight (240));
    w.removeFromRight (10);
    canvas.setBounds (w);
    harmonics.setBounds (harmonicPanel.content());

    tablePanel.setBounds (right.removeFromTop (250));
    right.removeFromTop (gap);
    framePanel.setBounds (right.removeFromTop (262));
    right.removeFromTop (gap);
    shapePanel.setBounds (right);

    const auto next = [&] (Rectangle<int>& a) { const auto row = a.removeFromTop (line); a.removeFromTop (space); return row; };
    auto t = tablePanel.content();
    inRow (next (t), { oscButtons[0], oscButtons[1], oscButtons[2] });
    chooser.setBounds (next (t));
    auto named = next (t);
    saveButton->setBounds (named.removeFromRight (100));
    named.removeFromRight (6);
    name.setBounds (named);
    inRow (next (t), { importButton, resynthButton, exportButton });
    status.setBounds (t);

    auto f = framePanel.content();
    auto first = next (f);
    frameLabel.setBounds (first.removeFromLeft (70));
    frameSlider.setBounds (first);
    inRow (next (f), { copyButton, pasteButton, addButton, removeButton });
    auto sizes = next (f);
    countLabel.setBounds (sizes.removeFromLeft (70));
    count.setBounds (sizes.removeFromLeft (120));
    sizes.removeFromLeft (20);
    sizeLabel.setBounds (sizes.removeFromLeft (80));
    size.setBounds (sizes);
    auto m = next (f);
    morphLabel.setBounds (m.removeFromLeft (70));
    inRow (m, { &morphFrom, &morphTo });
    inRow (next (f).withTrimmedLeft (70), { crossfadeButton, spectralButton });

    auto s = shapePanel.content();
    inRow (next (s), { thisFrame, allFrames });
    auto text = next (s);
    makeButton->setBounds (text.removeFromRight (90));
    text.removeFromRight (6);
    formula.setBounds (text);
    inRow (next (s), { smoothButton, normaliseButton, alignButton });
    hint.setBounds (s);
}
}
