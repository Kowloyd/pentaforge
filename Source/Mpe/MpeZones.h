#pragma once
#include <algorithm>
#include "../Core/Constants.h"

namespace penta
{
enum class MpeMode { off, lower, upper, both };

/** Which channels carry single notes, and which channel speaks for all of them. The lower zone
    has its master on channel 1 and members from 2 up, the upper one on 16 and members from 15 down. */
class MpeZones
{
public:
    void set (MpeMode mode, int lower, int upper) noexcept
    {
        lower = std::clamp (lower, 1, 15);
        upper = std::clamp (upper, 1, 15);
        if (mode == MpeMode::both) // two masters leave 14 channels; the upper zone gets what it asks for first
        {
            upper = std::min (upper, 13);
            lower = std::min (lower, 14 - upper);
        }
        for (int c = 1; c <= kNumMidiChannels; ++c)
        {
            master[c - 1] = 0;
            if ((mode == MpeMode::lower || mode == MpeMode::both) && c >= 2 && c <= 1 + lower) master[c - 1] = 1;
            if ((mode == MpeMode::upper || mode == MpeMode::both) && c <= 15 && c >= 16 - upper) master[c - 1] = 16;
        }
    }
    /** 0 for a channel that is not a member of any zone. */
    int masterOf (int channel) const noexcept { return channel >= 1 && channel <= kNumMidiChannels ? master[channel - 1] : 0; }
    /** Does a message on `from` apply to notes on `channel`? */
    bool reaches (int from, int channel) const noexcept { return from == channel || masterOf (channel) == from; }

private:
    int master[kNumMidiChannels] {};
};
}
