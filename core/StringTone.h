// ViolinMIDI core - 2.4: the tone of a string in a position (spec 2.1, 2.2).
//
// The same pitch sounds warmer in the 3rd position on a lower, thicker string than
// in the 1st position on the next string up, and the piezo makes the high strings
// shrill. The calibration measures a spectral fingerprint (tone::Print) of every
// string in the 1st and the 3rd position; while playing, StringToneEstimator
// compares the live tone with the two fingerprints that can produce the pitch,
// together with the strings of the last few notes, and gives the string, the
// position and a smoothed string-brightness index 0 (low string, warm position)
// .. 1 (E string, sharp stroke) for the adaptive piezo EQ (PiezoEq.h).
//
// The features are cheap: a Hann window of about four periods, Goertzel at the
// harmonics 1..8 and the energy above 2.5 kHz behind a fourth-order high-pass,
// about 50 times a second while a note sounds. The calibration uses the very
// same measureWindow(), so live tone and fingerprint are comparable.
//
// Plain C++17. StringToneEstimator is real-time safe after prepare().
#pragma once

#include <vector>

namespace vm
{
struct Settings;

namespace tone
{
    constexpr int kHarmonics = 8;          ///< f0 .. 8 f0
    constexpr int kPositions = 2;          ///< 0 = 1st position (open string included), 1 = 3rd position
    constexpr float kHighBandHz = 2500.0f; ///< "High-Frequency Ratio": the energy above this
    constexpr float kFloorDb = -80.0f;     ///< relative levels below this are taken as this

    /** The spectral fingerprint of one string in one position (Geigen-Preset). */
    struct Print
    {
        float f0Hz = 0.0f;                         ///< median pitch of the notes measured; 0 = not measured
        float centroidHz = 0.0f;                   ///< spectral centroid of the harmonics 1..8 (power-weighted mean frequency)
        float hfRatioDb = 0.0f;                    ///< energy above 2.5 kHz relative to the fundamental
        float harmonicDb[kHarmonics - 1] = {};     ///< 2 f0 .. 8 f0 relative to the fundamental
        bool measured() const noexcept   { return f0Hz > 0.0f; }
    };

    bool samePrint (const Print&, const Print&) noexcept;   ///< within 1e-3 (what the files store)

    /** The features of one analysis window (absolute levels as mean power in dB). */
    struct Features
    {
        bool  valid = false;
        float f0Hz = 0.0f;
        float levelDb[kHarmonics] = {};            ///< each harmonic's mean power
        float highDb = -200.0f;                    ///< mean power above 2.5 kHz
        float centroidHz = 0.0f;
        float hfRatioDb = 0.0f;                    ///< highDb - levelDb[0]
        float harmonicDb[kHarmonics - 1] = {};     ///< levelDb[k] - levelDb[0], k = 1 .. 7, at least kFloorDb
    };

    /** Samples of the window for this pitch: about four periods, 23 .. 90 ms. */
    int windowLength (double sampleRate, double f0Hz) noexcept;

    /** The features of x[0 .. n) (the newest sample last). `scratch` holds at least n floats.
        Not valid when the fundamental is below -100 dBFS or n is too short. No allocation. */
    bool measureWindow (const float* x, int n, double sampleRate, double f0Hz, float* scratch, Features& out) noexcept;

    /** Mean of the features of many windows into a Print (the calibration). */
    class Accumulator
    {
    public:
        void add (const Features&) noexcept;
        int  count() const noexcept   { return n; }
        /** Not measured below `minWindows`. */
        Print print (int minWindows = 8) const;

    private:
        int n = 0;
        double centroidRatio = 0.0, hf = 0.0, harmonics[kHarmonics - 1] = {};
        std::vector<float> f0s;
    };

    /** How unlike a print the features are: the mean squared deviation in units of the expected
        spread (harmonics 6 dB, high band 5 dB, centroid 0.6 harmonics). 0 = identical. */
    float distance (const Features&, const Print&) noexcept;

    /** The brightness of a string itself, from its open note: E5 1.0, A4 0.71, D4 0.42, G3 0.13, lower 0. */
    float stringBase (int openNote) noexcept;
}

/** The live estimate of string, position and string-brightness index (spec 2.1, A/B matrix). */
class StringToneEstimator
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;

    /** The raw input, every sample (before any gain or filter). */
    inline void push (float x) noexcept
    {
        ring[(size_t) pos] = x;
        pos = (pos + 1) & mask;
    }

    /** One analysis hop: `active` a note sounds, `note` (the tracker's) at `pitch` (fractional MIDI),
        `attack` counts the tracker's attacks; `hopSec` is the time since the last call. */
    void hop (const Settings&, bool active, int note, float pitch, unsigned attack, double hopSec) noexcept;

    float index() const noexcept         { return smoothed; }   ///< 0 .. 1, smoothed (about 80 ms)
    float targetIndex() const noexcept   { return target; }
    int   openNote() const noexcept      { return chosenOpen; } ///< the estimated string's open note, -1 none yet
    int   stringIndex() const noexcept   { return chosen; }     ///< 0 = the instrument's lowest string, -1 none
    int   position() const noexcept      { return pos3; }       ///< 1, 3 or 5 (higher); 0 none yet
    bool  usesPrints() const noexcept    { return spectral; }   ///< the last decision had both fingerprints
    const tone::Features& features() const noexcept   { return last; }

    static constexpr double kSmoothSec = 0.08;
    static constexpr double kAnalysisSec = 0.02;   ///< one window per 20 ms while a note sounds
    static constexpr double kSettleSec = 0.03;     ///< not in the first 30 ms of a note (the attack)
    static constexpr int kContext = 5;             ///< the last notes that count for the position

private:
    void startNote (const Settings&, int note);
    void endNote() noexcept;
    void analyse (const Settings&, float pitch) noexcept;
    void decide (const Settings&) noexcept;

    double fs = 48000.0;
    std::vector<float> ring, window, scratch;
    int pos = 0, mask = 0;
    double coeffHop = -1.0, coeff = 0.0;   // the smoothing coefficient for the last hop length

    // the instrument
    int strings = 4, open[7] = {};

    // the note now
    bool   noteOn = false;
    int    note = -1, hiString = -1, loString = -1;   // the two candidates (loString -1: only hiString)
    unsigned noteAttack = 0;
    double sinceNote = 0.0, sinceAnalysis = 0.0;
    double llrSum = 0.0, hfDevSum = 0.0;
    int    llrCount = 0, hfDevCount = 0;
    float  contextLlr = 0.0f;
    float  contextFor (int note) const noexcept;
    bool   onHigh = true;      // the decision between the candidates
    bool   spectral = false;

    int   chosen = -1, chosenOpen = -1, pos3 = 0;
    float target = 0.5f, smoothed = 0.5f;
    tone::Features last;

    struct Past { int note = -1, string = -1; };
    Past past[kContext];
    int pastCount = 0, pastHead = 0;
};

} // namespace vm
