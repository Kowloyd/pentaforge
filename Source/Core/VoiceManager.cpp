#include "VoiceManager.h"

namespace penta
{
void VoiceManager::prepare (double rate)
{
    sampleRate = rate;
    for (auto& v : voices) v.prepare (rate);
    reset();
}

void VoiceManager::reset() noexcept
{
    for (auto& v : voices) v.reset();
    channels = {};
    counter = 0;
}

void VoiceManager::setVoices (int a, int b) noexcept
{
    if (last[0] == a && last[1] == a + b) return;
    first[0] = 0; last[0] = first[1] = a; last[1] = a + b;
    for (int i = 0; i < kMaxVoices; ++i) // notes that lost their place ring out
    {
        auto& v = voices[(size_t) i];
        const int l = v.getNote().layer;
        if (v.isHeld() && (i < first[l] || i >= last[l])) v.noteOff();
    }
}

void VoiceManager::setMpe (MpeMode mode, int lower, int upper, float bendRange) noexcept
{
    mpeBend = bendRange;
    if (mode == mpeMode && lower == mpeLower && upper == mpeUpper) return;
    mpeMode = mode;
    mpeLower = lower;
    mpeUpper = upper;
    zones.set (mode, lower, upper);
}

void VoiceManager::noteOn (const Voice::Note& note) noexcept
{
    const int layer = note.layer, key = note.key, ch = juce::jlimit (1, kNumMidiChannels, note.channel);
    if (zones.masterOf (ch) != 0 && note.id == 0) channels[index (ch)].settle(); // its bend arrived before it
    if (first[layer] >= last[layer]) return;
    for (auto& v : voices)
        if (v.getNote().layer == layer && v.matches (key, ch) && ! v.isReleasing())
            v.noteOff();

    // Free voice, else the quietest one in release, else the oldest note.
    Voice* chosen = nullptr;
    Voice* quietest = nullptr;
    Voice* oldest = nullptr;
    for (int i = first[layer]; i < last[layer] && chosen == nullptr; ++i)
    {
        auto& v = voices[(size_t) i];
        if (! v.isActive()) chosen = &v;
        if (v.isReleasing() && (quietest == nullptr || v.getLevel() < quietest->getLevel())) quietest = &v;
        if (oldest == nullptr || v.getOrder() < oldest->getOrder()) oldest = &v;
    }
    if (chosen == nullptr) chosen = quietest != nullptr ? quietest : oldest;
    auto n = note;
    n.channel = ch;
    chosen->start (n, ++counter);
}

void VoiceManager::stopGenerated (std::uint32_t id) noexcept
{
    for (auto& v : voices)
        if (v.isHeld() && v.getNote().id == id) v.noteOff();
}

void VoiceManager::noteOff (int key, int ch) noexcept
{
    for (auto& v : voices)
        if (v.isHeld() && ! v.sustained && v.getNote().id == 0 && v.matches (key, ch))
        {
            const int master = zones.masterOf (ch);
            if (master != 0) v.keepExpression (channels[index (ch)]);
            if (channels[index (ch)].sustain || (master != 0 && channels[index (master)].sustain)) v.sustained = true;
            else                              v.noteOff();
        }
}

void VoiceManager::setSustain (int ch, bool down) noexcept
{
    channels[index (ch)].sustain = down;
    if (! down)
        for (auto& v : voices)
            if (v.sustained && zones.reaches (ch, v.getNote().channel))
                v.noteOff();
}

void VoiceManager::setPolyPressure (int key, int ch, float p) noexcept
{
    for (auto& v : voices)
        if (v.matches (key, ch)) v.setPressure (p);
}

void VoiceManager::releaseAll (int ch) noexcept
{
    for (auto& v : voices)
        if (v.isHeld() && (ch == 0 || zones.reaches (ch, v.getNote().channel))) v.noteOff();
}

void VoiceManager::silenceAll (int ch) noexcept
{
    for (auto& v : voices)
        if (ch == 0 || zones.reaches (ch, v.getNote().channel)) v.reset();
}

void VoiceManager::render (const LayerContext* layers, float tuning, float bendRange, float (&left)[kNumLayers][kChunkSize], float (&right)[kNumLayers][kChunkSize], int n) noexcept
{
    const auto a = static_cast<float> (1.0 - std::exp (-n / (0.004 * sampleRate)));
    const auto glide = [a] (float& from, float& to, float target) { from = to; to += a * (target - to); };
    for (auto& c : channels)
    {
        glide (c.bendStart, c.bendEnd, c.bend);
        glide (c.wheelStart, c.wheelEnd, c.wheel);
        glide (c.pressureStart, c.pressureEnd, c.pressure);
        glide (c.slideStart, c.slideEnd, c.slide);
        glide (c.expressionStart, c.expressionEnd, c.expression);
    }

    int load = 0, grainsLeft = kGrainBudget, modesLeft = kModeBudget;
    for (auto& v : voices) { load += v.getUnisonLoad(); grainsLeft -= v.getGrainLoad(); modesLeft -= v.getModeLoad(); }
    for (auto& v : voices)
        if (v.isActive())
        {
            const int own = v.getUnisonLoad();
            v.render ({ layers, channels.data(), tuning, bendRange, &zones, mpeBend, juce::jmax (0, kUnisonBudget - (load - own)), left, right, n, tempo, &grainsLeft, &modesLeft });
            load += v.getUnisonLoad() - own;
        }
}

const Voice* VoiceManager::newest (int layer) const noexcept
{
    const Voice* found = nullptr;
    for (auto& v : voices)
        if (v.isSounding() && v.getNote().layer == layer && (found == nullptr || v.getOrder() > found->getOrder())) found = &v;
    return found;
}

float VoiceManager::getLfo (int layer, int i) const noexcept
{
    const auto* v = newest (layer);
    return v != nullptr ? v->getLfo (i) : 0.0f;
}

int VoiceManager::countActive() const noexcept
{
    int n = 0;
    for (auto& v : voices) n += v.isActive() ? 1 : 0;
    return n;
}

bool VoiceManager::isNoteHeld (int key) const noexcept
{
    for (auto& v : voices)
        if (v.isHeld() && v.getNote().key == key) return true;
    return false;
}
}
