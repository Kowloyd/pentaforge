#include "SequencerPage.h"

namespace penta
{
using namespace juce;
namespace { String title (int l, const char* t) { return String (l == 0 ? "LAYER A  /  " : "LAYER B  /  ") + t; } }

NamedChoice::NamedChoice (State& s, const String& id, const String& name, int w) : choice (s, id, name), width (w)
{
    title.setText (name, dontSendNotification);
    title.setFont (font (16.0f, true));
    title.setColour (Label::textColourId, colours::dim);
    title.setBorderSize ({ 0, 0, 0, 0 });
    title.setMinimumHorizontalScale (0.75f);
    addAndMakeVisible (title);
    addAndMakeVisible (choice);
}
void NamedChoice::resized()
{
    auto r = getLocalBounds();
    title.setBounds (r.removeFromLeft (width));
    choice.setBounds (r);
}
void NamedChoice::enablementChanged() { choice.setEnabled (isEnabled()); title.setAlpha (isEnabled() ? 1.0f : 0.45f); }

SequencerPage::SequencerPage (State& s, int l, EditorContext& c)
    : LayerView (s, l), context (c), seqPanel (title (l, "SEQUENCER")), arpPanel (title (l, "ARPEGGIATOR")), steps (s, c, l),
      mode (s, ids::seq (l, seq::mode)), start (s, ids::seq (l, seq::start)), seqRate (s, ids::seq (l, seq::rate), "RATE"), direction (s, ids::seq (l, seq::direction), "DIRECTION"),
      length (s, ids::seq (l, seq::length), "STEPS"), seqSwing (s, ids::seq (l, seq::swing), "SWING"), arpOn (s, ids::arp (l, arp::on), "ON"),
      arpMode (s, ids::arp (l, arp::mode), "MODE"), arpRate (s, ids::arp (l, arp::rate), "RATE"), arpVelocity (s, ids::arp (l, arp::velocity), "VELOCITY"), arpLength (s, ids::arp (l, arp::length), "LENGTH"),
      latch (s, ids::arp (l, arp::latch)), octaves (s, ids::arp (l, arp::octaves), "OCTAVES"), gate (s, ids::arp (l, arp::gate), "GATE"), arpSwing (s, ids::arp (l, arp::swing), "SWING"),
      clockSource (s, ids::clock (l, clk::source)), tempo (s, ids::clock (l, clk::tempo), "TEMPO")
{
    showIn (*this, { &seqPanel, &arpPanel, &clockPanel });
    showIn (seqPanel, { &steps, &mode, &start, &record, &randomise, &clear, &load, &save, &seqRate, &direction, &length, &seqSwing, &hint });
    showIn (arpPanel, { &arpOn, &arpMode, &arpRate, &arpVelocity, &arpLength, &latch, &octaves, &gate, &arpSwing });
    showIn (clockPanel, { &clockSource, &tempo });
    steps.setTooltip ("Drag over the numbers to switch steps, and over the bars to draw values. Right-click restores the standard value.");
    for (int f = 1; f < kNumSeqFields; ++f)
    {
        fields[f].setButtonText (seqField (f).name);
        fields[f].onClick = [this, f] { showField (f); };
        seqPanel.addAndMakeVisible (fields[f]);
    }
    hint.setFont (font (15.0f));
    hint.setColour (Label::textColourId, colours::dim);
    hint.setBorderSize ({ 0, 0, 0, 0 });
    hint.setMinimumHorizontalScale (0.75f);

    record.onClick = [this] { setRecording (! recording); };
    randomise.onClick = [this] { edit ([] (SeqPattern& p) { p.randomise (Random::getSystemRandom(), 0.5f, 0.3f); }, "Random pattern"); };
    clear.onClick = [this] { edit ([] (SeqPattern& p) { p = SeqPattern::empty(); }, "Clear pattern"); };
    load.onClick = [this] { openFile(); };
    save.onClick = [this] { saveFile(); };
    showField (1);
}

SequencerPage::~SequencerPage() { if (recording) setRecording (false); }

void SequencerPage::edit (const std::function<void (SeqPattern&)>& change, const String& name)
{
    const auto old = context.sequences.get (layer);
    auto p = old;
    change (p);
    p.repair();
    context.undo.changeShared (context.sequences, layer, old, p, name); // performing it also puts it in place
}

void SequencerPage::showField (int f)
{
    steps.setField (f);
    for (int i = 1; i < kNumSeqFields; ++i) fields[i].setToggleState (i == f, dontSendNotification);
}

void SequencerPage::setRecording (bool on)
{
    PlayedNotes::Event old;
    while (context.audio.played.pop (old)) {} // nothing from before
    recording = on;
    context.audio.played.recording = on;
    steps.cursor = on ? 0 : -1;
    record.setToggleState (on, dontSendNotification);
}

void SequencerPage::takeRecordedNotes()
{
    PlayedNotes::Event e;
    const int count = currentChoice (state, ids::seq (layer, seq::length));
    while (context.audio.played.pop (e))
    {
        if (e.layer != layer) continue;
        const bool running = e.step >= 0 && currentChoice (state, ids::seq (layer, seq::mode)) != 0;
        const int target = running ? e.step : jlimit (0, kNumSteps - 1, steps.cursor); // while it runs into the step that sounds, else one after another
        edit ([&] (SeqPattern& p)
        {
            p.step[target].on = 1.0f;
            p.step[target].note = static_cast<float> (e.key - 60);
            p.step[target].velocity = e.velocity;
        }, "Recorded note");
        if (! running) steps.cursor = (target + 1) % jmax (1, count);
    }
}

void SequencerPage::say (const String& text, bool isProblem)
{
    message = text;
    messageUntil = Time::getMillisecondCounter() + 6000;
    hint.setColour (Label::textColourId, isProblem ? colours::warn : colours::dim);
    refresh();
}

void SequencerPage::openFile()
{
    SeqPattern::folder().createDirectory();
    dialog = std::make_unique<FileChooser> ("Open a pattern", SeqPattern::folder(), String ("*") + SeqPattern::kExtension);
    dialog->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<SequencerPage> (this)] (const FileChooser& c)
    {
        if (safe == nullptr || c.getResult() == File()) return;
        SeqPattern p;
        const auto problem = SeqPattern::readFrom (c.getResult(), p);
        if (problem.isEmpty()) safe->edit ([&p] (SeqPattern& target) { target = p; }, "Load pattern");
        safe->say (problem.isEmpty() ? "Loaded " + c.getResult().getFileNameWithoutExtension() : problem, problem.isNotEmpty());
    });
}

void SequencerPage::saveFile()
{
    SeqPattern::folder().createDirectory();
    dialog = std::make_unique<FileChooser> ("Save this pattern", SeqPattern::folder().getChildFile (String ("Pattern") + SeqPattern::kExtension), String ("*") + SeqPattern::kExtension);
    dialog->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [safe = SafePointer<SequencerPage> (this)] (const FileChooser& c)
    {
        if (safe == nullptr || c.getResult() == File()) return;
        const auto file = c.getResult().withFileExtension (SeqPattern::kExtension);
        const auto problem = safe->context.sequences.get (safe->layer).writeTo (file);
        safe->say (problem.isEmpty() ? "Saved " + file.getFileNameWithoutExtension() : problem, problem.isNotEmpty());
    });
}

void SequencerPage::refresh()
{
    if (recording) takeRecordedNotes();
    const auto seqMode = static_cast<SeqMode> (currentChoice (state, ids::seq (layer, seq::mode)));
    const bool on = seqMode != SeqMode::off, notes = seqMode == SeqMode::notes, song = currentChoice (state, ids::seq (layer, seq::start)) == 1;
    const bool arpeggio = currentChoice (state, ids::arp (layer, arp::on)) == 1, internal = currentChoice (state, ids::clock (layer, clk::source)) == 1;
    for (Component* c : std::initializer_list<Component*> { &start, &seqRate, &direction, &length, &seqSwing }) c->setEnabled (on);
    arpOn.setEnabled (! notes);
    for (Component* c : std::initializer_list<Component*> { &arpMode, &arpRate, &arpVelocity, &arpLength, &octaves, &gate, &arpSwing }) c->setEnabled (arpeggio && ! notes);
    latch.setEnabled (arpeggio || notes);
    tempo.setEnabled (internal);

    if (Time::getMillisecondCounter() < messageUntil) { hint.setText (message, dontSendNotification); return; }
    hint.setColour (Label::textColourId, colours::dim);
    hint.setText (recording ? "Play notes: each one fills the marked step, or the step that sounds while the sequencer runs."
                  : ! on    ? "Lanes: only the automation runs, as sources in the MATRIX. Notes: the steps play as well, moved by the key you hold."
                  : song && internal ? "Song needs the host's clock. Choose HOST, or start with the keys."
                  : song    ? "Runs while the song plays, in step with its bars."
                  : notes   ? "Hold a key to run. C4 plays the notes as written; the arpeggiator rests." : "Hold a key to run. Choose Sequencer 1 to 4 as a source in the MATRIX.", dontSendNotification);
}

void SequencerPage::resized()
{
    constexpr int gap = 12;
    auto r = getLocalBounds();
    seqPanel.setBounds (r.removeFromTop (494));
    r.removeFromTop (gap);
    clockPanel.setBounds (r.removeFromRight (300));
    r.removeFromRight (gap);
    arpPanel.setBounds (r);

    auto s = seqPanel.content();
    auto top = s.removeFromTop (34);
    mode.setBounds (top.removeFromLeft (270));
    top.removeFromLeft (14);
    start.setBounds (top.removeFromLeft (180));
    for (auto* b : { &save, &load, &clear, &randomise, &record }) b->setBounds (top.removeFromRight (96).withTrimmedLeft (6));
    top.removeFromLeft (14);
    hint.setBounds (top);
    s.removeFromTop (12);
    auto side = s.removeFromRight (250);
    s.removeFromRight (18);
    seqRate.setBounds (side.removeFromTop (34));
    side.removeFromTop (8);
    direction.setBounds (side.removeFromTop (34));
    layoutRow (side.withSizeKeepingCentre (side.getWidth(), 150), { &length, &seqSwing });
    auto tabs = s.removeFromTop (30);
    for (int f = 1; f < kNumSeqFields; ++f)
    {
        const int x0 = tabs.getWidth() * (f - 1) / (kNumSeqFields - 1), x1 = tabs.getWidth() * f / (kNumSeqFields - 1);
        fields[f].setBounds (tabs.getX() + x0, tabs.getY(), x1 - x0 - 4, tabs.getHeight());
    }
    s.removeFromTop (12);
    steps.setBounds (s);

    auto a = arpPanel.content();
    auto left = a.removeFromLeft (300);
    auto line = left.removeFromTop (34);
    arpOn.setBounds (line.removeFromLeft (80));
    line.removeFromLeft (16);
    latch.setBounds (line);
    left.removeFromTop (10);
    arpMode.setBounds (left.removeFromTop (34));
    left.removeFromTop (10);
    arpRate.setBounds (left.removeFromTop (34));
    a.removeFromLeft (24);
    auto middle = a.removeFromLeft (290);
    middle.removeFromTop (44);
    arpLength.setBounds (middle.removeFromTop (34));
    middle.removeFromTop (10);
    arpVelocity.setBounds (middle.removeFromTop (34));
    a.removeFromLeft (24);
    layoutRow (a.withSizeKeepingCentre (a.getWidth(), jmin (150, a.getHeight())), { &octaves, &gate, &arpSwing });

    auto c = clockPanel.content();
    clockSource.setBounds (c.removeFromTop (34));
    tempo.setBounds (c.withSizeKeepingCentre (130, jmin (140, c.getHeight())));
}
}
