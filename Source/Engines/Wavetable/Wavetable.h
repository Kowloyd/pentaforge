#pragma once
#include <memory>
#include <vector>
#include <juce_core/juce_core.h>

namespace penta
{
/** An editable wavetable. Frames are immutable and shared, so copies and undo steps are cheap:
    an edit replaces one pointer. */
struct Wavetable
{
    using Frame = std::vector<float>;
    using FramePtr = std::shared_ptr<const Frame>;
    static constexpr int kMaxFrames = 256, kMinSize = 256, kMaxSize = 2048;

    juce::String name;
    int factoryIndex = -1; // >= 0 while it is an untouched factory table
    int frameSize = kMaxSize;
    std::vector<FramePtr> frames;

    int numFrames() const noexcept { return static_cast<int> (frames.size()); }
    const Frame& frame (int i) const { return *frames[static_cast<size_t> (juce::jlimit (0, numFrames() - 1, i))]; }
    static FramePtr share (Frame f) { return std::make_shared<const Frame> (std::move (f)); }
    bool valid() const noexcept
    {
        if (frames.empty() || numFrames() > kMaxFrames || ! juce::isPowerOfTwo (frameSize) || frameSize < kMinSize || frameSize > kMaxSize) return false;
        for (auto& f : frames) if (f == nullptr || static_cast<int> (f->size()) != frameSize) return false;
        return true;
    }
};
using WavetablePtr = std::shared_ptr<const Wavetable>;
}
