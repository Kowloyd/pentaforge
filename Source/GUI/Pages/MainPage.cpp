#include "MainPage.h"

namespace penta
{
using namespace juce;
namespace { String title (int layer, const char* text) { return String (layer == 0 ? "LAYER A  /  " : "LAYER B  /  ") + text; } }

RoutingPanel::Card::Card (State& s, int l, int o, EditorContext& c)
    : display (s, c, l, o), engine (s, ids::osc (l, o, osc::engine), "Engine"), wave (s, ids::osc (l, o, osc::wave), "Wave"), output (s, ids::osc (l, o, osc::output), "Output"), table (c, l, o), sample (c, l, o), resonator (s, ids::osc (l, o, osc::rsModel), "Resonator model"),
      level (s, ids::osc (l, o, osc::level), "LEVEL")
{
    fm.onClick = [&c, o] { if (c.editFm) c.editFm (o); };
}

RoutingPanel::Connection::Connection (State& s, int l, int k)
    : mode (s, ids::link (l, k, false), "Connection " + String (kLinks[k].from + 1) + " to " + String (kLinks[k].to + 1)), modeID (ids::link (l, k, false))
{
}

RoutingPanel::RoutingPanel (State& s, int l, EditorContext& context)
    : Panel (title (l, "OSCILLATORS AND ROUTING")), state (s),
      amount12 (s, ids::link (l, 0, true), "1 > 2"), amount23 (s, ids::link (l, 1, true), "2 > 3"), amount13 (s, ids::link (l, 2, true), "Amount 1 to 3")
{
    for (int o = 0; o < kNumOscs; ++o)
    {
        auto* c = cards.add (new Card (s, l, o, context));
        for (Component* x : std::initializer_list<Component*> { &c->display, &c->engine, &c->table, &c->sample, &c->resonator, &c->fm, &c->wave, &c->output, &c->level }) addAndMakeVisible (x);
    }
    for (int k = 0; k < kNumLinks; ++k) addAndMakeVisible (links.add (new Connection (s, l, k))->mode);
    for (Component* x : std::initializer_list<Component*> { &amount12, &amount23, &amount13 }) addAndMakeVisible (x);
}

void RoutingPanel::refresh()
{
    for (auto* c : cards)
    {
        const auto engine = static_cast<EngineType> (currentChoice (state, c->engine.getComponentID()));
        c->table.setVisible (engine == EngineType::wavetable);
        c->sample.setVisible (engine == EngineType::granular);
        c->resonator.setVisible (engine == EngineType::resonator);
        c->fm.setVisible (engine == EngineType::fmMatrix);
        c->wave.setVisible (engine == EngineType::virtualAnalog);
    }
    Component* amounts[] { &amount12, &amount23, &amount13 };
    for (int k = 0; k < kNumLinks; ++k)
    {
        const int mode = currentChoice (state, links[k]->modeID);
        amounts[k]->setEnabled (mode != 0 && mode != static_cast<int> (LinkMode::sync)); // sync is on or off
        if (mode != links[k]->shown) { links[k]->shown = mode; repaint(); }
    }
}

void RoutingPanel::resized()
{
    auto r = content();
    auto bottom = r.removeFromBottom (46);
    r.removeFromBottom (6);
    constexpr int cardWidth = 196;
    const int gap = (r.getWidth() - 3 * cardWidth) / 2;
    for (int o = 0; o < kNumOscs; ++o)
    {
        auto& c = *cards[o];
        c.area = { r.getX() + o * (cardWidth + gap), r.getY(), cardWidth, r.getHeight() };
        auto a = c.area.reduced (10, 8);
        c.engine.setBounds (a.removeFromTop (24).withTrimmedLeft (52));
        a.removeFromTop (4);
        c.display.setBounds (a.removeFromTop (56));
        a.removeFromTop (6);
        c.wave.setBounds (a.removeFromTop (28));
        c.table.setBounds (c.wave.getBounds());
        c.sample.setBounds (c.wave.getBounds());
        c.resonator.setBounds (c.wave.getBounds());
        c.fm.setBounds (c.wave.getBounds());
        a.removeFromTop (6);
        auto side = a.removeFromLeft (84);
        c.level.setBounds (a.expanded (4, 0));
        c.output.setBounds (side.withSizeKeepingCentre (84, 28));
    }
    Knob* knobs[] { &amount12, &amount23 };
    for (int k = 0; k < 2; ++k)
    {
        Rectangle<int> a (cards[k]->area.getRight(), r.getY() + 44, gap, 160);
        links[k]->mode.setBounds (a.removeFromTop (28).reduced (12, 0));
        a.removeFromTop (8);
        knobs[k]->setBounds (a.reduced (6, 0));
    }
    auto mid = bottom.withTrimmedTop (14).withSizeKeepingCentre (400, 30);
    links[2]->mode.setBounds (mid.removeFromLeft (110));
    mid.removeFromLeft (14);
    amount13.setBounds (mid);
}

void RoutingPanel::paint (Graphics& g)
{
    Panel::paint (g);
    const auto accent = findColour (accentBrightId, true);
    for (int o = 0; o < kNumOscs; ++o)
    {
        const auto a = cards[o]->area.toFloat();
        g.setColour (Colour (0xff25292d));
        g.fillRoundedRectangle (a, 4.0f);
        g.setColour (colours::panelEdge);
        g.drawRoundedRectangle (a, 4.0f, 1.0f);
        g.setColour (colours::text);
        g.setFont (font (16.0f, true));
        g.drawText ("OSC " + String (o + 1), cards[o]->area.reduced (12, 8).removeFromTop (20), Justification::centredLeft);
    }
    const auto arrow = [&] (Path line, Point<float> tip, Point<float> back, int mode)
    {
        const bool on = mode != 0;
        g.setColour (on ? accent : colours::track);
        g.strokePath (line, PathStrokeType (on ? 2.5f : 1.5f));
        Path head;
        head.addArrow ({ back, tip }, 0.0f, 11.0f, 11.0f);
        g.fillPath (head);
        if (mode == static_cast<int> (LinkMode::cross)) // works both ways
        {
            const auto start = line.getPointAlongPath (0.0f), next = line.getPointAlongPath (11.0f);
            Path tail;
            tail.addArrow ({ next, start }, 0.0f, 11.0f, 11.0f);
            g.fillPath (tail);
        }
    };
    for (int k = 0; k < 2; ++k)
    {
        const auto y = static_cast<float> (cards[k]->area.getY() + 26);
        const auto x0 = static_cast<float> (cards[k]->area.getRight()) + 2.0f, x1 = static_cast<float> (cards[k + 1]->area.getX()) - 2.0f;
        Path p; p.startNewSubPath (x0, y); p.lineTo (x1 - 9.0f, y);
        arrow (p, { x1, y }, { x1 - 12.0f, y }, links[k]->shown);
    }
    const auto from = cards[0]->area.toFloat(), to = cards[2]->area.toFloat();
    const float y0 = from.getBottom() + 2.0f, y = static_cast<float> (links[2]->mode.getBounds().getCentreY());
    Path a, b;
    a.startNewSubPath (from.getCentreX(), y0); a.lineTo (from.getCentreX(), y); a.lineTo (static_cast<float> (links[2]->mode.getX()) - 8.0f, y);
    const bool on = links[2]->shown != 0;
    g.setColour (on ? accent : colours::track);
    g.strokePath (a, PathStrokeType (on ? 2.5f : 1.5f));
    b.startNewSubPath (static_cast<float> (amount13.getRight()) + 8.0f, y); b.lineTo (to.getCentreX(), y); b.lineTo (to.getCentreX(), y0 + 9.0f);
    arrow (b, { to.getCentreX(), y0 }, { to.getCentreX(), y0 + 12.0f }, links[2]->shown == static_cast<int> (LinkMode::cross) ? 1 : links[2]->shown);
    if (links[2]->shown == static_cast<int> (LinkMode::cross))
    {
        Path tail;
        tail.addArrow ({ { from.getCentreX(), y0 + 12.0f }, { from.getCentreX(), y0 } }, 0.0f, 11.0f, 11.0f);
        g.fillPath (tail);
    }
}

MainPage::MainPage (State& s, int l, EditorContext& context)
    : LayerView (s, l), routing (s, l, context), filter (title (l, "FILTER 1")), env (title (l, "AMP ENVELOPE")),
      response (s, l), curve (s, l, EnvelopeDisplay::Which::amp), scope (context.audio), mode (s, ids::filter (l, flt::mode)),
      cutoff (s, ids::filter (l, flt::cutoff), "CUTOFF"), resonance (s, ids::filter (l, flt::resonance), "RESONANCE"), keyTrack (s, ids::filter (l, flt::keyTrack), "KEY TRACK"),
      attack (s, ids::ampEnv (l, env::attack), "ATTACK"), decay (s, ids::ampEnv (l, env::decay), "DECAY"), sustain (s, ids::ampEnv (l, env::sustain), "SUSTAIN"),
      release (s, ids::ampEnv (l, env::release), "RELEASE"), velocity (s, ids::velocity (l), "VELOCITY"), volume (s, ids::global (global::volume), "VOLUME")
{
    showIn (*this, { &routing, &filter, &env, &out });
    showIn (filter, { &response, &mode, &cutoff, &resonance, &keyTrack });
    showIn (env, { &curve, &attack, &decay, &sustain, &release, &velocity });
    showIn (out, { &scope, &volume });
    refresh();
}

void MainPage::resized()
{
    constexpr int gap = 12, knobs = 132;
    auto r = getLocalBounds();
    auto top = r.removeFromTop (398);
    r.removeFromTop (gap);
    routing.setBounds (top.removeFromLeft (860));
    top.removeFromLeft (gap);
    filter.setBounds (top);
    env.setBounds (r.removeFromLeft (860));
    r.removeFromLeft (gap);
    out.setBounds (r);

    auto f = filter.content();
    layoutRow (f.removeFromBottom (knobs), { &cutoff, &resonance, &keyTrack });
    f.removeFromBottom (10);
    mode.setBounds (f.removeFromBottom (40));
    f.removeFromBottom (10);
    response.setBounds (f);

    auto e = env.content();
    layoutRow (e.removeFromBottom (knobs), { &attack, &decay, &sustain, &release, &velocity });
    e.removeFromBottom (10);
    curve.setBounds (e);

    auto o = out.content();
    volume.setBounds (o.removeFromRight (150).withSizeKeepingCentre (150, 170));
    o.removeFromRight (10);
    scope.setBounds (o);
}
}
