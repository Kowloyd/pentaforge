#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>
#include <juce_core/juce_core.h>

namespace penta
{
/** Decoded audio with half-rate copies, so playing far above the original pitch does not alias.
    Immutable once built. Without audio it stands for a file that could not be found. */
struct SampleAudio
{
    juce::String name;        // file name, with extension
    juce::String path;        // where it was last seen
    juce::String fingerprint; // of the file's contents
    double sampleRate = 44100.0;
    int length = 0, numChannels = 0;
    int metaRoot = -1, metaLoopStart = 0, metaLoopEnd = 0; // from the file, if it had any

    struct Level { std::vector<float> channel[2]; }; // the second one stays empty for mono
    std::vector<Level> levels;

    bool missing() const noexcept { return levels.empty(); }
    juce::int64 bytes() const noexcept
    {
        juce::int64 n = 0;
        for (auto& l : levels) for (auto& c : l.channel) n += static_cast<juce::int64> (c.size() * sizeof (float));
        return n;
    }

    /** Four-point read at a position in frames of the original. Outside the sample it is silent. */
    float read (int level, int channel, double position) const noexcept
    {
        const auto& data = levels[static_cast<size_t> (level)].channel[numChannels > 1 ? channel : 0];
        const double p = position / static_cast<double> (1 << level);
        if (! (p >= 1.0 && p < static_cast<double> (data.size()) - 3.0)) return 0.0f; // also catches NaN
        const auto i = static_cast<size_t> (p);
        const float t = static_cast<float> (p - static_cast<double> (i));
        const float a = data[i - 1], b = data[i], c = data[i + 1], d = data[i + 2];
        const float c1 = 0.5f * (c - a);
        const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
        const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * t + c2) * t + c1) * t + b;
    }

    /** Both channels at once: the position only has to be worked out one time. */
    void readBoth (int level, double position, float& left, float& right) const noexcept
    {
        const auto& l = levels[static_cast<size_t> (level)];
        const float* a = l.channel[0].data();
        const double p = position / static_cast<double> (1 << level);
        if (! (p >= 1.0 && p < static_cast<double> (l.channel[0].size()) - 3.0)) { left = right = 0.0f; return; }
        const auto i = static_cast<std::int32_t> (p); // samples are far shorter than two thousand million frames
        const float t = static_cast<float> (p - i);
        // The same four-point curve as in read(), written as one weight per point
        const float w0 = 0.5f * t * ((2.0f - t) * t - 1.0f), w1 = 1.0f + 0.5f * t * t * (3.0f * t - 5.0f);
        const float w2 = 0.5f * t * ((4.0f - 3.0f * t) * t + 1.0f), w3 = 0.5f * t * t * (t - 1.0f);
        a += i;
        left = w0 * a[-1] + w1 * a[0] + w2 * a[1] + w3 * a[2];
        if (numChannels < 2) { right = left; return; }
        const float* b = l.channel[1].data() + i;
        right = w0 * b[-1] + w1 * b[0] + w2 * b[1] + w3 * b[2];
    }

    /** The copy to use when moving this many original frames per output sample. */
    int levelFor (double framesPerSample) const noexcept
    {
        int l = 0;
        while (framesPerSample > 1.2 && l + 1 < static_cast<int> (levels.size())) { framesPerSample *= 0.5; ++l; }
        return l;
    }
};
using SampleAudioPtr = std::shared_ptr<const SampleAudio>;

/** A part of a sample on a part of the keyboard. Positions are frames of the original file. */
struct SampleZone
{
    SampleAudioPtr audio;
    int start = 0, end = 0, loopStart = 0, loopEnd = 0; // end is one past the last frame
    bool loop = false, reverse = false;
    int root = 60, low = 0, high = 127;
    float tune = 0.0f; // cents
    float gain = 0.0f; // dB

    /** Puts everything into a legal order. */
    void repair() noexcept
    {
        const int length = audio != nullptr ? audio->length : 0;
        if (length > 0) // a missing file keeps its numbers until it is found again
        {
            start = juce::jlimit (0, juce::jmax (0, length - 32), start);
            end = juce::jlimit (juce::jmin (length, start + 32), length, end);
            loopStart = juce::jlimit (start, end, loopStart);
            loopEnd = juce::jlimit (start, end, loopEnd);
            if (loopEnd - loopStart < 32) { loopStart = start; loopEnd = end; }
        }
        root = juce::jlimit (0, 127, root);
        low = juce::jlimit (0, 127, low);
        high = juce::jlimit (low, 127, high);
        tune = juce::jlimit (-100.0f, 100.0f, tune);
        gain = juce::jlimit (-36.0f, 12.0f, gain);
    }
};

/** The samples of one oscillator. Immutable: an edit makes a new one, and the audio is shared. */
struct SampleMap
{
    static constexpr int kMaxZones = 128;
    std::vector<SampleZone> zones;
    const std::uint64_t id = nextID(); // tells maps apart even if a new one reuses an old address

    SampleMap() = default;
    SampleMap (const SampleMap&) = delete; // a copy would carry the same id; build a new one from the zones instead
    SampleMap& operator= (const SampleMap&) = delete;
    explicit SampleMap (std::vector<SampleZone> z) : zones (std::move (z)) {}

    const SampleZone* find (int key) const noexcept
    {
        for (auto& z : zones)
            if (key >= z.low && key <= z.high && z.audio != nullptr && ! z.audio->missing()) return &z;
        return nullptr;
    }

private:
    static std::uint64_t nextID() noexcept { static std::atomic<std::uint64_t> counter { 0 }; return ++counter; }
};
using SampleMapPtr = std::shared_ptr<const SampleMap>;
}
