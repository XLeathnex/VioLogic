// ViolinMIDI core - whole octaves of everything played (2.2 beta, double-string mode).
//
// With two strings sounding the Harmonizer's single-period method has no one
// period to work on. Octaves of the whole signal serve both strings at once:
// each voice reads the input from a delay line at 1/4, 1/2, 2 or 4 times the
// speed, two read heads per voice taking turns under raised-cosine fades (the
// "rotating tape head"), so the heads never jump while they are heard. The
// heads are kept a whole number of periods of the notes played apart, so the
// crossfade joins the same point of their waves instead of beating against them.
//
// As in the Harmonizer, the voices (and the violin as their root) go through a
// soft limiter that leaves everything below -3 dBFS untouched, and full scale
// lights the clip LED for 300 ms. Harmony freeze loops the last stretch of the
// voices (a whole number of the main note's periods, two heads under
// crossfades) and fades between it and the live voices over 60 ms.
// Not done (beta): no formant correction - an octave by resampling moves the
// body resonances with the pitch (Settings::formantCurve is not used here).
//
// Plain C++17; allocates in prepare() only.
#pragma once

#include "Biquad.h"
#include "Types.h"

#include <vector>

namespace vm
{

class OctaveShifter
{
public:
    static constexpr int kShifts = 4;             ///< -24, -12, +12, +24 semitones
    static constexpr int kShiftSemis[kShifts] = { -24, -12, 12, 24 };

    /** `sampleRate`: the audio interface's rate. Allocates. */
    void prepare (double sampleRate);

    /** Silence, nothing remembered. */
    void reset() noexcept;

    /** The state from now on, between process() calls. `shiftMask`: bit i for
        kShiftSemis[i]. `root`: the violin itself joins the voices (left out
        unless dryKill, where it is the one the voices sound with). `sounding`:
        a note is played (otherwise the voices fade out). `keyNote`: the main
        note's pitch (fractional MIDI note, 0 = unknown), `secondNote` the second
        string's (0 = none): the heads stay a whole number of periods of both apart
        where that can be found, or a partial of one note would cancel at the fades. */
    void setState (unsigned shiftMask, bool root, bool sounding, float keyNote, float secondNote = 0.0f) noexcept;

    /** `left`/`right` receive the output (they must not overlap the input).
        Uses harmonyTrimDb, harmonyGainDb, harmonyLevelCurve, hiCutCurve,
        stereoSpread, dryKill and releaseMs. */
    void process (const float* input, float* left, float* right, int numSamples, const Settings& s) noexcept;

    /** The trimmed input or the voices reached full scale within the last ~300 ms (clip LED). */
    bool clipping() const noexcept { return clipHold > 0; }

private:
    struct Head { double pos = 0.0, len = 1.0; };
    struct Voice
    {
        Head   head[2];
        Biquad cut;
        double cutHz = 0.0;
        float  level = 0.0f;           // fades in and out when the voice is switched
        float  gL = 0.0f, gR = 0.0f;   // pan gains, smoothed
    };

    float read (const std::vector<float>& line, double delay) const noexcept;
    double grainLength (int shift) const noexcept;

    double fs = 48000.0;
    std::vector<float> lines[3];       // the input as it is, below fs/4 (for an octave up), below fs/8 (two up)
    Biquad aa[2][2];                   // anti-alias low-passes of those lines (two stages each)
    int    mask = 0, written = 0;
    Voice  voices[kShifts];
    unsigned shifts = 0;
    bool   rootOn = false, sounding = false;
    float  keyNote = 0.0f, keyNote2 = 0.0f;
    float  gate = 0.0f, rootLevel = 0.0f, rootL = 0.0f, rootR = 0.0f, gain = 0.0f, dryLevel = 0.0f;
    bool   first = true;

    // soft limiter and clip LED (as in the Harmonizer)
    double limEnv = 0.0, limRelease = 0.0;
    int    clipHold = 0, clipHoldSamples = 13230;

    // harmony freeze: the voices' recent output, looped while frozen
    std::vector<float> holdL, holdR;
    int    holdMask = 0, holdPos = 0, loopStart = 0;
    double loopLen = 0.0, loopPos = 0.0;
    bool   frozen = false;
    float  freezeMix = 0.0f;           // 0 live voices, 1 the loop
};

} // namespace vm
