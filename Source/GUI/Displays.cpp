#include "Displays.h"
#include "../Core/Constants.h"
#include "../Engines/VirtualAnalog/VirtualAnalogEngine.h"
#include "../Engines/FmMatrix/FmMatrixEngine.h"
#include "../Engines/Resonator/ModalModel.h"
#include "../Engines/Wavetable/WavetableEngine.h"
#include "../Envelopes/Envelope.h"
#include "../Filters/StateVariableFilter.h"
#include "../Modulation/Lfo.h"

#include <cstring>

namespace penta
{
using namespace juce;

namespace
{
void drawWell (Graphics& g, Rectangle<float> r)
{
    g.setColour (colours::well);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
}

template <typename Fn> void drawCurve (Graphics& g, const Component& owner, Rectangle<float> r, bool filled, Fn&& yAt) // yAt(0..1) -> pixel y
{
    Path p;
    const int steps = jmax (2, roundToInt (r.getWidth()));
    for (int i = 0; i <= steps; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (steps);
        const Point<float> pt (r.getX() + t * r.getWidth(), jlimit (r.getY(), r.getBottom(), yAt (t)));
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    if (filled)
    {
        Path area (p);
        area.lineTo (r.getBottomRight());
        area.lineTo (r.getBottomLeft());
        area.closeSubPath();
        g.setColour (owner.findColour (accentId, true).withAlpha (0.18f));
        g.fillPath (area);
    }
    g.setColour (owner.findColour (accentBrightId, true));
    g.strokePath (p, PathStrokeType (2.2f, PathStrokeType::curved));
}
}

void drawSampleOutline (Graphics& g, Rectangle<float> r, const SampleAudio& audio, int first, int end, Colour colour)
{
    if (audio.missing() || end <= first) return;
    const double span = static_cast<double> (end - first);
    size_t level = 0; // half-rate copies are enough when many frames share a pixel
    while (level + 1 < audio.levels.size() && span / static_cast<double> (1 << (level + 1)) > 8.0 * r.getWidth()) ++level;
    const auto& data = audio.levels[level].channel[0];
    const int columns = jmax (1, roundToInt (r.getWidth()));
    for (int x = 0; x < columns; ++x)
    {
        const double a = (first + span * x / columns) / static_cast<double> (1 << level), b = (first + span * (x + 1) / columns) / static_cast<double> (1 << level);
        const auto i0 = static_cast<size_t> (jmax (0.0, a));
        const auto i1 = jmin (data.size(), jmax (i0 + 1, static_cast<size_t> (jmax (0.0, b))));
        float low = 0.0f, high = 0.0f;
        for (size_t i = i0; i < i1; ++i) { low = jmin (low, data[i]); high = jmax (high, data[i]); }
        const float px = r.getX() + static_cast<float> (x);
        const float y0 = r.getCentreY() - jlimit (0.0f, 1.0f, high) * 0.48f * r.getHeight(), y1 = r.getCentreY() - jlimit (-1.0f, 0.0f, low) * 0.48f * r.getHeight() + 1.0f;
        g.setColour (colour);
        g.drawVerticalLine (roundToInt (px), y0, y1);
    }
}

void drawModes (Graphics& g, Rectangle<float> r, const float* p, Colour weak, Colour strong, bool labels)
{
    ModalModel m;
    m.calculate ({ static_cast<ResonatorModel> (roundToInt (p[osc::rsModel])), p[osc::rsPosition], p[osc::rsDecay], p[osc::rsDamping],
                   p[osc::rsMaterial], p[osc::rsInharmonicity], p[osc::rsDensity] }, 1.0e6f);
    if (labels) r.removeFromBottom (18.0f);
    const auto xFor = [r] (float ratio) { return r.getX() + r.getWidth() * jlimit (0.0f, 1.0f, std::log2 (ratio * 2.0f) / 7.3f); }; // an octave below to six above
    if (labels)
    {
        g.setFont (font (14.0f));
        for (int octave = 0; octave <= 6; ++octave)
        {
            const float x = xFor (static_cast<float> (1 << octave));
            g.setColour (colours::track);
            g.drawVerticalLine (roundToInt (x), r.getY(), r.getBottom());
            g.setColour (colours::dim);
            g.drawText (octave == 0 ? String ("note") : "+" + String (octave) + " oct", Rectangle<float> (x - 30.0f, r.getBottom() + 2.0f, 60.0f, 16.0f), Justification::centred);
        }
    }
    for (int k = 0; k < m.count; ++k)
    {
        const auto i = static_cast<size_t> (k);
        const float height = jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (std::abs (m.weight[i]), -60.0f) / 48.0f);
        const float ring = jlimit (0.0f, 1.0f, 1.0f + std::log10 (m.seconds[i] / jmax (0.01f, p[osc::rsDecay])) / 1.5f);
        const float x = xFor (m.ratio[i]), top = r.getBottom() - height * r.getHeight();
        g.setColour (weak.interpolatedWith (strong, ring).withMultipliedAlpha (0.35f + 0.65f * ring));
        g.fillRect (x - 1.5f, top, 3.0f, r.getBottom() - top);
    }
}

void ModesDisplay::draw (Graphics& g, Rectangle<float> r, const LayerValues& v)
{
    drawModes (g, r, v.osc[index], findColour (accentId, true), findColour (accentBrightId, true), true);
}

ParameterDisplay::ParameterDisplay (State& s, int l) : layer (l), parameters (s)
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (30);
}

void ParameterDisplay::timerCallback()
{
    if (! isShowing()) return;
    parameters.read (now);
    const int revision = extraRevision();
    if (std::memcmp (&now, &last, sizeof (now)) == 0 && revision == lastRevision) return; // plain floats without padding
    last = now;
    lastRevision = revision;
    repaint();
}

void ParameterDisplay::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    drawWell (g, r);
    parameters.read (last);
    draw (g, r.reduced (12.0f, 10.0f), last.layers[layer]);
}

void WaveformDisplay::draw (Graphics& g, Rectangle<float> r, const LayerValues& v)
{
    g.setColour (colours::track);
    g.drawHorizontalLine (roundToInt (r.getCentreY()), r.getX(), r.getRight());
    const auto& basic = BandlimitedTables::get();
    const auto& p = v.osc[index];
    const auto wave = static_cast<Wave> (roundToInt (p[osc::wave]));
    const auto shaper = static_cast<Shaper> (roundToInt (p[osc::shaper]));
    if (roundToInt (p[osc::engine]) == static_cast<int> (EngineType::fmMatrix))
    {
        OscillatorFrame::Fm settings;
        settings.depth = p[osc::fmDepth];
        settings.feedback = p[osc::fmFeedback];
        for (int k = 0; k < kNumOperators; ++k) settings.level[k] = p[osc::fmLevel1 + k];
        std::vector<float> cycles (1024);
        const auto bank = tables.getBank (layer, index);
        const auto map = samples.get (layer, index);
        FmMatrixEngine::preview (patches.get (layer, index), settings, p[osc::position], bank.get(), map.get(), cycles.data(), static_cast<int> (cycles.size()));
        float top = 1.0f;
        for (float x : cycles) top = jmax (top, std::abs (x));
        drawCurve (g, *this, r, false, [&] (float t) { return r.getCentreY() - cycles[jmin (cycles.size() - 1, static_cast<size_t> (t * 1024.0f))] / top * 0.45f * r.getHeight(); });
        return;
    }
    if (roundToInt (p[osc::engine]) == static_cast<int> (EngineType::resonator))
    {
        drawModes (g, r, p, findColour (accentId, true), findColour (accentBrightId, true), false);
        return;
    }
    if (roundToInt (p[osc::engine]) == static_cast<int> (EngineType::granular))
    {
        const auto map = samples.get (layer, index);
        if (map == nullptr || map->zones.front().audio->missing())
        {
            g.setColour (colours::dim);
            g.setFont (font (15.0f));
            g.drawText (map == nullptr ? "No sample yet" : "Sample missing", r, Justification::centred);
            return;
        }
        const auto& zone = map->zones.front();
        drawSampleOutline (g, r, *zone.audio, zone.start, zone.end, findColour (accentBrightId, true));
        const float x = r.getX() + r.getWidth() * p[osc::grPosition];
        g.setColour (colours::text);
        g.fillRect (x - 1.0f, r.getY(), 2.0f, r.getHeight());
        return;
    }
    const bool table = roundToInt (p[osc::engine]) == static_cast<int> (EngineType::wavetable);
    const auto bank = tables.getBank (layer, index);
    WavetableEngine::Reader reader { bank.get(), 0, p[osc::frameSteps] > 0.5f, static_cast<Warp> (roundToInt (p[osc::warpMode])) };
    float levelMix = 0.0f;
    WavetableEngine::limitSpectrum (p[osc::spectrum], 4, reader.level, levelMix);
    drawCurve (g, *this, r, false, [&] (float t)
    {
        double phase = t * 1.9999 + p[osc::phase]; // two cycles
        const double half = 0.5 * phase - std::floor (0.5 * phase);
        phase -= std::floor (phase);
        const auto fixed = toPhase (phase);
        float y = (table ? reader.read (fixed, p[osc::position], levelMix, p[osc::warpAmount]) : VirtualAnalogEngine::shape (basic, wave, 8, fixed, p[osc::width])) + p[osc::sub] * BandlimitedTables::read (basic.sine(), half);
        y = OscillatorColour::drive (shaper, y, p[osc::drive]);
        return r.getCentreY() - y * (shaper == Shaper::off ? 0.40f / (1.0f + p[osc::sub]) : 0.40f) * r.getHeight();
    });
}

void FilterDisplay::draw (Graphics& g, Rectangle<float> r, const LayerValues& v)
{
    constexpr double rate = 96000.0;
    constexpr float top = 24.0f, bottom = -48.0f;
    const auto yFor = [&] (float db) { return jmap (db, top, bottom, r.getY(), r.getBottom()); };

    g.setFont (font (14.0f));
    for (float hz : { 100.0f, 1000.0f, 10000.0f })
    {
        const float x = r.getX() + r.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f);
        g.setColour (colours::track);
        g.drawVerticalLine (roundToInt (x), r.getY(), r.getBottom());
        g.setColour (colours::dim);
        g.drawText (hz < 1000.0f ? "100 Hz" : hz < 10000.0f ? "1 kHz" : "10 kHz",
                    Rectangle<float> (x + 5.0f, r.getY(), 60.0f, 16.0f), Justification::left);
    }
    g.setColour (colours::track);
    g.drawHorizontalLine (roundToInt (yFor (0.0f)), r.getX(), r.getRight());

    const auto mode = static_cast<FilterMode> (roundToInt (v.filter[flt::mode]));
    const auto c = StateVariableFilter::design (v.filter[flt::cutoff], v.filter[flt::resonance], mode, rate);
    drawCurve (g, *this, r, true, [&] (float t)
    {
        const float hz = 20.0f * std::pow (1000.0f, t);
        return yFor (Decibels::gainToDecibels (StateVariableFilter::magnitude (c, mode, hz, rate), -90.0f));
    });
}

void EnvelopeDisplay::draw (Graphics& g, Rectangle<float> r, const LayerValues& v)
{
    const auto* p = which == Which::amp ? v.ampEnv : v.modEnv;
    // Each stage gets a width that grows with its time on a log scale; the hold part is fixed.
    const auto width = [] (float s) { return 0.35f + std::log10 (1.0f + s * 50.0f); };
    const float wa = width (p[env::attack]), wd = width (p[env::decay]), wh = 0.6f, wr = width (p[env::release]);
    const float total = wa + wd + wh + wr;
    constexpr double rate = 1000.0; // samples per stage: each stage is run normalised to its own length

    Envelope stage;
    stage.prepare (rate);
    stage.update ({ 1.0f, 1.0f, p[env::sustain], 1.0f });
    stage.noteOn();
    std::vector<Point<float>> pts;
    float x = 0.0f;
    const auto run = [&] (float stageWidth)
    {
        for (int i = 0; i < static_cast<int> (rate); ++i)
        {
            pts.push_back ({ x + stageWidth * static_cast<float> (i) / static_cast<float> (rate), stage.getLevel() });
            stage.next();
        }
        x += stageWidth;
    };
    run (wa); run (wd); run (wh);
    stage.noteOff();
    run (wr);

    const float sx = r.getX() + r.getWidth() * (wa + wd + wh) / total;
    g.setColour (colours::track);
    g.drawVerticalLine (roundToInt (sx), r.getY(), r.getBottom());
    g.setColour (colours::dim);
    g.setFont (font (14.0f));
    g.drawText ("key up", Rectangle<float> (sx + 5.0f, r.getY(), 60.0f, 16.0f), Justification::left);

    size_t k = 0;
    drawCurve (g, *this, r, true, [&] (float t)
    {
        while (k + 1 < pts.size() && pts[k + 1].x / total <= t) ++k;
        return r.getBottom() - pts[k].y * 0.9f * r.getHeight();
    });
}

void LfoDisplay::draw (Graphics& g, Rectangle<float> r, const LayerValues& v)
{
    g.setColour (colours::track);
    g.drawHorizontalLine (roundToInt (r.getCentreY()), r.getX(), r.getRight());
    const auto shape = static_cast<LfoShape> (roundToInt (v.lfo[lfo::shape]));
    drawCurve (g, *this, r, false, [&] (float t) { return r.getCentreY() - lfoValue (shape, t * 3.999, 5u) * 0.44f * r.getHeight(); });
}

ScopeDisplay::ScopeDisplay (AudioToGui& s) : source (s)
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (30);
}

void ScopeDisplay::timerCallback()
{
    if (! isShowing()) return; // the other layer's page has a scope too, and peaks can be taken only once
    source.readLatest (samples);
    for (int c = 0; c < 2; ++c)
    {
        auto& l = level[static_cast<size_t> (c)];
        l = jmax (source.takePeak (c), l * 0.86f);
    }
    repaint();
}

void ScopeDisplay::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto meters = r.removeFromRight (44.0f);
    r.removeFromRight (8.0f);
    drawWell (g, r);
    drawWell (g, meters);

    const auto plot = r.reduced (12.0f, 10.0f);
    g.setColour (colours::track);
    g.drawHorizontalLine (roundToInt (plot.getCentreY()), plot.getX(), plot.getRight());

    // Start at a rising zero crossing so a steady note stands still.
    constexpr size_t shown = 1024;
    size_t start = 0;
    for (size_t i = 1; i < samples.size() - shown; ++i)
        if (samples[i - 1] <= 0.0f && samples[i] > 0.0f) { start = i; break; }
    drawCurve (g, *this, plot, false, [&] (float t)
    {
        const float v = samples[start + jmin (shown - 1, static_cast<size_t> (t * static_cast<float> (shown)))];
        return plot.getCentreY() - v * 0.5f * plot.getHeight();
    });

    auto bars = meters.reduced (8.0f, 8.0f);
    for (size_t c = 0; c < 2; ++c)
    {
        auto bar = c == 0 ? bars.withWidth (12.0f) : bars.withLeft (bars.getRight() - 12.0f);
        g.setColour (colours::track.withAlpha (0.5f));
        g.fillRect (bar);
        const float db = Decibels::gainToDecibels (level[c], -60.0f);
        g.setColour (level[c] > 1.0f ? colours::warn : findColour (accentBrightId, true));
        g.fillRect (bar.withTop (jmap (jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, bar.getBottom(), bar.getY())));
    }
}
}
