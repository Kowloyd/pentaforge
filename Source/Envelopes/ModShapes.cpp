#include "ModShapes.h"
#include "Envelope.h"
#include "../Core/Parameters.h"

namespace penta
{
using namespace juce;

void LayerEnvelope::update (const float* p, const EnvelopePoints& shape) noexcept
{
    const bool loop = p[env::loop] > 0.5f;
    if (drawn) points.update (shape, loop);
    else adsr.update ({ p[env::attack], p[env::decay], p[env::sustain], p[env::release], p[env::hold], p[env::curve], loop });
}

EnvelopePoints EnvelopePoints::initial()
{
    EnvelopePoints e;
    e.count = 5.0f;
    e.sustain = 3.0f;
    e.loop = 1.0f;
    const Point list[] { { 0.02f, 1.0f, 0.0f }, { 0.15f, 0.4f, 0.5f }, { 0.2f, 0.8f, 0.0f }, { 0.4f, 0.5f, 0.3f }, { 0.4f, 0.0f, 0.5f } };
    std::copy (std::begin (list), std::end (list), e.point);
    return e;
}

void EnvelopePoints::repair() noexcept
{
    const auto keep = [] (float& x, float low, float high, float otherwise) { x = std::isfinite (x) ? jlimit (low, high, x) : otherwise; };
    keep (count, 2.0f, static_cast<float> (kMax), 2.0f);
    count = std::floor (count);
    keep (sustain, 0.0f, count - 2.0f, 0.0f);
    sustain = std::floor (sustain);
    keep (loop, 0.0f, sustain, 0.0f);
    loop = std::floor (loop);
    for (auto& p : point) { keep (p.time, 0.001f, 10.0f, 0.1f); keep (p.level, 0.0f, 1.0f, 0.0f); keep (p.curve, -1.0f, 1.0f, 0.0f); }
    point[numPoints() - 1].level = 0.0f; // a note has to end
}

void EnvelopePoints::insert (int index, Point p) noexcept
{
    const int n = numPoints();
    if (n >= kMax || index < 0 || index >= n) return; // the end stays the end
    for (int i = n; i > index; --i) point[i] = point[i - 1];
    point[index] = p;
    count = static_cast<float> (n + 1);
    if (index <= sustainPoint()) sustain += 1.0f;
    if (index <= static_cast<int> (loop)) loop += 1.0f;
    repair();
}

void EnvelopePoints::remove (int index) noexcept
{
    const int n = numPoints();
    if (n <= 2 || index < 0 || index >= n - 1) return;
    for (int i = index; i < n - 1; ++i) point[i] = point[i + 1];
    count = static_cast<float> (n - 1);
    if (index < static_cast<int> (sustain)) sustain -= 1.0f;
    if (index < static_cast<int> (loop)) loop -= 1.0f;
    repair();
}

ModShapes ModShapes::initial()
{
    ModShapes s;
    for (auto& cycle : s.lfo)
        for (int i = 0; i < kLfoSteps; ++i) cycle[i] = std::sin (MathConstants<float>::twoPi * static_cast<float> (i) / kLfoSteps);
    for (auto& e : s.envelope) e = EnvelopePoints::initial();
    return s;
}

void ModShapes::repair() noexcept
{
    for (auto& cycle : lfo) for (auto& x : cycle) x = std::isfinite (x) ? jlimit (-1.0f, 1.0f, x) : 0.0f;
    for (auto& e : envelope) e.repair();
}

bool ModShapes::operator== (const ModShapes& o) const noexcept
{
    return std::equal (data(), data() + kNumValues, o.data(), [] (float a, float b) { return exactlyEqual (a, b); });
}

//==============================================================================
ModShapeStore::ModShapeStore() { for (int l = 0; l < kNumLayers; ++l) set (l, ModShapes::initial()); }

void ModShapeStore::read (int l, ModShapes& s) const noexcept
{
    auto* out = s.data();
    for (const auto& v : values[l]) *out++ = v.load (std::memory_order_relaxed);
    s.repair(); // a copy taken in the middle of a change can hold two halves that do not fit
}
ModShapes ModShapeStore::get (int l) const { ModShapes s; read (l, s); return s; }

void ModShapeStore::set (int l, const ModShapes& shapes)
{
    ModShapes s (shapes);
    s.repair();
    const auto* in = s.data();
    for (auto& v : values[l]) v.store (*in++, std::memory_order_relaxed);
    revision.fetch_add (1, std::memory_order_release);
}

ValueTree ModShapeStore::save() const
{
    ValueTree root (kTreeType);
    const auto standard = ModShapes::initial();
    for (int l = 0; l < kNumLayers; ++l)
    {
        const auto s = get (l);
        if (s == standard) continue;
        MemoryOutputStream bytes;
        for (int i = 0; i < ModShapes::kNumValues; ++i) bytes.writeFloat (s.data()[i]);
        ValueTree node ("Shapes");
        node.setProperty ("layer", l, nullptr);
        node.setProperty ("values", bytes.getMemoryBlock(), nullptr);
        root.appendChild (node, nullptr);
    }
    return root;
}

void ModShapeStore::load (const ValueTree& root)
{
    for (int l = 0; l < kNumLayers; ++l)
    {
        auto s = ModShapes::initial();
        const auto node = root.getChildWithProperty ("layer", l);
        if (const auto* data = node.getProperty ("values").getBinaryData())
        {
            MemoryInputStream in (*data, false);
            for (int i = 0; i < ModShapes::kNumValues && in.getNumBytesRemaining() >= 4; ++i) s.data()[i] = in.readFloat();
        }
        set (l, s);
    }
}
}
