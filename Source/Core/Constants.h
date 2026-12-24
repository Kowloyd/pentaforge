#pragma once

namespace penta
{
constexpr int kMaxVoices = 16;
constexpr int kNumLayers = 2;
constexpr int kNumOscs = 3;
constexpr int kNumLinks = 3;
constexpr int kNumModSlots = 40;
constexpr int kNumFilters = 3;
constexpr int kNumEnvelopes = 6;      // the first shapes the volume
constexpr int kNumLfos = 6;
constexpr int kNumSteps = 32;         // of a sequence
constexpr int kNumLanes = 4;          // of automation in a sequence
constexpr int kMaxUnison = 8;
constexpr int kChunkSize = 32;        // longest stretch rendered between control updates
constexpr int kMaxOversampling = 4;
constexpr int kNumMidiChannels = 16;
constexpr int kUnisonBudget = 240;    // oscillator copies x oversampling, for the whole instrument
constexpr int kMaxGrains = 24;        // sounding at once in one oscillator of one voice
constexpr int kGrainBudget = 384;     // grains x oversampling, for the whole instrument
constexpr int kNumOperators = 6;
constexpr int kMaxModes = 48;         // resonances in one oscillator of one voice
constexpr int kModeBudget = 1536;     // modes x oversampling, for the whole instrument
constexpr float kVoiceGain = 0.2f;    // headroom, so chords do not clip straight away
constexpr float kMinCutoffHz = 20.0f;
constexpr float kMaxCutoffHz = 20000.0f;
constexpr float kSilenceDb = -60.0f;  // volumes at their minimum mean "off"

enum class Wave { sine, triangle, saw, pulse };
enum class Shaper { off, fold, saturate, clip };
enum class Output { filter, direct };
enum class LinkMode { off, fm, pm, ring, sync, cross, feed };
enum class Warp { off, bend, formant };
enum class GrainMode { grains, sampler };
enum class GrainWindow { hann, triangle, gauss, flat };
enum class GrainStereo { random, alternate };
enum class GrainSync { off, quarter, eighth, eighthTriplet, sixteenth, sixteenthTriplet, thirtySecond };
enum class ResonatorModel { string, bar, plate, membrane, bell, modal };
enum class Exciter { strike, pluck, mallet, noise, bow, input };
enum class FmWave { sine, triangle, saw, square, half, twice, wavetable, sample };
enum class FmLink { pm, fm, am, ring };
enum class LfoShape { sine, triangle, saw, square, sampleHold, reverseSaw, random, smoothRandom, drawn };
enum class FilterModel { lowPass12, lowPass24, highPass12, bandPass12, lowPass36, highPass24, notch, comb, formant, ladder, stateVariable, sem, diode, off };
enum class FilterRouting { serial, parallel, split, join }; // split: 1 > (2 + 3), join: (1 + 2) > 3
/** Step lengths of arpeggiator and sequencer in quarter notes. */
constexpr int kNumStepLengths = 12;
constexpr double kStepBeats[kNumStepLengths] { 4, 2, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.375, 0.25, 1.0 / 6, 0.125, 1.0 / 12 };
constexpr int kNumFxSlots = 5;        // in each layer, and as many again for the whole instrument
constexpr int kNumFxControls = 6;
enum class FxType { off, reverb, room, hall, plate, shimmer, warpReverb, stereoDelay, pingPong, tapeDelay, grainDelay, chorus, phaser, flanger,
                    distortion, saturation, bitCrusher, frequencyShifter, ringModulator, spectral, comb, imager, compressor, eq };
constexpr int kNumFxTypes = 24;
enum class FxStereo { stereo, middle, sides, left, right }; // which part of the sound a slot works on
enum class ArpMode { up, down, upDown, random, asPlayed, chord };
enum class ArpVelocity { played, accent2, accent3, accent4, rise, fall, random };
enum class Latch { off, hold, latch };
enum class SeqMode { off, lanes, notes };
enum class SeqDirection { forward, backward, pingPong, random };
enum class Polarity { source, unipolar, bipolar };

/** Lengths of a synchronised LFO cycle in quarter notes; the first entry means "not synchronised". */
constexpr int kNumLfoSyncs = 17;
constexpr double kLfoBeats[kNumLfoSyncs] { 0, 16, 8, 4, 3, 2, 4.0 / 3, 1.5, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.375, 0.25, 1.0 / 6, 0.125 };

/** Which oscillator drives which: link 0 is 1>2, link 1 is 2>3, link 2 is 1>3. */
struct Link { int from, to; };
constexpr Link kLinks[kNumLinks] { { 0, 1 }, { 1, 2 }, { 0, 2 } };
}
