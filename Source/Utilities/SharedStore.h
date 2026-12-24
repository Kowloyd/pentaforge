#pragma once
#include <array>
#include <atomic>
#include <juce_data_structures/juce_data_structures.h>
#include "../Core/Constants.h"

namespace penta
{
/** Settings of both layers that are too many to be parameters. The audio thread can copy them at
    any time without locks, because every number is an atomic of its own.
    T is a plain block of floats with kNumValues, data(), initial(), repair(), == and kTreeType. */
template <typename T> class SharedStore
{
public:
    static_assert (std::is_standard_layout_v<T> && sizeof (T) == static_cast<size_t> (T::kNumValues) * sizeof (float));

    SharedStore() { for (int l = 0; l < kNumLayers; ++l) set (l, T::initial()); }

    T get (int layer) const { T t; read (layer, t); return t; } // not on the audio thread
    void set (int layer, const T& value)                        // not on the audio thread
    {
        T t (value);
        t.repair();
        const float* in = t.data();
        for (auto& v : values[layer]) v.store (*in++, std::memory_order_relaxed);
        revision.fetch_add (1, std::memory_order_release);
    }
    int getRevision() const noexcept { return revision.load (std::memory_order_acquire); }
    void read (int layer, T& t) const noexcept // any thread
    {
        float* out = t.data();
        for (const auto& v : values[layer]) *out++ = v.load (std::memory_order_relaxed);
        t.repair(); // a copy taken in the middle of a change can hold two halves that do not fit
    }

    juce::ValueTree save() const
    {
        juce::ValueTree root (T::kTreeType);
        const T standard = T::initial();
        for (int l = 0; l < kNumLayers; ++l)
        {
            const T t = get (l);
            if (t == standard) continue;
            juce::ValueTree node ("Layer");
            node.setProperty ("layer", l, nullptr);
            node.setProperty ("values", toBytes (t), nullptr);
            root.appendChild (node, nullptr);
        }
        return root;
    }
    void load (const juce::ValueTree& root)
    {
        for (int l = 0; l < kNumLayers; ++l)
        {
            const auto node = root.getChildWithProperty ("layer", l);
            set (l, fromBytes (node.getProperty ("values")));
        }
    }

    static juce::var toBytes (const T& t)
    {
        juce::MemoryOutputStream bytes;
        for (int i = 0; i < T::kNumValues; ++i) bytes.writeFloat (t.data()[i]);
        return juce::var (bytes.getMemoryBlock());
    }
    /** Anything missing keeps its initial value. */
    static T fromBytes (const juce::var& v)
    {
        T t = T::initial();
        if (const auto* data = v.getBinaryData())
        {
            juce::MemoryInputStream in (*data, false);
            for (int i = 0; i < T::kNumValues && in.getNumBytesRemaining() >= 4; ++i) t.data()[i] = in.readFloat();
        }
        t.repair();
        return t;
    }

private:
    std::array<std::atomic<float>, static_cast<size_t> (T::kNumValues)> values[kNumLayers];
    std::atomic<int> revision { 0 };
};
}
