#include "FmPatch.h"
#include <algorithm>
#include <cmath>

namespace penta
{
using namespace juce;

const StringArray& FmPatch::waveNames()
{
    static const StringArray n { "Sine", "Triangle", "Saw", "Square", "Half sine", "Double sine", "Wavetable", "Sample" };
    return n;
}
const StringArray& FmPatch::linkNames()
{
    static const StringArray n { "PM", "FM", "AM", "Ring" };
    return n;
}
const StringArray& FmPatch::algorithmNames()
{
    static const StringArray n { "Two operators", "Three in a row", "Six in a row", "Three pairs", "Two rows of three", "One drives three", "Five into one", "Six voices", "Ring pairs", "Loop of three" };
    return n;
}

FmPatch FmPatch::initial()
{
    FmPatch p;
    p.useAlgorithm (0);
    p.op[1].decay = 0.8f;
    p.op[1].sustain = 0.4f;
    return p;
}

void FmPatch::useAlgorithm (int index) noexcept
{
    for (auto& row : amount) for (auto& x : row) x = 0.0f;
    for (auto& row : type) for (auto& x : row) x = 0.0f;
    for (auto& o : op) o.output = 0.0f;
    const auto connect = [this] (int from, int to, float a, FmLink t = FmLink::pm) // counted from 1, as on screen
    {
        amount[from - 1][to - 1] = a;
        type[from - 1][to - 1] = static_cast<float> (static_cast<int> (t));
    };
    const auto hear = [this] (std::initializer_list<int> list) { for (int k : list) op[k - 1].output = 1.0f; };
    switch (index)
    {
        case 1: connect (3, 2, 0.4f); connect (2, 1, 0.45f); hear ({ 1 }); break;
        case 2: for (int k = 6; k > 1; --k) connect (k, k - 1, 0.35f); connect (6, 6, 0.3f); hear ({ 1 }); break;
        case 3: connect (2, 1, 0.45f); connect (4, 3, 0.45f); connect (6, 5, 0.45f); hear ({ 1, 3, 5 }); break;
        case 4: connect (3, 2, 0.4f); connect (2, 1, 0.45f); connect (6, 5, 0.4f); connect (5, 4, 0.45f); hear ({ 1, 4 }); break;
        case 5: connect (4, 1, 0.45f); connect (4, 2, 0.45f); connect (4, 3, 0.45f); connect (4, 4, 0.3f); hear ({ 1, 2, 3 }); break;
        case 6: for (int k = 2; k <= 6; ++k) connect (k, 1, 0.3f); hear ({ 1 }); break;
        case 7: hear ({ 1, 2, 3, 4, 5, 6 }); break;
        case 8: connect (2, 1, 1.0f, FmLink::ring); connect (4, 3, 1.0f, FmLink::ring); connect (6, 5, 1.0f, FmLink::ring); hear ({ 1, 3, 5 }); break;
        case 9: connect (3, 2, 0.35f); connect (2, 1, 0.35f); connect (1, 3, 0.25f); hear ({ 1 }); break;
        default: connect (2, 1, 0.45f); hear ({ 1 }); break;
    }
}

void FmPatch::repair() noexcept
{
    const auto keep = [] (float& x, float low, float high, float otherwise) { x = std::isfinite (x) ? jlimit (low, high, x) : otherwise; };
    for (auto& o : op)
    {
        keep (o.ratio, 0.01f, 32.0f, 1.0f);
        keep (o.fine, -100.0f, 100.0f, 0.0f);
        keep (o.phase, 0.0f, 1.0f, 0.0f);
        keep (o.wave, 0.0f, static_cast<float> (waveNames().size() - 1), 0.0f);
        o.wave = std::round (o.wave);
        keep (o.attack, 0.001f, 10.0f, 0.001f);
        keep (o.decay, 0.005f, 20.0f, 1.0f);
        keep (o.sustain, 0.0f, 1.0f, 1.0f);
        keep (o.release, 0.005f, 20.0f, 0.3f);
        keep (o.velocity, 0.0f, 1.0f, 0.0f);
        keep (o.output, 0.0f, 1.0f, 0.0f);
    }
    for (int a = 0; a < kNumOperators; ++a)
        for (int b = 0; b < kNumOperators; ++b)
        {
            keep (amount[a][b], 0.0f, 1.0f, 0.0f);
            keep (type[a][b], 0.0f, static_cast<float> (linkNames().size() - 1), 0.0f);
            type[a][b] = a == b ? 0.0f : std::round (type[a][b]); // an operator can only feed back into its phase
        }
}

bool FmPatch::operator== (const FmPatch& o) const noexcept
{
    return std::equal (data(), data() + kNumValues, o.data(), [] (float a, float b) { return exactlyEqual (a, b); });
}

//==============================================================================
FmPatchStore::FmPatchStore()
{
    const auto p = FmPatch::initial();
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o) set (l, o, p);
}

void FmPatchStore::read (int l, int o, FmPatch& p) const noexcept
{
    auto* out = p.data();
    for (const auto& v : values[l][o]) *out++ = v.load (std::memory_order_relaxed);
}
FmPatch FmPatchStore::get (int l, int o) const { FmPatch p; read (l, o, p); return p; }

void FmPatchStore::set (int l, int o, const FmPatch& patch)
{
    FmPatch p (patch);
    p.repair();
    const auto* in = p.data();
    for (auto& v : values[l][o]) v.store (*in++, std::memory_order_relaxed);
    revision.fetch_add (1, std::memory_order_release);
}

ValueTree FmPatchStore::save() const
{
    ValueTree root (kTreeType);
    const auto standard = FmPatch::initial();
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o)
        {
            const auto p = get (l, o);
            if (p == standard) continue;
            MemoryOutputStream bytes;
            for (int i = 0; i < FmPatch::kNumValues; ++i) bytes.writeFloat (p.data()[i]);
            ValueTree node ("Patch");
            node.setProperty ("slot", l * kNumOscs + o, nullptr);
            node.setProperty ("values", bytes.getMemoryBlock(), nullptr);
            root.appendChild (node, nullptr);
        }
    return root;
}

void FmPatchStore::load (const ValueTree& root)
{
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o)
        {
            auto p = FmPatch::initial();
            const auto node = root.getChildWithProperty ("slot", l * kNumOscs + o);
            if (const auto* data = node.getProperty ("values").getBinaryData())
            {
                MemoryInputStream in (*data, false);
                for (int i = 0; i < FmPatch::kNumValues && in.getNumBytesRemaining() >= 4; ++i) p.data()[i] = in.readFloat(); // an older, shorter patch keeps the rest
            }
            set (l, o, p);
        }
}
}
