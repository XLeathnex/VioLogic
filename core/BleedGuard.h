// ViolinMIDI core - 2.3 open-string bleed suppression ("Leersaiten-Dämpfung", Settings::bleedSuppression).
//
// An open string that was played keeps ringing when the next note starts on another string
// (open A, then F#5 on the E string). Its period is in the analysis window, so the detector
// stays on it, or picks the common period of both strings.
//
// What this does, per analysis hop, only while the setting is on (off: nothing of it runs):
//  * Arm: the tracker plays an open string (its pitch within 0.35 semitones of an open note
//    of the instrument) for 8 hops. Its exact period P is taken from the tracked pitch.
//    D8: Once armed, keep the same note across small excursions up to 80 cents
//    without widening the arming tolerance or moving the notch from that excursion.
//  * While armed, the analysis signal also passes a comb filter d[n] = y[n] - y[n - P]
//    (fractional, 3rd-order Lagrange), which cancels that string's fundamental and every
//    overtone and keeps any other periodicity. d fills a second PitchDetector's history (only
//    the cheap push; it is analysed only while masking).
//  * Mask: the rest (d's energy) rises 6 dB within 40 ms, 2 dB more than the whole, is above the
//    Out threshold and at least 10 % of the energy, while the open string still makes 5 % of it:
//    a new attack on another pitch. The open string's part is estimated as its level while the
//    tracker played it, decaying no faster than 8 dB/s, capped by what the rest leaves.
//  * 2.7: during a new bow attack, analyse the comb output first. After
//    two clear matching periods, use it ahead of continuity on the open
//    string. Only samples since the attack may vote for a period. Once
//    acquired, follow that pitch while the residual supports it.
//  * Otherwise, while masking, the comb-filtered estimate replaces the main one when it has clarity 0.8 or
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
// 2.4 (spec section 1, "Open-String Resonance Suppression & Summenfrequenz-Extraktion"):
//  * Arming: with a calibrated open string (Settings::stringCal) the tracked pitch must lie within
//    +-15 cents of its measured f0; without calibration the nominal tuning within 0.35 semitones (2.3).
//  * Strength (Settings::bleedStrength, 0..1): the comb is d[n] = y[n] - g y[n - P] with a notch depth of
//    40 dB * strength (g = 1 - 10^(-2 strength)); the rest's share a replacement needs scales with it
//    (75 %: as 2.3) and so does the sum-frequency cross-check. 0: nothing is masked.
//  * Decay window (Settings::bleedWindowMs, 100..2500 ms): after the tracker has left the open string the
//    2.4 part runs at most this long, scaled per string by its calibrated ring time against the mean of
//    the measured strings (0.5x .. 2x). While it rings within the window and above the noise (1 % of the
//    energy, and 20 dB under Out) the open string is a known interferer: decayActive(), and the
//    sum-frequency search runs. The 2.3 masking does not end with the window: the guard stays armed
//    until the string has died away, as in 2.3.
//  * Re-trigger sensitivity (Settings::bleedRetrigger): a new isolated stroke on the open string itself
//    lifts the mask when the whole rises 9 / 6 / 4 dB within 40 ms, 6 / 4 / 2.5 dB more than the rest
//    (Low / Medium = 2.3 / High).
//  * Sum frequency: while masking and the comb-filtered estimate is not clear, every 4th hop the comb's
//    output (open string and all its partials removed) is searched with an FFT (2048 points, Hann) for
//    its strongest peaks above f_open + the lowest note. For a peak f_sum: f_target = f_sum - f_open,
//    accepted when it lies in the instrument's range, is not at the open string (30 cents), and the
//    rest spectrum has energy at f_target and 2 f_target (within 20 dB of the peak at strength 75 %).
//    Two analyses on the same note replace the estimate, but only when the comb's output is periodic
//    at that target as clearly as a comb estimate must be (clarity 0.8): on the violinist's recordings
//    a sum peak alone pointed to a wrong note in 215 of 219 cases (a piezo is nearly linear, it makes
//    little energy at f_open + f_target), so the sum frequency only picks among the periods the signal
//    without the open string really has. The comb does the work; the values are logged per hop for
//    the diagnosis ring (OpenStringDecayActive, DetectedFOpen, DetectedFSum, CalculatedFTarget).
#pragma once

#include "Fft.h"
#include "PitchDetector.h"
#include "Types.h"

#include <vector>

namespace vm
{

class BleedGuard
{
public:
    void prepare (double sampleRate, int hopSize, float absoluteMinHz, float absoluteMaxHz);
    void reset() noexcept;

    /** The main detector's search range and window, and the instrument's open strings. Never allocates.
        2.4: `highestNote` bounds the sum-frequency search. */
    void configure (const PitchDetector& main, int lowestNote, float a4, int highestNote = kAbsHighestNote) noexcept;

    /** 2.4: strength, decay window, re-trigger sensitivity and the calibrated open strings of `s`.
        Cheap when nothing changed: call it once per block, after configure(). Never allocates. */
    void setOptions (const Settings& s) noexcept;

    /** Once per analysis hop with the hop's samples (the main detector's input). `hop` counts the
        engine's hops: a gap (the setting was off) starts afresh. */
    void push (long long hop, const float* samples, int count, bool trackerActive, float trackerPitch,
               float gateOffDb) noexcept;

    /** Give a verified attack on another string priority over the unfiltered history. */
    PitchDetector::Result analyse (PitchDetector& main, float hintPeriod, bool preferHint) noexcept;
    long long onsetHops() const noexcept { return priorityHops; }

    /** After the main analysis of this hop: may replace its result. True when it did. */
    bool decide (PitchDetector::Result& main, float hintPeriod, bool preferHint) noexcept;

    /** After leaving a ringing string, reject its return without an attack.
        A second voice can leak through even when the main note is strong. */
    bool rejectTail (float pitch, bool secondary = false) const noexcept;
    bool  armed() const noexcept       { return armedString >= 0; }
    bool  masking() const noexcept     { return mask; }
    /** The open note armed, or -1. */
    int   openNote() const noexcept    { return armedString >= 0 ? openNotes[armedString] : -1; }
    /** Hops in which decide() replaced the main estimate (tests, tools). */
    long long replacedHops() const noexcept { return replacements; }
    long long maskedHops() const noexcept   { return maskHopsTotal; }
    /** Hops with decayActive() (tests, tools). */
    long long decayHops() const noexcept    { return decayHopsTotal; }

    // 2.4, per hop (the diagnosis ring's OpenStringDecayActive, DetectedFOpen, DetectedFSum, CalculatedFTarget)
    /** The open string is a known interferer: it was left for another note and still rings within its
        decay window, or a new note is masking it right now within that window (the tracker may not
        have left it yet). After the window the 2.3 masking goes on until the string has died away,
        but without the 2.4 sum-frequency search. */
    bool  decayActive() const noexcept      { return decay || (mask && ! windowOver); }
    /** Its frequency (Hz) while decayActive(), else 0: the f_open of every sum-frequency search. */
    float detectedOpenHz() const noexcept   { return decayActive() && period > 0.0f ? (float) (fs / (double) period) : 0.0f; }
    /** The sum frequency found by the spectral search of this hop (Hz, 0 = no search this hop or
        nothing found) and the target it gives. */
    float detectedSumHz() const noexcept    { return searched ? sumHz : 0.0f; }
    float calculatedTargetHz() const noexcept { return searched ? targetHz : 0.0f; }
    /** That target passed the cross-check (range, rest spectrum at f and 2 f). */
    bool  targetConfirmed() const noexcept  { return targetOk; }
    /** Hops in which the sum-frequency path replaced the estimate (tests, tools). */
    long long sumReplacedHops() const noexcept { return sumReplacements; }

    static constexpr int kMaxStrings = 7;
    static constexpr int kSumSize = 2048;   ///< 2.4: FFT points of the sum-frequency search

private:
    void arm (int string, float period) noexcept;
    void disarm() noexcept;
    void setDelay (float period) noexcept;
    bool atOpen (float period) const noexcept;       // a multiple or a fraction of P
    void windowSums (double& ey, double& ed) const noexcept;
    void update() noexcept;
    void searchSum() noexcept;                       // 2.4
    double binPower (float hz) const noexcept;       // 2.4: the strongest bin within one bin of hz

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
    int    attackSamples = 0, attackMatches = 0;
    float  attackPeriod = 0.0f;
    long long priorityHops = 0;
    int    stableHops = 0;                 // hops the comb-filtered estimate has stayed on its note
    float  stablePeriod = 1.0f;
    long long replacements = 0, maskHopsTotal = 0;

    // 2.4: options (setOptions) and what they give
    float  strength = 0.75f, windowMs = 900.0f;
    int    retrigger = 1;
    StringCal cal[kMaxStrings] = {};
    int    optionsFor = -1, configureCount = 0;   // setOptions recomputes after configure()
    float  combGain = 1.0f;
    double restToReplace = 0.25, crossDb = 20.0;
    float  calHz[kMaxStrings] = {};               // the calibrated open strings used (0 = nominal)
    int    windowHopsOf[kMaxStrings] = {};        // the decay window per string, hops
    int    highest = kAbsHighestNote;
    int    afterOpenHops = 0;                     // hops since the tracker left the armed string
    bool   windowOver = false;                    // afterOpenHops is past the string's decay window
    bool   decay = false;
    long long decayHopsTotal = 0;
    // 2.4: the sum-frequency search on the comb's output
    Fft    fft;
    std::vector<float> sumRing, sumRe, sumIm, sumWindow;
    std::vector<double> sumPower, sumScratch;
    int    sumPos = 0, sumFilled = 0, sumCountdown = 0;
    float  sumHz = 0.0f, targetHz = 0.0f, chosenHz = 0.0f, lastTargetHz = 0.0f;   // chosenHz: after the octave check
    bool   targetOk = false, searched = false;     // searched: searchSum() ran in this hop's decide()
    int    sumAgree = 0;
    long long sumReplacements = 0;
};

} // namespace vm
