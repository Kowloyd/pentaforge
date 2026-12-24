#include "SampleLibrary.h"
#include "FactorySamples.h"
#include "SampleStore.h"
#include "../Utilities/Decimator.h"
#include "../WavetableEditor/WavetableTools.h"
#include <algorithm>
#include <juce_audio_formats/juce_audio_formats.h>

namespace penta
{
using namespace juce;

namespace
{
constexpr int kLevels = 5; // four octaves up without aliasing

/** The same sound at half the sample rate, exactly in time with the original. */
std::vector<float> halved (const std::vector<float>& in)
{
    using Filter = HalfBand<24>;
    constexpr int delay = (Filter::kTaps - 1) / 2;      // 47 input samples
    constexpr int skip = (delay - 1) / 2;               // 23 output samples, since output j is centred on input 2j - 46
    const auto wanted = static_cast<int> (in.size() + 1) / 2;
    std::vector<float> padded (static_cast<size_t> (2 * (wanted + skip)), 0.0f);
    std::copy (in.begin(), in.end(), padded.begin());
    std::vector<float> out (static_cast<size_t> (wanted + skip));
    Filter filter;
    filter.reset();
    filter.process (padded.data(), out.data(), wanted + skip);
    out.erase (out.begin(), out.begin() + skip);
    return out;
}

SampleAudioPtr placeholder (const String& path, const String& name, const String& fingerprint)
{
    auto a = std::make_shared<SampleAudio>();
    a->path = path;
    a->name = name;
    a->fingerprint = fingerprint;
    return a;
}

struct CacheEntry { String key; std::weak_ptr<const SampleAudio> audio; };
CriticalSection& cacheLock()          { static CriticalSection l; return l; }
std::vector<CacheEntry>& cache()      { static std::vector<CacheEntry> c; return c; }

/** A free name in a folder, or the existing file if it holds the same thing. */
File placeFor (const File& directory, const String& name, const String& fingerprint)
{
    auto target = directory.getChildFile (File::createLegalFileName (name));
    for (int n = 2; target.existsAsFile() && SampleLibrary::fingerprintOf (target) != fingerprint; ++n)
        target = directory.getChildFile (File::createLegalFileName (File::createFileWithoutCheckingPath (name).getFileNameWithoutExtension() + " " + String (n)
                                                                    + name.fromLastOccurrenceOf (".", true, false)));
    return target;
}
}

File SampleLibrary::folder() { return tools::userFolder().getSiblingFile ("Samples"); }
bool SampleLibrary::isAudioFile (const File& f) { return f.hasFileExtension ("wav;aif;aiff"); }

String SampleLibrary::fingerprintOf (const File& file)
{
    FileInputStream in (file);
    if (! in.openedOk()) return {};
    uint64 hash = 14695981039346656037ull; // FNV-1a over the whole file
    HeapBlock<uint8> buffer (65536);
    for (;;)
    {
        const int n = in.read (buffer.getData(), 65536);
        if (n <= 0) break;
        for (int i = 0; i < n; ++i) hash = (hash ^ buffer[i]) * 1099511628211ull;
    }
    return String::toHexString (static_cast<int64> (hash));
}

SampleAudioPtr SampleLibrary::load (const File& file, String& problem)
{
    problem.clear();
    if (! file.existsAsFile()) { problem = "\"" + file.getFileName() + "\" was not found"; return nullptr; }
    const auto key = file.getFullPathName() + "|" + String (file.getLastModificationTime().toMilliseconds()) + "|" + String (file.getSize());
    {
        const ScopedLock s (cacheLock());
        auto& c = cache();
        c.erase (std::remove_if (c.begin(), c.end(), [] (const CacheEntry& e) { return e.audio.expired(); }), c.end());
        for (auto& e : c) if (e.key == key) if (auto a = e.audio.lock()) return a;
    }

    AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->numChannels == 0 || reader->sampleRate <= 0.0) { problem = "\"" + file.getFileName() + "\" could not be read as WAV or AIFF"; return nullptr; }
    if (reader->lengthInSamples < 64) { problem = "\"" + file.getFileName() + "\" is too short"; return nullptr; }
    if (static_cast<double> (reader->lengthInSamples) > kMaxSeconds * reader->sampleRate)
    {
        problem = "\"" + file.getFileName() + "\" is longer than " + String (roundToInt (kMaxSeconds / 60.0)) + " minutes";
        return nullptr;
    }

    auto a = std::make_shared<SampleAudio>();
    a->name = file.getFileName();
    a->path = file.getFullPathName();
    a->sampleRate = reader->sampleRate;
    a->length = static_cast<int> (reader->lengthInSamples);
    a->numChannels = reader->numChannels > 1 ? 2 : 1;
    AudioBuffer<float> b (a->numChannels, a->length);
    if (! reader->read (&b, 0, a->length, 0, true, a->numChannels > 1)) { problem = "\"" + file.getFileName() + "\" is damaged"; return nullptr; }

    a->levels.resize (kLevels);
    for (int c = 0; c < a->numChannels; ++c)
    {
        auto& first = a->levels[0].channel[c];
        first.assign (b.getReadPointer (c), b.getReadPointer (c) + a->length);
        for (auto& x : first) if (! std::isfinite (x)) x = 0.0f;
        for (size_t l = 1; l < static_cast<size_t> (kLevels); ++l) a->levels[l].channel[c] = halved (a->levels[l - 1].channel[c]);
    }

    const auto& meta = reader->metadataValues;
    if (meta.containsKey ("MidiUnityNote")) a->metaRoot = jlimit (0, 127, meta["MidiUnityNote"].getIntValue());
    if (meta["NumSampleLoops"].getIntValue() > 0)
    {
        a->metaLoopStart = jlimit (0, a->length, meta["Loop0Start"].getIntValue());
        a->metaLoopEnd = jlimit (0, a->length, meta["Loop0End"].getIntValue() + 1); // the file names the last frame played
    }
    a->fingerprint = fingerprintOf (file);

    const ScopedLock s (cacheLock());
    cache().push_back ({ key, a });
    return a;
}

SampleAudioPtr SampleLibrary::find (const String& path, const String& name, const String& fingerprint, StringArray& problems)
{
    if (auto built = FactorySamples::find (path)) return built;
    String ignored;
    Array<File> places;
    if (File::isAbsolutePath (path)) places.add (File (path)); // a path from another system may not even be valid here
    if (name.isNotEmpty()) places.add (folder().getChildFile (File::createLegalFileName (name)));

    SampleAudioPtr changed;
    for (auto& f : places)
        if (auto a = load (f, ignored))
        {
            if (fingerprint.isEmpty() || a->fingerprint == fingerprint) return a;
            if (changed == nullptr) changed = a;
        }

    // Collected under another name, or inside a package folder
    if (name.isNotEmpty() && fingerprint.isNotEmpty())
        for (auto& f : folder().findChildFiles (File::findFiles, true, "*" + name.fromLastOccurrenceOf (".", true, false)))
            if (fingerprintOf (f) == fingerprint)
                if (auto a = load (f, ignored)) return a;

    if (changed != nullptr)
    {
        problems.add ("Sample \"" + name + "\" has changed since this project was saved");
        return changed;
    }
    problems.add ("Sample \"" + name + "\" is missing. It was at " + path + ". Use LOCATE on the GRANULAR page to find it.");
    return placeholder (path, name, fingerprint);
}

//==============================================================================
SampleZone SampleLibrary::wholeZone (SampleAudioPtr a)
{
    SampleZone z;
    z.audio = std::move (a);
    z.end = z.audio->length;
    z.loopEnd = z.audio->length;
    if (z.audio->metaLoopEnd - z.audio->metaLoopStart >= 32)
    {
        z.loop = true;
        z.loopStart = z.audio->metaLoopStart;
        z.loopEnd = z.audio->metaLoopEnd;
    }
    if (z.audio->metaRoot >= 0) z.root = z.audio->metaRoot;
    z.repair();
    return z;
}

bool SampleLibrary::detectRoot (SampleZone& z)
{
    if (z.audio == nullptr || z.audio->missing()) return false;
    const auto& data = z.audio->levels[0].channel[0];
    const int probe = jmin (z.end - z.start, static_cast<int> (z.audio->sampleRate * 0.12));
    std::vector<double> found;
    for (int i = 1; i <= 8; ++i) // eight places; the attack and the far end are left out
    {
        const int at = z.start + static_cast<int> (static_cast<double> (z.end - z.start - probe) * i / 10.0);
        const double hz = tools::detectPitch (data.data() + at, probe, z.audio->sampleRate);
        if (hz > 0.0) found.push_back (hz);
    }
    if (found.size() < 3) return false;
    std::sort (found.begin(), found.end());
    const double note = 69.0 + 12.0 * std::log2 (found[found.size() / 2] / 440.0);
    const int nearest = roundToInt (note);
    if (nearest < 0 || nearest > 127) return false;
    z.root = nearest;
    z.tune = static_cast<float> ((nearest - note) * 100.0); // corrects a sample that is slightly out of tune
    return true;
}

std::vector<SampleZone> SampleLibrary::autoMapped (std::vector<SampleZone> zones)
{
    std::stable_sort (zones.begin(), zones.end(), [] (const SampleZone& a, const SampleZone& b) { return a.root < b.root; });
    for (size_t i = 0; i < zones.size(); ++i)
    {
        zones[i].low = i == 0 ? 0 : zones[i - 1].high + 1;
        zones[i].high = i + 1 == zones.size() ? 127 : jmax (zones[i].low, (zones[i].root + zones[i + 1].root) / 2);
        zones[i].repair();
    }
    return zones;
}

namespace
{
std::vector<SampleZone> cut (const SampleZone& z, std::vector<int> borders, int firstKey)
{
    std::vector<SampleZone> out;
    borders.push_back (z.end);
    for (size_t i = 0; i + 1 < borders.size(); ++i)
    {
        const int noteKey = firstKey + static_cast<int> (i);
        if (noteKey > 127 || static_cast<int> (out.size()) >= SampleMap::kMaxZones) break;
        SampleZone s (z);
        s.start = borders[i];
        s.end = borders[i + 1];
        s.loop = false;
        s.loopStart = s.start;
        s.loopEnd = s.end;
        s.root = s.low = s.high = noteKey; // each key plays its piece at the original pitch
        s.repair();
        out.push_back (std::move (s));
    }
    return out;
}
}

std::vector<SampleZone> SampleLibrary::slicedEvenly (const SampleZone& z, int pieces, int firstKey)
{
    pieces = jlimit (1, jmax (1, (z.end - z.start) / 64), pieces);
    std::vector<int> borders;
    for (int i = 0; i < pieces; ++i) borders.push_back (z.start + static_cast<int> (static_cast<int64> (z.end - z.start) * i / pieces));
    return cut (z, borders, firstKey);
}

std::vector<SampleZone> SampleLibrary::slicedAtHits (const SampleZone& z, int firstKey)
{
    if (z.audio == nullptr || z.audio->missing()) return { z };
    const auto& data = z.audio->levels[0].channel[0];
    const int hop = jmax (16, static_cast<int> (z.audio->sampleRate * 0.005));
    std::vector<float> energy;
    for (int at = z.start; at + hop <= z.end; at += hop)
    {
        float sum = 0.0f;
        for (int i = 0; i < hop; ++i) { const float x = data[static_cast<size_t> (at + i)]; sum += x * x; }
        energy.push_back (std::sqrt (sum / static_cast<float> (hop)));
    }
    const float loudest = energy.empty() ? 0.0f : *std::max_element (energy.begin(), energy.end());
    std::vector<int> borders { z.start };
    int last = -12; // so a hit right at the beginning counts too
    for (size_t i = 4; i < energy.size(); ++i) // a hit: much louder than the last 20 ms, at least 60 ms after the previous one
    {
        const float before = (energy[i - 1] + energy[i - 2] + energy[i - 3] + energy[i - 4]) * 0.25f;
        if (energy[i] > 0.08f * loudest && energy[i] > 1.8f * before && static_cast<int> (i) - last >= 12)
        {
            borders.push_back (z.start + static_cast<int> (i) * hop);
            last = static_cast<int> (i);
        }
    }
    return cut (z, borders, firstKey);
}

//==============================================================================
SampleMapPtr SampleLibrary::collected (const SampleMap& m, StringArray& problems)
{
    std::vector<SampleZone> zones (m.zones);
    if (! folder().createDirectory()) { problems.add ("The sample folder could not be created"); return nullptr; }
    for (auto& z : zones)
    {
        if (z.audio->path.startsWith (FactorySamples::kPrefix)) continue; // part of the instrument
        const File source (File::isAbsolutePath (z.audio->path) ? File (z.audio->path) : File());
        if (z.audio->missing() || ! source.existsAsFile()) { problems.add ("\"" + z.audio->name + "\" is missing, so it was not copied"); continue; }
        if (source.isAChildOf (folder())) continue;
        const auto target = placeFor (folder(), z.audio->name, z.audio->fingerprint);
        if (! target.existsAsFile() && ! source.copyFileTo (target)) { problems.add ("\"" + z.audio->name + "\" could not be copied"); continue; }
        String problem;
        if (auto a = load (target, problem)) z.audio = a;
        else problems.add (problem);
    }
    return std::make_shared<const SampleMap> (std::move (zones));
}

SampleMapPtr SampleLibrary::relocated (const SampleMap& m, const File& where, int& found)
{
    found = 0;
    std::vector<SampleZone> zones (m.zones);
    for (auto& z : zones)
    {
        if (! z.audio->missing()) continue;
        auto files = where.findChildFiles (File::findFiles, true, File::createLegalFileName (z.audio->name));
        for (auto& f : files)
        {
            String problem;
            if (auto a = load (f, problem)) { z.audio = a; z.repair(); ++found; break; }
        }
    }
    return std::make_shared<const SampleMap> (std::move (zones));
}

String SampleLibrary::writePackage (const SampleMap& m, const File& file)
{
    ZipFile::Builder zip;
    auto tree = SampleStore::saveMap (m);
    StringArray fingerprints, names;
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        const auto& a = *m.zones[static_cast<size_t> (i)].audio;
        if (a.path.startsWith (FactorySamples::kPrefix)) continue; // every copy of the instrument has it
        const File source (File::isAbsolutePath (a.path) ? File (a.path) : File());
        if (a.missing() || ! source.existsAsFile()) return "\"" + a.name + "\" is missing, so nothing was packed";
        int index = fingerprints.indexOf (a.fingerprint);
        if (index < 0) // each file once, under a name of its own
        {
            index = fingerprints.size();
            auto stored = File::createLegalFileName (a.name);
            if (names.contains (stored, true)) stored = String (index + 1) + " " + stored;
            fingerprints.add (a.fingerprint);
            names.add (stored);
            zip.addFile (source, 6, stored);
        }
        tree.getChild (i).setProperty ("name", names[index], nullptr);
        tree.getChild (i).setProperty ("path", String(), nullptr); // private folders stay private
    }
    const auto xml = tree.toXmlString();
    zip.addEntry (std::make_unique<MemoryInputStream> (MemoryBlock (xml.toRawUTF8(), xml.getNumBytesAsUTF8())), 9, "map.xml", Time::getCurrentTime());

    TemporaryFile temp (file);
    {
        FileOutputStream out (temp.getFile());
        double progress = 0.0;
        if (! out.openedOk() || ! zip.writeToStream (out, &progress)) return "The package could not be written";
        out.flush();
        if (out.getStatus().failed()) return "The package could not be written: " + out.getStatus().getErrorMessage();
    }
    return temp.overwriteTargetFileWithTemporary() ? String() : String ("The package could not be replaced");
}

SampleMapPtr SampleLibrary::readPackage (const File& file, StringArray& problems)
{
    ZipFile zip (file);
    const auto readEntry = [&zip] (int index, MemoryBlock& data, int64 limit)
    {
        const auto* entry = zip.getEntry (index);
        if (entry == nullptr || entry->uncompressedSize <= 0 || entry->uncompressedSize > limit) return false;
        std::unique_ptr<InputStream> in (zip.createStreamForEntry (index));
        return in != nullptr && in->readIntoMemoryBlock (data, static_cast<ssize_t> (limit)) > 0;
    };
    MemoryBlock text;
    ValueTree tree;
    if (readEntry (zip.getIndexOfFileName ("map.xml"), text, 4 << 20)) tree = ValueTree::fromXml (text.toString());
    if (! tree.hasType ("Map") || tree.getNumChildren() == 0) { problems.add ("This is not a Pentaforge sample package"); return nullptr; }

    const auto directory = folder().getChildFile (File::createLegalFileName (file.getFileNameWithoutExtension()));
    if (! directory.createDirectory()) { problems.add ("The sample folder could not be created"); return nullptr; }
    StringArray unpacked, paths;
    for (int i = 0; i < jmin (tree.getNumChildren(), SampleMap::kMaxZones); ++i)
    {
        auto zone = tree.getChild (i);
        const auto stored = zone.getProperty ("name").toString();
        if (FactorySamples::find (zone.getProperty ("path").toString()) != nullptr) continue;
        const int known = unpacked.indexOf (stored);
        if (known >= 0) { zone.setProperty ("path", paths[known], nullptr); continue; }

        // Only a plain, legal file name is ever written, whatever the package claims.
        MemoryBlock data;
        const auto legal = File::createLegalFileName (stored);
        String path;
        if (legal.isNotEmpty() && isAudioFile (directory.getChildFile (legal)) && readEntry (zip.getIndexOfFileName (stored), data, static_cast<int64> (1) << 30))
        {
            const auto target = placeFor (directory, legal, zone.getProperty ("fingerprint").toString());
            if (target.existsAsFile() || target.replaceWithData (data.getData(), data.getSize())) path = target.getFullPathName();
        }
        if (path.isEmpty()) problems.add ("\"" + stored + "\" could not be unpacked");
        unpacked.add (stored);
        paths.add (path);
        zone.setProperty ("path", path, nullptr);
    }
    return SampleStore::loadMap (tree, problems);
}
}
