// ViolinMIDI core - 2.3 open-string bleed suppression ("Leersaiten-Dämpfung", Settings::bleedSuppression).
//
// An open string that was played keeps ringing when the next note starts on another string
// (open A, then F#5 on the E string). Its period is in the analysis window, so the detector
// stays on it, or picks the common period of both strings.
//
// What this does, per analysis hop, only while the setting is on (off: nothing of it runs):
//  * Arm: the tracker plays an open string (its pitch within 0.35 semitones of an open note
//    of the instrument) for 8 hops. Its exact period P is taken from the tracked pitch.
//  * While armed, the analysis signal also passes a comb filter d[n] = y[n] - y[n - P]
//    (fractional, 3rd-order Lagrange), which cancels that string's fundamental and every
//    overtone and keeps any other periodicity. d fills a second PitchDetector's history (only
//    the cheap push; it is analysed only while masking).
//  * Mask: the rest (d's energy) rises 6 dB within 40 ms, 2 dB more than the whole, is above the
//    Out threshold and at least 10 % of the energy, while the open string still makes 5 % of it:
//    a new attack on another pitch. The open string's part is estimated as its level while the
//    tracker played it, decaying no faster than 8 dB/s, capped by what the rest leaves.
//  * While masking, the comb-filtered estimate replaces the main one when it has clarity 0.8 or
//    more, stays on its note for 3 hops, is not at the open string (a multiple or a fraction of P),
//    the rest makes a quarter of the energy (half, if the new note is itself an open string that
//    could just ring along) and the whole is not falling 3 dB under its recent maximum (a stroke
//    ending). A main estimate on the same note, or a clearer one elsewhere off the open string, stays.
//  * Never block the open string itself: the whole rising 6 dB within 40 ms, 4 dB more than the
//    rest, is a fresh stroke on it: the mask ends at once and stays off for 60 ms.
//  * The mask ends when the rest falls under the Out threshold or 10 % of the energy, or the
//    open string's part under 1 %, for 8 hops; the guard disarms when the string has died away
//    (0.3 %) and another note is played, and moves to another open string when one is played.
//
// Real-time safe after prepare() (all buffers there). Cost while armed: about 20 operations per
// sample; while masking, one more detector analysis per hop.
#pragma once

#include "PitchDetector.h"

#include <vector>

namespace vm
{

class BleedGuard
{
public:
    void prepare (double sampleRate, int hopSize, float absoluteMinHz, float absoluteMaxHz);
    void reset() noexcept;

    /** The main detector's search range and window, and the instrument's open strings. Never allocates. */
    void configure (const PitchDetector& main, int lowestNote, float a4) noexcept;

    /** Once per analysis hop with the hop's samples (the main detector's input). `hop` counts the
        engine's hops: a gap (the setting was off) starts afresh. */
    void push (long long hop, const float* samples, int count, bool trackerActive, float trackerPitch,
               float gateOffDb) noexcept;

    /** After the main analysis of this hop: may replace its result. True when it did. */
    bool decide (PitchDetector::Result& main, float hintPeriod, bool preferHint) noexcept;

    bool  armed() const noexcept       { return armedString >= 0; }
    bool  masking() const noexcept     { return mask; }
    /** The open note armed, or -1. */
    int   openNote() const noexcept    { return armedString >= 0 ? openNotes[armedString] : -1; }
    /** Hops in which decide() replaced the main estimate (tests, tools). */
    long long replacedHops() const noexcept { return replacements; }
    long long maskedHops() const noexcept   { return maskHopsTotal; }

    static constexpr int kMaxStrings = 7;

private:
    void arm (int string, float period) noexcept;
    void disarm() noexcept;
    void setDelay (float period) noexcept;
    bool atOpen (float period) const noexcept;       // a multiple or a fraction of P
    void windowSums (double& ey, double& ed) const noexcept;
    void update() noexcept;

    double fs = 48000.0;
    int hop = 64;
    PitchDetector detector;                // the comb-filtered analysis

    int   openNotes[kMaxStrings] = {};
    float openFreq[kMaxStrings] = {};
    int   strings = 0;
    float a4Hz = 440.0f;

    // raw history for the comb
    static constexpr int kRing = 4096;
    std::vector<float> ring;
    int ringPos = 0;
    long long lastHop = -2;

    // the comb
    int   armedString = -1;
    float period = 0.0f;                   // P, samples
    int   delayInt = 0;                    // integer part used by the interpolation
    float lag[4] = {};                     // Lagrange coefficients
    int   onOpenHops = 0, onOpenString = -1;
    std::vector<float> comb;               // one hop of comb output

    // per-hop energies, a ring of the last kHops hops: y^2, d^2 (d the comb's output)
    static constexpr int kHops = 16;
    double hy[kHops] = {}, hd[kHops] = {};
    int hopIndex = 0, hopsFilled = 0, windowHops = 4;
    double gateOffPower = 0.0;             // mean square of the Out threshold
    // the window's energies over the last kRecent hops (rises)
    static constexpr int kRecent = 30;     // 40 ms
    double recentY[kRecent] = {}, recentD[kRecent] = {};
    int recentPos = 0, recentFilled = 0;
    double ringEnergy = 0.0, ringDecay = 1.0;   // the open string's estimated part of the window's energy

    // masking
    bool   mask = false;
    int    quietHops = 0, goneHops = 0, deadHops = 0, rebowHold = 0;
    double restShare = 0.0;                // the rest's part of the window's energy
    bool   falling = false;                // the whole is 3 dB under its maximum of the last 40 ms
    int    stableHops = 0;                 // hops the comb-filtered estimate has stayed on its note
    float  stablePeriod = 1.0f;
    long long replacements = 0, maskHopsTotal = 0;
};

} // namespace vm
