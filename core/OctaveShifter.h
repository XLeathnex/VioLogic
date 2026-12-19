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
// (the trimmed input, the voices or the output) lights the clip LED for 300 ms.
// Harmony freeze (setFrozen) loops the last stretch of the voices: taken once
// they have sounded a while, its two heads apart by the whole number of the
// voices' periods at which the stretch repeats best, faded in and out over
// 60 ms; level and trim still act on it.
// Not done (beta): no formant correction - an octave by resampling moves the
// body resonances with the pitch (Settings::formantCurve is not used here).
//
// Plain C++17; allocates in prepare() only.
#pragma once

#include "Biquad.h"
#include "Types.h"

#include <array>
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

    /** 2.3 ("Ganz sicher"): the shifted voices go silent within 5 ms and come back over 15 ms;
        the root (the violin itself) and the frozen loop are not affected. */
    void setMuted (bool m) noexcept { muted = m; }

    /** Hold the harmony (the stage's freeze, not Settings::freezeHarmony). The loop is taken
        once the voices have sounded for 0.25 s without a break; until then they stay live.
        2.3: `take` counts the stage's captures (OutputStage::freezeTakes): a new one while held
        takes the loop anew - the old loop fades into the live voices over 60 ms and the new one
        is taken from them and faded in as the first was (step freezing). */
    void setFrozen (bool hold, unsigned take = 0) noexcept
    {
        if (hold && freezeWanted && take != freezeTake)
            frozen = false;
        freezeWanted = hold;
        freezeTake = take;
    }

    /** `left`/`right` receive the output (they must not overlap the input).
        Uses harmonyTrimDb, harmonyGainDb, harmonyLevelCurve, hiCutCurve,
        stereoSpread, dryKill, releaseMs and the optional shifted-voice harmony offset. */
    void process (const float* input, float* left, float* right, int numSamples, const Settings& s) noexcept;

    /** Same rendering, also writes the limited harmony-only stereo send. */
    void processWithHarmonySend (const float* input, float* left, float* right, int numSamples,
                                 const Settings&, float* sendLeft, float* sendRight) noexcept;

    /** The trimmed input, the voices or the output reached full scale within the last ~300 ms (clip LED). */
    bool clipping() const noexcept { return clipHold > 0; }

private:
    template<bool withSend>
    void render (const float*, float*, float*, int, const Settings&, float*, float*) noexcept;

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
    void engageFreeze (float levelDb) noexcept;

    double fs = 48000.0;
    std::vector<float> lines[3];       // the input as it is, below fs/4 (for an octave up), below fs/8 (two up)
    Biquad aa[2][2];                   // anti-alias low-passes of those lines (two stages each)
    int    mask = 0, written = 0;
    Voice  voices[kShifts];
    unsigned shifts = 0;
    bool   rootOn = false, sounding = false, muted = false;
    float  muteGain = 1.0f;            // 2.3: the shifted voices' level under setMuted
    float  keyNote = 0.0f, keyNote2 = 0.0f;
    float  gate = 0.0f, rootLevel = 0.0f, rootL = 0.0f, rootR = 0.0f, gain = 0.0f, dryLevel = 0.0f, trimGain = 0.0f;
    float  shiftGain = 1.0f;          // optional offset for the octave voices, not the root
    bool   first = true;

    // soft limiter and clip LED (as in the Harmonizer)
    double limEnv = 0.0, limRelease = 0.0;
    int    clipHold = 0, clipHoldSamples = 13230;

    // harmony freeze: the live voices' recent history (before gain and trim, always recorded)
    // and the stretch of it looped while frozen
    std::vector<float> holdL, holdR, loopL, loopR;
    // Keep the included root alongside the original stereo sum, so the offset can also move
    // after a freeze without changing the root or the capture's choice of loop length.
    std::vector<std::array<float, 2>> holdRoot, loopRoot;
    int    holdMask = 0, holdPos = 0, heard = 0;   // heard: samples sounding without a break
    double loopLen = 0.0, loopPos = 0.0;
    bool   freezeWanted = false, frozen = false;
    unsigned freezeTake = 0;           // 2.3: the stage's capture count at the last setFrozen
    float  freezeMix = 0.0f;           // 0 live voices, 1 the loop
    float  frozenLevelDb = 0.0f, loopGain = 0.0f;   // the level curve at the frozen note, the loop's gain
};

} // namespace vm
