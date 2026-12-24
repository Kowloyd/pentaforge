#pragma once
#include <array>
#include <atomic>
#include <juce_core/juce_core.h>
#include "../Core/Constants.h"

namespace penta
{
/** Notes on their way from the audio thread to a pattern that is being recorded. */
class PlayedNotes
{
public:
    struct Event { int layer; int key; float velocity; int step; }; // step: where the sequencer was, or -1
    std::atomic<bool> recording { false };

    void push (Event e) noexcept
    {
        if (! recording.load (std::memory_order_relaxed)) return;
        const auto scoped = fifo.write (1);
        if (scoped.blockSize1 > 0) events[static_cast<size_t> (scoped.startIndex1)] = e;
    }
    bool pop (Event& e) noexcept
    {
        const auto scoped = fifo.read (1);
        if (scoped.blockSize1 == 0) return false;
        e = events[static_cast<size_t> (scoped.startIndex1)];
        return true;
    }

private:
    std::array<Event, 128> events {};
    juce::AbstractFifo fifo { 128 };
};

/** Lock-free, allocation-free link between the audio thread and the editor. */
class AudioToGui
{
public:
    static constexpr int kScopeSize = 8192; // power of two

    // Audio thread
    void pushAudio (const float* left, const float* right, int n) noexcept
    {
        auto w = writePos.load (std::memory_order_relaxed);
        float peakL = 0.0f, peakR = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            scope[(w++) & (kScopeSize - 1)].store (0.5f * (left[i] + right[i]), std::memory_order_relaxed);
            peakL = juce::jmax (peakL, std::abs (left[i]));
            peakR = juce::jmax (peakR, std::abs (right[i]));
        }
        writePos.store (w, std::memory_order_release);
        raise (peak[0], peakL);
        raise (peak[1], peakR);
    }

    // GUI thread
    template <size_t N> void readLatest (std::array<float, N>& out) const noexcept
    {
        const auto w = writePos.load (std::memory_order_acquire);
        for (size_t i = 0; i < N; ++i)
            out[i] = scope[(w - N + i) & (kScopeSize - 1)].load (std::memory_order_relaxed);
    }
    float takePeak (int channel) noexcept { return peak[static_cast<size_t> (channel)].exchange (0.0f); }

    std::atomic<float> cpuLoad { 0.0f };          // 1 = the whole block time
    std::atomic<int> activeVoices { 0 };
    std::atomic<float> lfo[kNumLayers][kNumLfos] {};
    std::atomic<int> sequencerStep[kNumLayers] { { -1 }, { -1 } };
    PlayedNotes played;
    std::array<std::atomic<bool>, 128> heldNotes {};

private:
    static void raise (std::atomic<float>& a, float v) noexcept
    {
        if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed);
    }
    std::array<std::atomic<float>, kScopeSize> scope {};
    std::atomic<juce::uint32> writePos { 0 };
    std::array<std::atomic<float>, 2> peak {};
};

/** Single-producer, single-consumer queue for notes played on the on-screen keyboard. */
class NoteQueue
{
public:
    struct Event { int note; float velocity; }; // velocity 0 is note-off

    void push (Event e) noexcept
    {
        const auto scoped = fifo.write (1);
        if (scoped.blockSize1 > 0) events[static_cast<size_t> (scoped.startIndex1)] = e;
    }
    bool pop (Event& e) noexcept
    {
        const auto scoped = fifo.read (1);
        if (scoped.blockSize1 == 0) return false;
        e = events[static_cast<size_t> (scoped.startIndex1)];
        return true;
    }

private:
    std::array<Event, 256> events {};
    juce::AbstractFifo fifo { 256 };
};
}
