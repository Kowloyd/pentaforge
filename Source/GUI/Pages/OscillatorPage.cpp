#include "OscillatorPage.h"

namespace penta
{
using namespace juce;
namespace
{
struct Item { int parameter; const char* caption; };
constexpr Item kKnobs[] { { osc::octave, "OCTAVE" }, { osc::semi, "SEMITONE" }, { osc::fine, "FINE" }, { osc::phase, "PHASE" },
                          { osc::sub, "SUB" }, { osc::noise, "NOISE" }, { osc::drift, "DRIFT" }, { osc::drive, "DRIVE" },
                          { osc::unison, "UNISON" }, { osc::detune, "DETUNE" }, { osc::spread, "SPREAD" },
                          { osc::level, "LEVEL" }, { osc::pan, "PAN" },
                          { osc::width, "WIDTH" }, { osc::position, "POSITION" }, { osc::spectrum, "SPECTRUM" }, { osc::warpAmount, "WARP" },
                          { osc::grPosition, "POSITION" }, { osc::grSize, "GRAIN SIZE" }, { osc::grDensity, "DENSITY" },
                          { osc::rsPosition, "POSITION" }, { osc::rsDecay, "DECAY" }, { osc::rsHardness, "HARDNESS" },
                          { osc::fmDepth, "DEPTH" }, { osc::fmFeedback, "FEEDBACK" }, { osc::fmTime, "ENV TIME" }, { osc::fmSpread, "SPREAD" } };
}

OscillatorPage::Strip::Strip (State& s, int l, int o, EditorContext& c)
    : Panel (String (l == 0 ? "LAYER A" : "LAYER B") + "  /  OSCILLATOR " + String (o + 1)),
      display (s, c, l, o), engine (s, ids::osc (l, o, osc::engine)), wave (s, ids::osc (l, o, osc::wave)),
      shaper (s, ids::osc (l, o, osc::shaper)), output (s, ids::osc (l, o, osc::output)), table (c, l, o), sample (c, l, o),
      warp (s, ids::osc (l, o, osc::warpMode), "Warp"), frames (s, ids::osc (l, o, osc::frameSteps), "Frames"),
      grainMode (s, ids::osc (l, o, osc::grMode), "Granular mode"), grainSync (s, ids::osc (l, o, osc::grSync), "Grain sync"),
      model (s, ids::osc (l, o, osc::rsModel), "Resonator model"), exciter (s, ids::osc (l, o, osc::rsExciter), "Exciter")
{
    for (const auto& k : kKnobs) addAndMakeVisible (knobs.add (new Knob (s, ids::osc (l, o, k.parameter), k.caption)));
    for (Component* x : std::initializer_list<Component*> { &display, &engine, &wave, &shaper, &output, &table, &edit, &warp, &frames, &shaperTitle, &outputTitle, &warpTitle, &framesTitle,
                                                                  &sample, &grainMode, &grainSync, &grainModeTitle, &grainSyncTitle,
                                                                  &model, &exciter, &openResonator, &modelTitle, &exciterTitle, &openFm })
        addAndMakeVisible (x);
    openFm.onClick = [&c, o] { if (c.editFm) c.editFm (o); };
    openResonator.onClick = [&c, o] { if (c.editResonator) c.editResonator (o); };
    edit.setTooltip ("Open this oscillator's table in the editor");
    edit.onClick = [&c, o] { if (c.editTable) c.editTable (o); };
    shaperTitle.setText ("SHAPER", dontSendNotification);
    outputTitle.setText ("OUTPUT", dontSendNotification);
    warpTitle.setText ("WARP TYPE", dontSendNotification);
    framesTitle.setText ("FRAMES", dontSendNotification);
    grainModeTitle.setText ("MODE", dontSendNotification);
    grainSyncTitle.setText ("GRAIN SYNC", dontSendNotification);
    modelTitle.setText ("MODEL", dontSendNotification);
    exciterTitle.setText ("EXCITER", dontSendNotification);
    for (auto* t : { &shaperTitle, &outputTitle, &warpTitle, &framesTitle, &grainModeTitle, &grainSyncTitle, &modelTitle, &exciterTitle })
    {
        t->setFont (font (15.0f, true));
        t->setColour (Label::textColourId, colours::dim);
        t->setBorderSize ({ 0, 0, 0, 0 });
    }
}

Knob& OscillatorPage::Strip::knob (int parameter)
{
    for (int i = 0; i < knobs.size(); ++i)
        if (kKnobs[i].parameter == parameter) return *knobs[i];
    jassertfalse;
    return *knobs[0];
}

void OscillatorPage::Strip::resized()
{
    constexpr int row = 100, gap = 6;
    auto r = content().withTrimmedTop (-4);
    engine.setBounds (r.removeFromTop (30));
    r.removeFromTop (gap);

    auto bottom = r.removeFromBottom (row);
    const int cell = bottom.getWidth() / 4;
    knob (osc::pan).setBounds (bottom.removeFromRight (cell));
    knob (osc::level).setBounds (bottom.removeFromRight (cell));
    bottom.removeFromRight (12);
    outputTitle.setBounds (bottom.removeFromTop (22));
    output.setBounds (bottom.removeFromTop (32));
    r.removeFromBottom (gap);
    auto shaping = r.removeFromBottom (32);
    shaperTitle.setBounds (shaping.removeFromLeft (70));
    shaper.setBounds (shaping);
    r.removeFromBottom (gap);

    const auto unisonRow = r.removeFromBottom (row), soundRow = r.removeFromBottom (row), pitchRow = r.removeFromBottom (row);
    layoutRow (pitchRow, { &knob (osc::octave), &knob (osc::semi), &knob (osc::fine), &knob (osc::phase) });
    layoutRow (soundRow, { &knob (osc::sub), &knob (osc::noise), &knob (osc::drift), &knob (osc::drive) });
    layoutRow (unisonRow, { &knob (osc::unison), &knob (osc::detune), &knob (osc::spread) });
    r.removeFromBottom (gap);

    // The rest belongs to the chosen engine.
    if (shown == EngineType::granular)
    {
        auto own = r.removeFromBottom (row);
        auto choices = own.removeFromRight (cell + 10).withTrimmedLeft (10);
        layoutRow (own, { &knob (osc::grPosition), &knob (osc::grSize), &knob (osc::grDensity) });
        grainModeTitle.setBounds (choices.removeFromTop (20));
        grainMode.setBounds (choices.removeFromTop (27));
        grainSyncTitle.setBounds (choices.removeFromTop (22));
        grainSync.setBounds (choices.removeFromTop (27));
        r.removeFromBottom (gap);
        sample.setBounds (r.removeFromBottom (30));
    }
    else if (shown == EngineType::fmMatrix)
    {
        layoutRow (r.removeFromBottom (row), { &knob (osc::fmDepth), &knob (osc::fmFeedback), &knob (osc::fmTime), &knob (osc::fmSpread) });
        r.removeFromBottom (gap);
        openFm.setBounds (r.removeFromBottom (30));
    }
    else if (shown == EngineType::resonator)
    {
        auto own = r.removeFromBottom (row);
        auto choices = own.removeFromRight (cell + 10).withTrimmedLeft (10);
        layoutRow (own, { &knob (osc::rsPosition), &knob (osc::rsDecay), &knob (osc::rsHardness) });
        modelTitle.setBounds (choices.removeFromTop (20));
        model.setBounds (choices.removeFromTop (27));
        exciterTitle.setBounds (choices.removeFromTop (22));
        exciter.setBounds (choices.removeFromTop (27));
        r.removeFromBottom (gap);
        openResonator.setBounds (r.removeFromBottom (30));
    }
    else if (shown == EngineType::wavetable)
    {
        auto own = r.removeFromBottom (row);
        auto choices = own.removeFromRight (cell + 10).withTrimmedLeft (10);
        layoutRow (own, { &knob (osc::position), &knob (osc::spectrum), &knob (osc::warpAmount) });
        warpTitle.setBounds (choices.removeFromTop (20));
        warp.setBounds (choices.removeFromTop (27));
        framesTitle.setBounds (choices.removeFromTop (22));
        frames.setBounds (choices.removeFromTop (27));
        r.removeFromBottom (gap);
        auto names = r.removeFromBottom (30);
        edit.setBounds (names.removeFromRight (80));
        names.removeFromRight (gap);
        table.setBounds (names);
    }
    else
    {
        auto own = r.removeFromBottom (row);
        knob (osc::width).setBounds (own.removeFromRight (cell));
        own.removeFromRight (gap);
        wave.setBounds (own.withSizeKeepingCentre (own.getWidth(), 34));
    }
    r.removeFromBottom (gap);
    display.setBounds (r);
}

void OscillatorPage::Strip::refresh (State& s, int l, int o)
{
    const auto now = [&] (int p) { return currentChoice (s, ids::osc (l, o, p)); };
    const auto type = static_cast<EngineType> (now (osc::engine));
    const auto showFor = [type] (EngineType owner, std::initializer_list<Component*> list) { for (auto* c : list) c->setVisible (type == owner); };
    showFor (EngineType::virtualAnalog, { &wave, &knob (osc::width) });
    showFor (EngineType::wavetable, { &knob (osc::position), &knob (osc::spectrum), &knob (osc::warpAmount), &table, &edit, &warp, &frames, &warpTitle, &framesTitle });
    showFor (EngineType::granular, { &knob (osc::grPosition), &knob (osc::grSize), &knob (osc::grDensity), &sample, &grainMode, &grainSync, &grainModeTitle, &grainSyncTitle });
    showFor (EngineType::resonator, { &knob (osc::rsPosition), &knob (osc::rsDecay), &knob (osc::rsHardness), &model, &exciter, &openResonator, &modelTitle, &exciterTitle });
    showFor (EngineType::fmMatrix, { &knob (osc::fmDepth), &knob (osc::fmFeedback), &knob (osc::fmTime), &knob (osc::fmSpread), &openFm });
    if (type != shown) { shown = type; resized(); }

    // The other engines have their own kinds of density and spread instead of these
    const bool cyclic = type == EngineType::virtualAnalog || type == EngineType::wavetable, clouds = now (osc::grMode) == 0;
    for (int p : { osc::unison, osc::drift }) knob (p).setEnabled (cyclic);
    knob (osc::phase).setEnabled (cyclic || type == EngineType::fmMatrix);
    knob (osc::grSize).setEnabled (clouds);
    knob (osc::grDensity).setEnabled (clouds && now (osc::grSync) == 0);
    grainSync.setEnabled (clouds);
    knob (osc::width).setEnabled (now (osc::wave) == static_cast<int> (Wave::pulse));
    knob (osc::warpAmount).setEnabled (now (osc::warpMode) != 0);
    knob (osc::detune).setEnabled (cyclic && now (osc::unison) > 1);
    knob (osc::spread).setEnabled (cyclic && now (osc::unison) > 1);
    knob (osc::drive).setEnabled (now (osc::shaper) != 0);
}

OscillatorPage::OscillatorPage (State& s, int l, EditorContext& c) : LayerView (s, l)
{
    for (int o = 0; o < kNumOscs; ++o) addAndMakeVisible (strips.add (new Strip (s, l, o, c)));
    refresh();
}

void OscillatorPage::refresh() { for (int o = 0; o < kNumOscs; ++o) strips[o]->refresh (state, layer, o); }

void OscillatorPage::resized()
{
    constexpr int gap = 12;
    const int w = (getWidth() - 2 * gap) / 3;
    for (int o = 0; o < kNumOscs; ++o) strips[o]->setBounds (o * (w + gap), 0, w, getHeight());
}
}
