#include "SeqPattern.h"
#include "../Utilities/SharedStore.h"
#include "../Utilities/UserFolder.h"
#include <cmath>

namespace penta
{
using namespace juce;

const SeqField& seqField (int i) noexcept
{
    static constexpr SeqField fields[kNumSeqFields] {
        { "ON", 0.0f, 1.0f, 0.0f, 1.0f, false }, { "NOTE", -24.0f, 24.0f, 0.0f, 1.0f, true }, { "VELOCITY", 0.0f, 1.0f, 0.75f, 0.0f, false },
        { "GATE", 0.05f, 1.0f, 0.5f, 0.0f, false }, { "PROBABILITY", 0.0f, 1.0f, 1.0f, 0.0f, false }, { "RATCHET", 1.0f, 8.0f, 1.0f, 1.0f, false },
        { "ACCENT", 0.0f, 1.0f, 0.0f, 1.0f, false }, { "GLIDE", 0.0f, 1.0f, 0.0f, 0.0f, false }, { "PITCH", -100.0f, 100.0f, 0.0f, 1.0f, true },
        { "LANE 1", -1.0f, 1.0f, 0.0f, 0.0f, true }, { "LANE 2", -1.0f, 1.0f, 0.0f, 0.0f, true }, { "LANE 3", -1.0f, 1.0f, 0.0f, 0.0f, true }, { "LANE 4", -1.0f, 1.0f, 0.0f, 0.0f, true } };
    return fields[jlimit (0, kNumSeqFields - 1, i)];
}

float& seqValue (SeqPattern& p, int field, int step) noexcept
{
    step = jlimit (0, kNumSteps - 1, step);
    if (field >= SeqPattern::kStepFields) return p.lane[jmin (field - SeqPattern::kStepFields, kNumLanes - 1)][step];
    auto& s = p.step[step];
    switch (field)
    {
        case 1:  return s.note;
        case 2:  return s.velocity;
        case 3:  return s.gate;
        case 4:  return s.probability;
        case 5:  return s.ratchet;
        case 6:  return s.accent;
        case 7:  return s.glide;
        case 8:  return s.pitch;
        default: return s.on;
    }
}

SeqPattern SeqPattern::empty() { return {}; }

SeqPattern SeqPattern::initial()
{
    SeqPattern p;
    for (int i = 0; i < kNumSteps; i += 2) p.step[i].on = 1.0f;
    return p;
}

void SeqPattern::repair() noexcept
{
    for (int f = 0; f < kNumSeqFields; ++f)
    {
        const auto& range = seqField (f);
        for (int i = 0; i < kNumSteps; ++i)
        {
            float& x = seqValue (*this, f, i);
            x = std::isfinite (x) ? jlimit (range.low, range.high, x) : range.standard;
            if (range.step > 0.0f) x = std::round (x / range.step) * range.step;
        }
    }
}

bool SeqPattern::operator== (const SeqPattern& o) const noexcept
{
    return std::equal (data(), data() + kNumValues, o.data(), [] (float a, float b) { return exactlyEqual (a, b); });
}

void SeqPattern::randomise (Random& r, float density, float wildness)
{
    static constexpr int scales[4][7] { { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 3, 5, 7, 10, 12, 15 }, { 0, 1, 3, 5, 7, 8, 10 } };
    const auto& scale = scales[r.nextInt (4)];
    int place = 0; // walks over the scale in small steps, so that lines stay singable
    for (int i = 0; i < kNumSteps; ++i)
    {
        auto& s = step[i];
        s = {};
        const float weight = i % 4 == 0 ? 0.45f : i % 2 == 0 ? 0.2f : 0.0f; // strong beats are more likely
        s.on = r.nextFloat() < jlimit (0.05f, 1.0f, density + weight) ? 1.0f : 0.0f;
        place += r.nextInt (5) - 2;
        if (r.nextFloat() < 0.15f + 0.3f * wildness) place = r.nextInt (15) - 7;
        place = jlimit (-7, 13, place);
        const int octave = place >= 0 ? place / 7 : -((6 - place) / 7);
        s.note = static_cast<float> (jlimit (-24, 24, scale[static_cast<size_t> (place - octave * 7)] + 12 * octave));
        s.velocity = 0.55f + 0.4f * r.nextFloat();
        s.gate = 0.3f + 0.5f * r.nextFloat();
        s.accent = r.nextFloat() < 0.15f + weight * 0.4f ? 1.0f : 0.0f;
        s.ratchet = r.nextFloat() < 0.25f * wildness ? static_cast<float> (2 + r.nextInt (3)) : 1.0f;
        s.probability = r.nextFloat() < 0.4f * wildness ? 0.5f + 0.4f * r.nextFloat() : 1.0f;
        s.glide = r.nextFloat() < 0.3f * wildness ? 0.2f + 0.5f * r.nextFloat() : 0.0f;
    }
    for (auto& row : lane)
    {
        const float turns = static_cast<float> (1 + r.nextInt (4)), offset = r.nextFloat();
        const bool stepped = r.nextBool();
        for (int i = 0; i < kNumSteps; ++i)
            row[i] = stepped ? 2.0f * r.nextFloat() - 1.0f : std::sin (MathConstants<float>::twoPi * (turns * static_cast<float> (i) / kNumSteps + offset));
    }
    repair();
}

File SeqPattern::folder() { return userDataFolder ("Patterns"); }

String SeqPattern::writeTo (const File& file) const
{
    ValueTree tree ("PentaforgePattern");
    tree.setProperty ("values", SharedStore<SeqPattern>::toBytes (*this), nullptr);
    const auto xml = tree.createXml();
    if (! file.getParentDirectory().createDirectory() || xml == nullptr || ! xml->writeTo (file)) return "\"" + file.getFileName() + "\" could not be written";
    return {};
}

String SeqPattern::readFrom (const File& file, SeqPattern& p)
{
    const auto xml = parseXML (file);
    if (xml == nullptr || ! xml->hasTagName ("PentaforgePattern")) return "\"" + file.getFileName() + "\" is not a pattern";
    p = SharedStore<SeqPattern>::fromBytes (ValueTree::fromXml (*xml).getProperty ("values"));
    return {};
}
}
