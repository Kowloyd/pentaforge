#include "SampleStore.h"
#include "SampleLibrary.h"
#include <algorithm>
#include <set>

namespace penta
{
using namespace juce;

SampleMapPtr SampleStore::get (int l, int o) const { const ScopedLock s (lock); return slots[l][o].map; }

void SampleStore::set (int l, int o, SampleMapPtr m)
{
    if (m != nullptr && m->zones.empty()) m = nullptr;
    const ScopedLock s (lock);
    auto& slot = slots[l][o];
    if (slot.map == m) return;
    if (slot.map != nullptr) retired.push_back (slot.map);
    slot.map = m;
    slot.published.store (m.get());
    ++revision;
    deleteUnused();
}

void SampleStore::deleteUnused()
{
    const ScopedLock s (lock); // recursive, so set() may already hold it
    const auto busy = [this] (const SampleMapPtr& m)
    {
        for (auto& row : slots)
            for (auto& slot : row)
                if (slot.published.load() == m.get() || slot.marked.load() == m.get() || slot.markedPrevious.load() == m.get()) return true;
        return false;
    };
    retired.erase (std::remove_if (retired.begin(), retired.end(), [&] (const SampleMapPtr& m) { return ! busy (m); }), retired.end());
}

int64 SampleStore::bytesInUse() const
{
    const ScopedLock s (lock);
    std::set<const SampleAudio*> counted;
    int64 total = 0;
    for (auto& row : slots)
        for (auto& slot : row)
            if (slot.map != nullptr)
                for (auto& z : slot.map->zones)
                    if (z.audio != nullptr && counted.insert (z.audio.get()).second) total += z.audio->bytes();
    return total;
}

const SampleStore::InUse& SampleStore::acquire() noexcept
{
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o)
        {
            auto& s = slots[l][o];
            auto* p = s.published.load();
            const auto* before = inUse.now[l][o]; // still protected by marked
            if (p != before)
            {
                s.markedPrevious.store (before);
                for (;;) // mark first, then make sure it had not been replaced in between
                {
                    s.marked.store (p);
                    auto* again = s.published.load();
                    if (again == p) break;
                    p = again;
                }
            }
            inUse.previous[l][o] = p != before ? before : nullptr;
            inUse.now[l][o] = p;
        }
    return inUse;
}

void SampleStore::release() noexcept
{
    for (auto& row : slots) for (auto& s : row) s.markedPrevious.store (nullptr);
}

//==============================================================================
ValueTree SampleStore::saveMap (const SampleMap& m)
{
    ValueTree node ("Map");
    for (auto& z : m.zones)
    {
        ValueTree zone ("Zone");
        zone.setProperty ("name", z.audio->name, nullptr);
        zone.setProperty ("path", z.audio->path, nullptr);
        zone.setProperty ("fingerprint", z.audio->fingerprint, nullptr);
        zone.setProperty ("start", z.start, nullptr);
        zone.setProperty ("end", z.end, nullptr);
        zone.setProperty ("loopStart", z.loopStart, nullptr);
        zone.setProperty ("loopEnd", z.loopEnd, nullptr);
        zone.setProperty ("loop", z.loop, nullptr);
        zone.setProperty ("reverse", z.reverse, nullptr);
        zone.setProperty ("root", z.root, nullptr);
        zone.setProperty ("low", z.low, nullptr);
        zone.setProperty ("high", z.high, nullptr);
        zone.setProperty ("tune", z.tune, nullptr);
        zone.setProperty ("gain", z.gain, nullptr);
        node.appendChild (zone, nullptr);
    }
    return node;
}

SampleMapPtr SampleStore::loadMap (const ValueTree& node, StringArray& problems)
{
    std::vector<SampleZone> zones;
    for (const auto& child : node)
    {
        if (static_cast<int> (zones.size()) >= SampleMap::kMaxZones) break;
        SampleZone z;
        z.audio = SampleLibrary::find (child.getProperty ("path").toString(), child.getProperty ("name").toString(),
                                       child.getProperty ("fingerprint").toString(), problems);
        z.start = child.getProperty ("start");
        z.end = child.getProperty ("end");
        z.loopStart = child.getProperty ("loopStart");
        z.loopEnd = child.getProperty ("loopEnd");
        z.loop = child.getProperty ("loop");
        z.reverse = child.getProperty ("reverse");
        z.root = child.getProperty ("root", 60);
        z.low = child.getProperty ("low", 0);
        z.high = child.getProperty ("high", 127);
        z.tune = child.getProperty ("tune");
        z.gain = child.getProperty ("gain");
        z.repair();
        zones.push_back (std::move (z));
    }
    if (zones.empty()) return nullptr;
    return std::make_shared<const SampleMap> (std::move (zones));
}

ValueTree SampleStore::save() const
{
    const ScopedLock s (lock);
    ValueTree root (kTreeType);
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o)
            if (const auto& m = slots[l][o].map; m != nullptr)
            {
                auto node = saveMap (*m);
                node.setProperty ("slot", l * kNumOscs + o, nullptr);
                root.appendChild (node, nullptr);
            }
    return root;
}

StringArray SampleStore::load (const ValueTree& root)
{
    StringArray problems;
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o)
        {
            const auto node = root.getChildWithProperty ("slot", l * kNumOscs + o);
            set (l, o, node.isValid() ? loadMap (node, problems) : nullptr);
        }
    problems.removeDuplicates (false);
    return problems;
}
}
