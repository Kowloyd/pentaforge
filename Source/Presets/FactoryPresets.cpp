#include "FactoryPresets.h"
#include <BinaryData.h>
#include "../Engines/FmMatrix/FmPatch.h"
#include "../Engines/Wavetable/FactoryTables.h"
#include "../Engines/Wavetable/WavetableStore.h"
#include "../Envelopes/ModShapes.h"
#include "../SampleManager/FactorySamples.h"
#include "../SampleManager/SampleStore.h"
#include "../Sequencer/SeqPattern.h"
#include "../Utilities/SharedStore.h"

namespace penta
{
using namespace juce;

const StringArray& FactoryPresets::categories()
{
    static const StringArray n { "Pads & Atmospheres", "Digital & Wavetable", "Granular & Textures", "FM & Matrix", "Resonator & Physical", "Virtual Analog", "Bass & Leads",
                                 "Cinematic & Experimental", "Rhythmic & Sequenced" };
    return n;
}

const std::vector<FactoryPresets::Entry>& FactoryPresets::all()
{
    static const auto list = []
    {
        std::vector<Entry> result;
        const auto lines = StringArray::fromLines (String::fromUTF8 (BinaryData::FactoryPresets_txt, BinaryData::FactoryPresets_txtSize));
        for (const auto& raw : lines)
        {
            const auto line = raw.trim();
            if (line.isEmpty() || line.startsWithChar ('#')) continue;
            if (line.startsWithChar ('@')) // @Name|Category|tag,tag
            {
                const auto parts = StringArray::fromTokens (line.substring (1), "|", "");
                Entry e;
                e.name = parts[0].trim();
                e.category = parts[1].trim();
                e.tags = StringArray::fromTokens (parts[2], ",", "");
                e.tags.trim();
                result.push_back (std::move (e));
            }
            else if (! result.empty()) result.back().lines.add (line);
        }
        return result;
    }();
    return list;
}

namespace
{
std::vector<float> numbers (const String& text)
{
    std::vector<float> v;
    for (const auto& t : StringArray::fromTokens (text, ",", "")) v.push_back (t.getFloatValue());
    return v;
}

/** Up to six values, one for each operator; missing ones stay as they are. */
void readFm (FmPatch& p, const StringArray& words)
{
    for (int i = 3; i < words.size(); ++i)
    {
        const auto name = words[i].upToFirstOccurrenceOf ("=", false, false), text = words[i].fromFirstOccurrenceOf ("=", false, false);
        const auto v = numbers (text);
        const auto fill = [&] (float FmPatch::Operator::* member) { for (size_t k = 0; k < v.size() && k < static_cast<size_t> (kNumOperators); ++k) p.op[k].*member = v[k]; };
        if (name == "alg")          p.useAlgorithm (text.getIntValue());
        else if (name == "ratio")   fill (&FmPatch::Operator::ratio);
        else if (name == "fine")    fill (&FmPatch::Operator::fine);
        else if (name == "wave")    fill (&FmPatch::Operator::wave);
        else if (name == "attack")  fill (&FmPatch::Operator::attack);
        else if (name == "decay")   fill (&FmPatch::Operator::decay);
        else if (name == "sustain") fill (&FmPatch::Operator::sustain);
        else if (name == "release") fill (&FmPatch::Operator::release);
        else if (name == "velocity") fill (&FmPatch::Operator::velocity);
        else if (name == "out")     fill (&FmPatch::Operator::output);
        else if (name == "link" && v.size() >= 3) // from, to, amount, type; operators counted from 1
        {
            const int from = jlimit (1, kNumOperators, roundToInt (v[0])) - 1, to = jlimit (1, kNumOperators, roundToInt (v[1])) - 1;
            p.amount[from][to] = v[2];
            p.type[from][to] = v.size() > 3 ? v[3] : 0.0f;
        }
    }
}

void readSequence (SeqPattern& p, const StringArray& words)
{
    static const StringArray names { "on", "note", "velocity", "gate", "probability", "ratchet", "accent", "glide", "pitch", "lane1", "lane2", "lane3", "lane4" };
    for (int i = 2; i < words.size(); ++i)
    {
        const int field = names.indexOf (words[i].upToFirstOccurrenceOf ("=", false, false));
        const auto text = words[i].fromFirstOccurrenceOf ("=", false, false);
        auto v = field == 0 ? std::vector<float>() : numbers (text);
        if (field == 0) for (int k = 0; k < text.length(); ++k) v.push_back (text[k] == '1' ? 1.0f : 0.0f); // on=1010...
        if (field < 0 || v.empty()) continue;
        for (int step = 0; step < kNumSteps; ++step) seqValue (p, field, step) = v[static_cast<size_t> (step) % v.size()]; // short lists repeat
    }
}
}

ValueTree FactoryPresets::makeSound (const Entry& entry, const String& stateType, StringArray& problems)
{
    ValueTree sound (stateType);
    FmPatchStore patches;
    ModShapeStore shapes;
    SharedStore<SeqPattern> sequences;
    SampleStore samples;
    ValueTree tables (WavetableStore::kTreeType);

    for (const auto& line : entry.lines)
    {
        const auto w = StringArray::fromTokens (line, " ", "");
        const int layer = jlimit (0, kNumLayers - 1, w[1].getIntValue()), index = w[2].getIntValue();
        if (w[0] == "p") // p id=value id=value, in real units; a choice by its number
        {
            for (int i = 1; i < w.size(); ++i)
            {
                if (! w[i].containsChar ('=')) continue;
                ValueTree node ("PARAM");
                node.setProperty ("id", w[i].upToFirstOccurrenceOf ("=", false, false), nullptr);
                node.setProperty ("value", w[i].fromFirstOccurrenceOf ("=", false, false).getFloatValue(), nullptr);
                sound.appendChild (node, nullptr);
            }
        }
        else if (w[0] == "table") // table layer oscillator number
        {
            ValueTree node ("Table");
            const auto name = FactoryTables::names()[jlimit (0, FactoryTables::names().size() - 1, w[3].getIntValue())];
            node.setProperty ("slot", layer * kNumOscs + jlimit (0, kNumOscs - 1, index), nullptr);
            node.setProperty ("name", name, nullptr);
            node.setProperty ("factory", name, nullptr);
            tables.appendChild (node, nullptr);
        }
        else if (w[0] == "sample") samples.set (layer, jlimit (0, kNumOscs - 1, index), FactorySamples::map (w[3].getIntValue()));
        else if (w[0] == "fm")
        {
            auto p = patches.get (layer, jlimit (0, kNumOscs - 1, index));
            readFm (p, w);
            patches.set (layer, jlimit (0, kNumOscs - 1, index), p);
        }
        else if (w[0] == "seq")
        {
            auto p = SeqPattern::empty();
            readSequence (p, w);
            sequences.set (layer, p);
        }
        else if (w[0] == "lfo") // lfo layer number a,b,c: a drawn cycle, straight between the values
        {
            auto s = shapes.get (layer);
            const auto v = numbers (w[3]);
            if (! v.empty())
                for (int i = 0; i < ModShapes::kLfoSteps; ++i)
                {
                    const float place = static_cast<float> (i) * static_cast<float> (v.size()) / ModShapes::kLfoSteps;
                    const auto a = static_cast<size_t> (place);
                    s.lfo[jlimit (0, kNumLfos - 1, index)][i] = v[a] + (v[(a + 1) % v.size()] - v[a]) * (place - static_cast<float> (a));
                }
            shapes.set (layer, s);
        }
        else if (w[0] == "env") // env layer number sustain loop time,level,curve time,level,curve ...
        {
            auto s = shapes.get (layer);
            EnvelopePoints e;
            e.sustain = w[3].getFloatValue();
            e.loop = w[4].getFloatValue();
            int n = 0;
            for (int i = 5; i < w.size() && n < EnvelopePoints::kMax; ++i)
            {
                const auto v = numbers (w[i]);
                if (v.size() >= 2) e.point[n++] = { v[0], v[1], v.size() > 2 ? v[2] : 0.0f };
            }
            e.count = static_cast<float> (n);
            e.repair();
            s.envelope[jlimit (0, kNumEnvelopes - 1, index)] = e;
            shapes.set (layer, s);
        }
        else problems.add ("\"" + entry.name + "\": \"" + line + "\" was not understood");
    }
    sound.appendChild (tables, nullptr);
    sound.appendChild (samples.save(), nullptr);
    sound.appendChild (patches.save(), nullptr);
    sound.appendChild (shapes.save(), nullptr);
    sound.appendChild (sequences.save(), nullptr);
    return sound;
}
}
