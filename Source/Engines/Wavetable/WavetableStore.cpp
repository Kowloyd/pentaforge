#include "WavetableStore.h"
#include "FactoryTables.h"

namespace penta
{
using namespace juce;

WavetableStore::WavetableStore()
{
    const auto first = FactoryTables::get (0);
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o) set (l, o, first);
}

WavetablePtr WavetableStore::get (int l, int o) const { const ScopedLock s (lock); return slots[l][o].table; }
BankPtr WavetableStore::getBank (int l, int o) const  { const ScopedLock s (lock); return slots[l][o].bank; }

void WavetableStore::set (int l, int o, WavetablePtr t)
{
    if (t == nullptr || ! t->valid()) { jassertfalse; return; }
    const ScopedLock s (lock);
    auto& slot = slots[l][o];
    if (slot.table == t) return;

    BankPtr bank;
    for (auto& row : slots) // the same table in another oscillator shares its memory
        for (auto& other : row)
            if (other.table == t) bank = other.bank;
    if (bank == nullptr) bank = std::make_shared<const WavetableBank> (*t, slot.bank.get());

    if (slot.bank != nullptr) retired.push_back (slot.bank);
    slot.table = std::move (t);
    slot.bank = bank;
    slot.published.store (bank.get());
    ++revision;
    deleteUnused();
}

void WavetableStore::deleteUnused()
{
    const auto busy = [this] (const BankPtr& b)
    {
        for (auto& row : slots)
            for (auto& s : row)
                if (s.published.load() == b.get() || s.marked.load() == b.get() || s.markedPrevious.load() == b.get()) return true;
        return false;
    };
    retired.erase (std::remove_if (retired.begin(), retired.end(), [&] (const BankPtr& b) { return ! busy (b); }), retired.end());
}

const WavetableStore::InUse& WavetableStore::acquire() noexcept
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

void WavetableStore::release() noexcept
{
    for (auto& row : slots) for (auto& s : row) s.markedPrevious.store (nullptr);
}

ValueTree WavetableStore::save() const
{
    const ScopedLock s (lock);
    ValueTree root (kTreeType);
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o)
        {
            const auto& t = *slots[l][o].table;
            if (t.factoryIndex == 0) continue; // the default
            ValueTree node ("Table");
            node.setProperty ("slot", l * kNumOscs + o, nullptr);
            node.setProperty ("name", t.name, nullptr);
            if (t.factoryIndex > 0) node.setProperty ("factory", FactoryTables::names()[t.factoryIndex], nullptr);
            else // user tables travel inside the project, so it can never miss them
            {
                MemoryOutputStream packed;
                {
                    GZIPCompressorOutputStream zip (packed, 6);
                    for (auto& f : t.frames) for (float x : *f) zip.writeFloat (x);
                }
                node.setProperty ("size", t.frameSize, nullptr);
                node.setProperty ("frames", t.numFrames(), nullptr);
                node.setProperty ("data", packed.getMemoryBlock(), nullptr);
            }
            root.appendChild (node, nullptr);
        }
    return root;
}

StringArray WavetableStore::load (const ValueTree& root)
{
    StringArray problems;
    for (int l = 0; l < kNumLayers; ++l)
        for (int o = 0; o < kNumOscs; ++o)
        {
            const auto node = root.getChildWithProperty ("slot", l * kNumOscs + o);
            WavetablePtr table = FactoryTables::get (0);
            if (node.isValid())
            {
                const auto name = node.getProperty ("name").toString();
                if (node.hasProperty ("factory"))
                {
                    const int i = FactoryTables::names().indexOf (node.getProperty ("factory").toString());
                    if (i >= 0) table = FactoryTables::get (i);
                    else problems.add ("Factory wavetable \"" + name + "\" is not in this version. The first factory table is used instead.");
                }
                else
                {
                    auto t = std::make_shared<Wavetable>();
                    t->name = name;
                    t->frameSize = node.getProperty ("size");
                    const int count = node.getProperty ("frames");
                    const auto* data = node.getProperty ("data").getBinaryData();
                    bool good = data != nullptr && count > 0 && count <= Wavetable::kMaxFrames && isPowerOfTwo (t->frameSize)
                                && t->frameSize >= Wavetable::kMinSize && t->frameSize <= Wavetable::kMaxSize;
                    if (good)
                    {
                        MemoryInputStream packed (*data, false);
                        GZIPDecompressorInputStream zip (packed);
                        MemoryBlock raw;
                        const auto bytes = (ssize_t) count * t->frameSize * 4;
                        zip.readIntoMemoryBlock (raw, bytes);
                        good = (ssize_t) raw.getSize() == bytes;
                        MemoryInputStream in (raw, false);
                        for (int f = 0; f < count && good; ++f)
                        {
                            Wavetable::Frame frame ((size_t) t->frameSize);
                            for (auto& x : frame) { x = in.readFloat(); good = good && std::isfinite (x); }
                            t->frames.push_back (Wavetable::share (std::move (frame)));
                        }
                    }
                    if (good) table = t;
                    else problems.add ("Wavetable \"" + name + "\" in this project is damaged. The first factory table is used instead.");
                }
            }
            set (l, o, table);
        }
    return problems;
}
}
