#include "FmPage.h"

namespace penta
{
using namespace juce;
namespace
{
String title (int l, const char* t) { return String (l == 0 ? "LAYER A  /  " : "LAYER B  /  ") + t; }
constexpr int kOutput = kNumOperators;
String nameOf (int column) { return column == kOutput ? String ("output") : "operator " + String (column + 1); }

struct Field { const char* title; float FmPatch::Operator::* member; };
const Field kFields[] { { "RATIO", &FmPatch::Operator::ratio }, { "FINE", &FmPatch::Operator::fine }, { "PHASE", &FmPatch::Operator::phase },
                        { "ATTACK", &FmPatch::Operator::attack }, { "DECAY", &FmPatch::Operator::decay }, { "SUSTAIN", &FmPatch::Operator::sustain },
                        { "RELEASE", &FmPatch::Operator::release }, { "VELOCITY", &FmPatch::Operator::velocity } };
constexpr int kNumFields = 8;

NumberField::Format formatFor (int field)
{
    const auto percent = [] (double v) { return String (roundToInt (v * 100.0)) + " %"; };
    const auto fromPercent = [] (const String& t) { return t.getDoubleValue() * 0.01; };
    const auto time = [] (double v) { return v < 1.0 ? (v < 0.1 ? String (v * 1000.0, 1) : String (roundToInt (v * 1000.0))) + " ms" : String (v, 2) + " s"; };
    const auto fromTime = [] (const String& t) { return t.getDoubleValue() * (t.containsIgnoreCase ("ms") ? 0.001 : 1.0); };
    switch (field)
    {
        case 0:  return { 0.01, 32.0, 1.0, 0.5, 0.01, false, [] (double v) { return String (v, 2); }, {} };
        case 1:  return { -100.0, 100.0, 0.0, 1.0, 0.1, false, [] (double v) { return String (v, 1) + " ct"; }, {} };
        case 2:  return { 0.0, 1.0, 0.0, 1.0 / 36.0, 1.0 / 360.0, false, [] (double v) { return String (roundToInt (v * 360.0)) + String::fromUTF8 ("\xc2\xb0"); }, [] (const String& t) { return t.getDoubleValue() / 360.0; } };
        case 3:  return { 0.001, 10.0, 0.001, 0.0, 0.0, true, time, fromTime };
        case 4:  return { 0.005, 20.0, 1.0, 0.0, 0.0, true, time, fromTime };
        case 6:  return { 0.005, 20.0, 0.3, 0.0, 0.0, true, time, fromTime };
        default: return { 0.0, 1.0, field == 5 ? 1.0 : 0.0, 0.01, 0.001, false, percent, fromPercent };
    }
}
}

//==============================================================================
void FmMatrixView::show (const FmPatch& p)
{
    if (dragging || patch == p) return;
    patch = p;
    repaint();
}

Rectangle<float> FmMatrixView::cell (int from, int to) const
{
    const float left = 46.0f, top = 26.0f, gap = to == kOutput ? 14.0f : 0.0f; // the output stands a little apart
    const float w = (static_cast<float> (getWidth()) - left - 14.0f) / 7.0f, h = (static_cast<float> (getHeight()) - top) / 6.0f;
    return Rectangle<float> (left + w * static_cast<float> (to) + gap, top + h * static_cast<float> (from), w, h).reduced (2.5f);
}
float& FmMatrixView::valueOf (int from, int to) { return to == kOutput ? patch.op[from].output : patch.amount[from][to]; }

void FmMatrixView::mouseDown (const MouseEvent& e)
{
    for (int from = 0; from < kNumOperators; ++from)
        for (int to = 0; to <= kOutput; ++to)
            if (cell (from, to).expanded (2.5f).contains (e.position))
            {
                row = from;
                column = to;
                startValue = valueOf (from, to);
                dragging = true;
                if (onStart) onStart();
                if (onSelect) onSelect();
                repaint();
                return;
            }
}
void FmMatrixView::mouseDrag (const MouseEvent& e)
{
    if (! dragging) return;
    const float speed = e.mods.isShiftDown() ? 0.0008f : 0.006f;
    valueOf (row, column) = jlimit (0.0f, 1.0f, startValue - static_cast<float> (e.getDistanceFromDragStartY()) * speed);
    if (onChange) onChange (patch);
    repaint();
}
void FmMatrixView::mouseUp (const MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    if (onEnd) onEnd();
}
void FmMatrixView::mouseDoubleClick (const MouseEvent&)
{
    if (onStart) onStart();
    auto& v = valueOf (row, column);
    v = v > 0.0f ? 0.0f : 0.5f;
    if (onChange) onChange (patch);
    if (onEnd) onEnd();
    repaint();
}

void FmMatrixView::paint (Graphics& g)
{
    const auto accent = findColour (accentId, true), bright = findColour (accentBrightId, true);
    g.setFont (font (15.0f, true));
    g.setColour (colours::dim);
    for (int k = 0; k < kNumOperators; ++k)
    {
        g.drawText (String (k + 1), cell (0, k).withY (0.0f).withHeight (24.0f), Justification::centred);
        g.drawText ("OP " + String (k + 1), Rectangle<float> (0.0f, cell (k, 0).getY(), 42.0f, cell (k, 0).getHeight()), Justification::centredLeft);
    }
    g.drawText ("OUT", cell (0, kOutput).withY (0.0f).withHeight (24.0f), Justification::centred);

    for (int from = 0; from < kNumOperators; ++from)
        for (int to = 0; to <= kOutput; ++to)
        {
            const auto r = cell (from, to);
            const float v = valueOf (from, to);
            g.setColour (from == to ? Colour (0xff171b1e) : colours::well);
            g.fillRoundedRectangle (r, 3.0f);
            if (v > 0.0f)
            {
                g.setColour ((to == kOutput ? bright : accent).withAlpha (0.75f));
                g.fillRect (r.reduced (1.5f).withTop (r.getBottom() - 1.5f - (r.getHeight() - 3.0f) * v));
            }
            const bool chosen = from == row && to == column;
            g.setColour (chosen ? bright : colours::panelEdge);
            g.drawRoundedRectangle (r, 3.0f, chosen ? 2.0f : 1.0f);
            if (v <= 0.0f && from != to) continue;
            g.setColour (v > 0.0f ? colours::text : colours::dim.withAlpha (0.5f));
            const auto kind = to == kOutput ? String() : from == to ? String ("FB") : FmPatch::linkNames()[static_cast<int> (patch.type[from][to])];
            g.setFont (font (14.0f, true));
            if (v <= 0.0f) { g.drawText (kind, r, Justification::centred); continue; }
            if (kind.isEmpty()) g.drawText (String (roundToInt (v * 100.0f)), r, Justification::centred);
            else
            {
                g.drawText (kind, r.withTrimmedBottom (r.getHeight() * 0.5f), Justification::centredBottom);
                g.drawText (String (roundToInt (v * 100.0f)), r.withTrimmedTop (r.getHeight() * 0.5f), Justification::centredTop);
            }
        }
}

//==============================================================================
FmPage::Controls::Controls (State& s, int l, int o)
{
    setInterceptsMouseClicks (false, true);
    for (int k = 0; k < kNumOperators; ++k) addAndMakeVisible (levels.add (new Fader (s, ids::osc (l, o, osc::fmLevel1 + k), "Level of operator " + String (k + 1))));
    const std::pair<int, const char*> items[] { { osc::fmDepth, "DEPTH" }, { osc::fmFeedback, "FEEDBACK" }, { osc::fmTime, "ENV TIME" }, { osc::fmSpread, "SPREAD" }, { osc::position, "TABLE POS." } };
    for (auto& [parameter, caption] : items) addAndMakeVisible (knobs.add (new Knob (s, ids::osc (l, o, parameter), caption)));
}

FmPage::FmPage (State& s, int l, EditorContext& c)
    : LayerView (s, l), context (c), matrixPanel (title (l, "CONNECTIONS")), operatorPanel (title (l, "OPERATORS")), wave (s, c, l, 0)
{
    showIn (*this, { &matrixPanel, &operatorPanel, &soundPanel });
    showIn (matrixPanel, { &matrix, &algorithm, &selection, &hint });
    showIn (soundPanel, { &wave, &tableTitle, &sampleTitle });

    for (int o = 0; o < kNumOscs; ++o)
    {
        oscButtons[o].setButtonText ("OSC " + String (o + 1));
        oscButtons[o].onClick = [this, o] { showOscillator (o); };
        matrixPanel.addAndMakeVisible (oscButtons[o]);
        addChildComponent (controls.add (new Controls (s, l, o)));
        soundPanel.addChildComponent (tables.add (new TableChoice (c, l, o)));
        soundPanel.addChildComponent (samples.add (new SampleButton (c, l, o)));
    }
    algorithm.setTextWhenNothingSelected ("Algorithms...");
    algorithm.setTitle ("Algorithms");
    algorithm.addItemList (FmPatch::algorithmNames(), 1);
    algorithm.onChange = [this]
    {
        const int id = algorithm.getSelectedId();
        if (id == 0) return;
        algorithm.setSelectedId (0, dontSendNotification); // an action rather than a setting
        once ([id] (FmPatch& p) { p.useAlgorithm (id - 1); });
    };
    for (int t = 0; t < 4; ++t)
    {
        types[t].setButtonText (FmPatch::linkNames()[t].toUpperCase());
        types[t].setTooltip (t == 0 ? "Phase modulation, the classic FM sound" : t == 1 ? "Frequency modulation" : t == 2 ? "Amplitude modulation" : "Ring modulation");
        types[t].onClick = [this, t] { once ([this, t] (FmPatch& p) { if (matrix.selectedTo() < kOutput) p.type[matrix.selectedFrom()][matrix.selectedTo()] = static_cast<float> (t); }); };
        matrixPanel.addAndMakeVisible (types[t]);
    }
    matrix.setTooltip ("Drag up or down, Shift for small steps, double-click to switch on or off");
    matrix.onStart = [this] { begin(); };
    matrix.onChange = [this] (const FmPatch& p) { live ([&p] (FmPatch& target) { target = p; }); };
    matrix.onEnd = [this] { finish(); };
    matrix.onSelect = [this] { revision = -1; refresh(); };

    for (int k = 0; k < kNumOperators; ++k)
    {
        auto* row = rows.add (new Row());
        row->number.setText (String (k + 1), dontSendNotification);
        row->number.setFont (font (18.0f, true));
        row->number.setJustificationType (Justification::centred);
        row->number.setColour (Label::textColourId, colours::dim);
        row->wave.addItemList (FmPatch::waveNames(), 1);
        row->wave.setTitle ("Wave of operator " + String (k + 1));
        row->wave.onChange = [this, k, row] { const int id = row->wave.getSelectedId(); if (id > 0) once ([k, id] (FmPatch& p) { p.op[k].wave = static_cast<float> (id - 1); }); };
        operatorPanel.addAndMakeVisible (row->number);
        operatorPanel.addAndMakeVisible (row->wave);
        for (int f = 0; f < kNumFields; ++f)
        {
            auto* field = row->fields.add (new NumberField (String (kFields[f].title).toLowerCase() + " of operator " + String (k + 1), formatFor (f)));
            const auto member = kFields[f].member;
            field->onStart = [this] { begin(); };
            field->onChange = [this, k, member] (double v) { live ([k, member, v] (FmPatch& p) { p.op[k].*member = static_cast<float> (v); }); };
            field->onEnd = [this] { finish(); };
            operatorPanel.addAndMakeVisible (field);
        }
    }
    const auto caption = [] (Label& t, const String& text)
    {
        t.setText (text, dontSendNotification);
        t.setFont (font (14.0f, true));
        t.setColour (Label::textColourId, colours::dim);
        t.setBorderSize ({ 0, 0, 0, 0 });
        t.setMinimumHorizontalScale (0.7f);
    };
    for (int i = 0; i < 11; ++i)
    {
        caption (headings[i], i == 0 ? String ("OP") : i == 1 ? String ("WAVE") : i < 10 ? String (kFields[i - 2].title) : String ("LEVEL"));
        headings[i].setJustificationType (Justification::centred);
        operatorPanel.addAndMakeVisible (headings[i]);
    }
    caption (tableTitle, "WAVETABLE FOR OPERATORS");
    caption (sampleTitle, "SAMPLE FOR OPERATORS");
    for (auto* t : { &selection, &hint })
    {
        t->setFont (font (15.0f));
        t->setColour (Label::textColourId, colours::dim);
        t->setBorderSize ({ 0, 0, 0, 0 });
        t->setMinimumHorizontalScale (0.75f);
    }
    showOscillator (0);
}

void FmPage::showOscillator (int o)
{
    oscillator = o;
    wave.setOscillator (o);
    for (int i = 0; i < kNumOscs; ++i)
    {
        oscButtons[i].setToggleState (i == o, dontSendNotification);
        controls[i]->setVisible (i == o);
        tables[i]->setVisible (i == o);
        samples[i]->setVisible (i == o);
    }
    revision = -1;
    refresh();
}

void FmPage::live (const std::function<void (FmPatch&)>& edit)
{
    auto p = context.patches.get (layer, oscillator);
    edit (p);
    context.patches.set (layer, oscillator, p);
    refresh();
}
void FmPage::once (const std::function<void (FmPatch&)>& edit)
{
    begin();
    live (edit);
    finish();
}

void FmPage::refresh()
{
    const bool active = currentChoice (state, ids::osc (layer, oscillator, osc::engine)) == static_cast<int> (EngineType::fmMatrix);
    hint.setText (active ? "Drag a cell up to connect: a row drives the columns." : "This oscillator uses another engine. Choose FM MATRIX for it on the OSC page.", dontSendNotification);
    if (revision == context.patches.getRevision()) return;
    revision = context.patches.getRevision();
    const auto p = context.patches.get (layer, oscillator);
    matrix.show (p);
    bool usesTable = false;
    for (int k = 0; k < kNumOperators; ++k)
    {
        const auto& o = p.op[k];
        rows[k]->wave.setSelectedId (static_cast<int> (o.wave) + 1, dontSendNotification);
        for (int f = 0; f < kNumFields; ++f) rows[k]->fields[f]->show (static_cast<double> (o.*kFields[f].member));
        usesTable = usesTable || static_cast<FmWave> (static_cast<int> (o.wave)) == FmWave::wavetable;
    }
    for (auto* c : controls) c->knobs[4]->setEnabled (usesTable);

    const int from = matrix.selectedFrom(), to = matrix.selectedTo();
    const bool typed = to < kOutput && to != from;
    selection.setText ("Operator " + String (from + 1) + (to == from ? String (": feedback") : " to " + nameOf (to)), dontSendNotification);
    for (int t = 0; t < 4; ++t)
    {
        types[t].setEnabled (typed);
        types[t].setToggleState (typed && static_cast<int> (p.type[from][to]) == t, dontSendNotification);
    }
}

void FmPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    auto left = r.removeFromLeft (560);
    r.removeFromLeft (gap);
    matrixPanel.setBounds (left);
    operatorPanel.setBounds (r.removeFromTop (392));
    r.removeFromTop (gap);
    soundPanel.setBounds (r);
    for (auto* c : controls) c->setBounds (getLocalBounds()); // lies over the panels; only its own controls take the mouse

    auto m = matrixPanel.content();
    auto top = m.removeFromTop (32);
    algorithm.setBounds (top.removeFromRight (190));
    for (auto& b : oscButtons) b.setBounds (top.removeFromLeft (92).withTrimmedRight (6));
    m.removeFromTop (8);
    hint.setBounds (m.removeFromTop (22));
    m.removeFromTop (6);
    auto bottom = m.removeFromBottom (34);
    selection.setBounds (bottom.removeFromLeft (200));
    for (auto& t : types) t.setBounds (bottom.removeFromLeft (bottom.getWidth() >= 324 ? 81 : 80).withTrimmedRight (6));
    m.removeFromBottom (10);
    matrix.setBounds (m);

    // Operators: number, wave, eight fields, level
    auto a = operatorPanel.content();
    const int widths[] { 28, 108, 66, 66, 56, 70, 70, 62, 70, 66 };
    const auto place = [&widths] (Rectangle<int> line, const std::function<void (int, Rectangle<int>)>& put)
    {
        for (int i = 0; i < 10; ++i) { put (i, line.removeFromLeft (widths[i])); line.removeFromLeft (5); }
        put (10, line);
    };
    place (a.removeFromTop (24), [this] (int i, Rectangle<int> b) { headings[i].setBounds (b); });
    const int height = a.getHeight() / kNumOperators;
    for (int k = 0; k < kNumOperators; ++k)
        place (a.removeFromTop (height), [this, k] (int i, Rectangle<int> b)
        {
            b = b.withSizeKeepingCentre (b.getWidth(), 32);
            if (i == 0)      rows[k]->number.setBounds (b);
            else if (i == 1) rows[k]->wave.setBounds (b);
            else if (i < 10) rows[k]->fields[i - 2]->setBounds (b);
            else for (auto* c : controls) c->levels[k]->setBounds (b.translated (operatorPanel.getX(), operatorPanel.getY()));
        });

    auto s = soundPanel.content();
    auto knobs = s.removeFromBottom (132).translated (soundPanel.getX(), soundPanel.getY());
    for (auto* c : controls) layoutRow (knobs, { c->knobs[0], c->knobs[1], c->knobs[2], c->knobs[3], c->knobs[4] });
    s.removeFromBottom (8);
    auto media = s.removeFromRight (250);
    s.removeFromRight (14);
    wave.setBounds (s);
    tableTitle.setBounds (media.removeFromTop (20));
    const auto tableArea = media.removeFromTop (30);
    media.removeFromTop (8);
    sampleTitle.setBounds (media.removeFromTop (20));
    const auto sampleArea = media.removeFromTop (30);
    for (int o = 0; o < kNumOscs; ++o) { tables[o]->setBounds (tableArea); samples[o]->setBounds (sampleArea); }
}
}
