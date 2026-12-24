#include "WavetableTools.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

namespace penta::tools
{
using namespace juce;
using Frame = Wavetable::Frame;

namespace
{
constexpr float kTau = MathConstants<float>::twoPi;
int orderOf (int size) { int b = 0; while ((1 << b) < size) ++b; return b; }
Frame blend (const Frame& a, const Frame& b, float t)
{
    Frame f (a.size());
    for (size_t i = 0; i < f.size(); ++i) f[i] = a[i] + t * (b[i] - a[i]);
    return f;
}
float wrapped (float p) { return p - kTau * std::round (p / kTau); }
}

Spectrum toSpectrum (const Frame& f)
{
    const int n = (int) f.size();
    std::vector<float> d ((size_t) n * 2, 0.0f);
    std::copy (f.begin(), f.end(), d.begin());
    dsp::FFT (orderOf (n)).performRealOnlyForwardTransform (d.data());
    Spectrum s (n / 2);
    for (int h = 1; h < n / 2; ++h)
    {
        const std::complex<float> c (d[(size_t) (2 * h)], d[(size_t) (2 * h + 1)]);
        s.magnitude[(size_t) h] = 2.0f * std::abs (c) / (float) n;
        s.phase[(size_t) h] = wrapped (std::arg (c) + 0.25f * kTau); // relative to a sine
    }
    return s;
}

Frame fromSpectrum (const Spectrum& s, int n)
{
    std::vector<float> d ((size_t) n * 2, 0.0f);
    for (int h = 1; h < jmin (n / 2, (int) s.magnitude.size()); ++h)
    {
        const auto c = std::polar (0.5f * (float) n * std::abs (s.magnitude[(size_t) h]), s.phase[(size_t) h] - 0.25f * kTau);
        d[(size_t) (2 * h)] = d[(size_t) (2 * (n - h))] = c.real();
        d[(size_t) (2 * h + 1)] = c.imag();
        d[(size_t) (2 * (n - h) + 1)] = -c.imag();
    }
    dsp::FFT (orderOf (n)).performRealOnlyInverseTransform (d.data());
    return { d.begin(), d.begin() + n };
}

void removeDC (Frame& f)
{
    double sum = 0; for (float x : f) sum += x;
    const auto mean = (float) (sum / (double) f.size());
    for (auto& x : f) x -= mean;
}
void normalise (Frame& f)
{
    float top = 0; for (float x : f) top = jmax (top, std::abs (x));
    if (top > 1.0e-5f) for (auto& x : f) x /= top;
}
void smooth (Frame& f)
{
    const Frame old (f);
    const size_t n = f.size(), step = n / 256;
    for (size_t i = 0; i < n; ++i) // the same strength at every resolution
        f[i] = 0.25f * old[(i + n - step) % n] + 0.5f * old[i] + 0.25f * old[(i + step) % n];
}
Frame resized (const Frame& f, int size)
{
    if ((int) f.size() == size) return f;
    float mean = 0; for (float x : f) mean += x / (float) f.size();
    auto out = fromSpectrum (toSpectrum (f), size);
    for (auto& x : out) x += mean;
    return out;
}
Frame alignedPhases (const Frame& f)
{
    auto s = toSpectrum (f);
    std::fill (s.phase.begin(), s.phase.end(), 0.0f);
    auto out = fromSpectrum (s, (int) f.size());
    normalise (out);
    return out;
}
Frame fromFormula (const Formula& formula, int size, float y)
{
    Frame f ((size_t) size);
    for (int i = 0; i < size; ++i) f[(size_t) i] = formula.evaluate ((float) i / (float) size, y);
    removeDC (f);
    float top = 0; for (float x : f) top = jmax (top, std::abs (x));
    if (top > 1.0f) for (auto& x : f) x /= top; // quiet formulas keep their level, loud ones are brought into range
    return f;
}

//==============================================================================
std::shared_ptr<Wavetable> edited (const Wavetable& t)
{
    auto e = std::make_shared<Wavetable> (t);
    e->factoryIndex = -1;
    return e;
}
WavetablePtr withFrame (const Wavetable& t, int i, Frame f)
{
    auto e = edited (t);
    e->frames[(size_t) i] = Wavetable::share (std::move (f));
    return e;
}
WavetablePtr withFrameCount (const Wavetable& t, int count)
{
    auto e = edited (t);
    e->frames.clear();
    for (int i = 0; i < count; ++i)
    {
        const float place = count > 1 ? (float) i * (float) (t.numFrames() - 1) / (float) (count - 1) : 0.0f;
        const int a = (int) place; const float mix = place - (float) a;
        if (mix < 1.0e-4f) e->frames.push_back (t.frames[(size_t) a]);
        else               e->frames.push_back (Wavetable::share (blend (t.frame (a), t.frame (a + 1), mix)));
    }
    return e;
}
WavetablePtr withFrameSize (const Wavetable& t, int size)
{
    if (t.frameSize == size) return std::make_shared<Wavetable> (t);
    auto e = edited (t);
    e->frameSize = size;
    for (auto& f : e->frames) f = Wavetable::share (resized (*f, size));
    return e;
}
WavetablePtr withInserted (const Wavetable& t, int i)
{
    if (t.numFrames() >= Wavetable::kMaxFrames) return nullptr;
    auto e = edited (t);
    e->frames.insert (e->frames.begin() + i + 1, t.frames[(size_t) i]);
    return e;
}
WavetablePtr withRemoved (const Wavetable& t, int i)
{
    if (t.numFrames() <= 1) return nullptr;
    auto e = edited (t);
    e->frames.erase (e->frames.begin() + i);
    return e;
}
WavetablePtr withMorph (const Wavetable& t, int from, int to, Morph kind)
{
    if (from > to) std::swap (from, to);
    if (to - from < 2) return nullptr;
    auto e = edited (t);
    const auto a = toSpectrum (t.frame (from)), b = toSpectrum (t.frame (to));
    for (int i = from + 1; i < to; ++i)
    {
        const float m = (float) (i - from) / (float) (to - from);
        if (kind == Morph::crossfade) { e->frames[(size_t) i] = Wavetable::share (blend (t.frame (from), t.frame (to), m)); continue; }
        Spectrum s ((int) a.magnitude.size());
        for (size_t h = 1; h < s.magnitude.size(); ++h) // each harmonic turns the short way round, so none cancels out
        {
            const float ma = a.magnitude[h], mb = b.magnitude[h];
            const float pa = ma > 1.0e-6f ? a.phase[h] : b.phase[h], pb = mb > 1.0e-6f ? b.phase[h] : a.phase[h];
            s.magnitude[h] = ma + m * (mb - ma);
            s.phase[h] = pa + m * wrapped (pb - pa);
        }
        e->frames[(size_t) i] = Wavetable::share (fromSpectrum (s, t.frameSize));
    }
    return e;
}

//==============================================================================
WavetablePtr fromCycles (const String& name, const std::vector<float>& audio, int length)
{
    auto t = std::make_shared<Wavetable>();
    t->name = name;
    t->frameSize = jlimit (Wavetable::kMinSize, Wavetable::kMaxSize, nextPowerOfTwo (length));
    const int count = jlimit (1, Wavetable::kMaxFrames, (int) audio.size() / length);
    float top = 0;
    for (int f = 0; f < count; ++f)
    {
        Frame frame ((size_t) t->frameSize);
        for (int i = 0; i < t->frameSize; ++i)
        {
            const double p = (double) i * length / t->frameSize; const int a = (int) p; // plain copy when the lengths match
            const float x0 = (size_t) (f * length + a) < audio.size() ? audio[(size_t) (f * length + a)] : 0.0f;
            const float x1 = (size_t) (f * length + (a + 1) % length) < audio.size() ? audio[(size_t) (f * length + (a + 1) % length)] : 0.0f;
            frame[(size_t) i] = x0 + (float) (p - a) * (x1 - x0);
            top = jmax (top, std::abs (frame[(size_t) i]));
        }
        t->frames.push_back (Wavetable::share (std::move (frame)));
    }
    if (top > 1.0f)
        for (auto& f : t->frames) { Frame g (*f); for (auto& x : g) x /= top; f = Wavetable::share (std::move (g)); }
    return t;
}

double detectPitch (const float* x, int length, double rate)
{
    // YIN: the first lag at which the signal nearly repeats itself.
    const int longest = jmin (length / 2, (int) (rate / 30.0)), shortest = jmax (2, (int) (rate / 2000.0));
    if (longest <= shortest + 2) return 0.0;
    std::vector<double> d ((size_t) longest + 1, 1.0);
    double running = 0, energy = 0;
    const int window = length - longest;
    for (int i = 0; i < window; ++i) energy += (double) x[i] * x[i];
    if (energy / window < 1.0e-7) return 0.0;
    for (int lag = 1; lag <= longest; ++lag)
    {
        double sum = 0;
        for (int i = 0; i < window; ++i) { const double e = (double) x[i] - x[i + lag]; sum += e * e; }
        running += sum;
        d[(size_t) lag] = running > 0 ? sum * lag / running : 1.0;
    }
    for (int lag = shortest; lag < longest; ++lag)
        if (d[(size_t) lag] < 0.15)
        {
            while (lag + 1 < longest && d[(size_t) lag + 1] < d[(size_t) lag]) ++lag;
            const double a = d[(size_t) lag - 1], b = d[(size_t) lag], c = d[(size_t) lag + 1], bend = a - 2 * b + c;
            return rate / (lag + (bend > 1.0e-12 ? 0.5 * (a - c) / bend : 0.0));
        }
    return 0.0;
}

WavetablePtr resynthesise (const String& name, const std::vector<float>& audio, double rate, int numFrames)
{
    const int length = (int) audio.size(), probe = jmin (length, (int) (rate * 0.1));
    if (probe < (int) (rate * 0.01)) return nullptr;

    // Pitch along the sound, then gaps filled from the nearest place that has one.
    const int places = jlimit (1, 64, length / jmax (1, probe / 2));
    std::vector<double> pitch ((size_t) places, 0.0);
    std::vector<double> found;
    for (int i = 0; i < places; ++i)
    {
        const int at = places > 1 ? (int) ((double) (length - probe) * i / (places - 1)) : 0;
        pitch[(size_t) i] = detectPitch (audio.data() + at, probe, rate);
        if (pitch[(size_t) i] > 0) found.push_back (pitch[(size_t) i]);
    }
    if (found.empty()) return nullptr;
    std::sort (found.begin(), found.end());
    const double typical = found[found.size() / 2];
    for (auto& p : pitch) if (p < typical * 0.6 || p > typical * 1.7) p = 0; // octave slips
    for (int i = 0; i < places; ++i)
        for (int away = 0; pitch[(size_t) i] <= 0 && away < places; ++away)
        {
            if (i - away >= 0 && pitch[(size_t) (i - away)] > 0) pitch[(size_t) i] = pitch[(size_t) (i - away)];
            else if (i + away < places && pitch[(size_t) (i + away)] > 0) pitch[(size_t) i] = pitch[(size_t) (i + away)];
        }

    auto t = std::make_shared<Wavetable>();
    t->name = name;
    t->frameSize = Wavetable::kMaxSize;
    std::vector<Frame> frames;
    float top = 0;
    for (int f = 0; f < numFrames; ++f)
    {
        const double along = numFrames > 1 ? (double) f / (numFrames - 1) : 0.0;
        const double f0 = pitch[(size_t) roundToInt (along * (places - 1))];
        const int span = jmin (length, (int) std::ceil (6.0 * rate / f0)); // six periods separate neighbouring harmonics well
        const int start = (int) (along * (length - span));

        std::vector<float> windowed ((size_t) span);
        double weight = 0;
        for (int i = 0; i < span; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * (i + 0.5) / span);
            windowed[(size_t) i] = (float) (audio[(size_t) (start + i)] * w);
            weight += w;
        }
        Spectrum s (t->frameSize / 2);
        const int highest = jmin (t->frameSize / 2 - 1, (int) (0.48 * rate / f0), 512);
        double reference = 0;
        for (int h = 1; h <= highest; ++h)
        {
            const auto turn = std::polar (1.0, -MathConstants<double>::twoPi * f0 * h / rate);
            std::complex<double> spin (1.0, 0.0), sum (0.0, 0.0);
            for (int i = 0; i < span; ++i) { sum += (double) windowed[(size_t) i] * spin; spin *= turn; }
            const double angle = std::arg (sum) + MathConstants<double>::halfPi;
            if (h == 1) reference = angle;
            s.magnitude[(size_t) h] = (float) (2.0 * std::abs (sum) / weight);
            s.phase[(size_t) h] = wrapped ((float) std::remainder (angle - h * reference, MathConstants<double>::twoPi)); // every frame starts with its fundamental
        }
        frames.push_back (fromSpectrum (s, t->frameSize));
        for (float x : frames.back()) top = jmax (top, std::abs (x));
    }
    if (top < 1.0e-5f) return nullptr;
    for (auto& f : frames)
    {
        for (auto& x : f) x /= top; // one gain for all, so the loudness contour survives
        t->frames.push_back (Wavetable::share (std::move (f)));
    }
    return t;
}

//==============================================================================
String readAudio (const File& file, Audio& out)
{
    AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) return "This file could not be read as WAV or AIFF";
    if (reader->lengthInSamples < 16) return "This file has no audio in it";
    const int length = (int) jmin ((int64) (reader->sampleRate * 60.0), reader->lengthInSamples); // one minute is plenty for a table
    AudioBuffer<float> b ((int) jmin (2u, reader->numChannels), length);
    if (! reader->read (&b, 0, length, 0, true, b.getNumChannels() > 1)) return "This file is damaged";
    out.samples.assign (b.getReadPointer (0), b.getReadPointer (0) + length);
    if (b.getNumChannels() > 1) for (int i = 0; i < length; ++i) out.samples[(size_t) i] = 0.5f * (out.samples[(size_t) i] + b.getSample (1, i));
    for (auto& x : out.samples) if (! std::isfinite (x)) x = 0.0f;
    out.sampleRate = reader->sampleRate;
    out.cycleLength = 0;

    // Many wavetable files carry a "clm " chunk that names the cycle length: "<!>2048 ..."
    FileInputStream in (file);
    if (in.openedOk() && in.readInt() == (int) ByteOrder::littleEndianInt ("RIFF"))
    {
        in.setPosition (12);
        while (! in.isExhausted())
        {
            const auto id = (uint32) in.readInt(); const auto size = (uint32) in.readInt();
            const auto next = in.getPosition() + (int64) size + (size & 1);
            if (id == ByteOrder::littleEndianInt ("clm ") && size >= 7)
            {
                MemoryBlock text; in.readIntoMemoryBlock (text, 7);
                const int n = String::fromUTF8 ((const char*) text.getData() + 3, 4).getIntValue();
                if (n >= Wavetable::kMinSize && n <= Wavetable::kMaxSize) out.cycleLength = n;
                break;
            }
            if (next <= in.getPosition() - 1 || ! in.setPosition (next)) break;
        }
    }
    return {};
}

WavetablePtr importAudio (const String& name, const Audio& a, String& how)
{
    const int length = (int) a.samples.size();
    const auto cycles = [&] (int n) { auto t = fromCycles (name, a.samples, n); how = "Read " + String (t->numFrames()) + " frames of " + String (n) + " samples"; return t; };
    if (a.cycleLength > 0) return cycles (a.cycleLength);
    for (int n : { 2048, 1024, 512, 256 })
        if (length % n == 0 && length / n <= Wavetable::kMaxFrames && (length / n >= 4 || length == n)) return cycles (n);
    if (auto t = resynthesise (name, a.samples, a.sampleRate, 64)) { how = "Rebuilt 64 frames from the harmonics of the recording"; return t; }
    if (length <= 4096) return cycles (length);
    how = "No clear pitch was found in this recording";
    return nullptr;
}

String writeWav (const Wavetable& t, const File& file)
{
    constexpr int size = Wavetable::kMaxSize;
    MemoryOutputStream body;
    body.write ("WAVE", 4);
    body.write ("fmt ", 4); body.writeInt (16); body.writeShort (3); body.writeShort (1); // 32-bit float, mono
    body.writeInt (44100); body.writeInt (44100 * 4); body.writeShort (4); body.writeShort (32);
    const String mark ("<!>2048 00000000 wavetable (Pentaforge)");
    const int padded = mark.length() + (mark.length() & 1);
    body.write ("clm ", 4); body.writeInt (padded); body.write (mark.toRawUTF8(), (size_t) mark.length()); if (padded > mark.length()) body.writeByte (0);
    body.write ("data", 4); body.writeInt (t.numFrames() * size * 4);
    for (auto& f : t.frames) for (float x : resized (*f, size)) body.writeFloat (x);

    if (! file.getParentDirectory().createDirectory()) return "The folder could not be created";
    TemporaryFile temp (file); // the old file survives if anything goes wrong
    {
        FileOutputStream out (temp.getFile());
        if (! out.openedOk() || ! out.write ("RIFF", 4) || ! out.writeInt ((int) body.getDataSize()) || ! out.write (body.getData(), body.getDataSize())) return "The file could not be written";
        out.flush();
        if (out.getStatus().failed()) return "The file could not be written: " + out.getStatus().getErrorMessage();
    }
    return temp.overwriteTargetFileWithTemporary() ? String() : String ("The file could not be replaced");
}

File userFolder() { return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (SystemStats::getOperatingSystemType() & SystemStats::MacOSX ? "Application Support/Pentaforge/Wavetables" : "Pentaforge/Wavetables"); }
Array<File> userFiles()
{
    auto files = userFolder().findChildFiles (File::findFiles, false, "*.wav");
    files.sort();
    return files;
}
}
