// ViolinMIDI core - monophonic period detector.
//
// Normalised square-difference function (McLeod) evaluated on the most recent
// samples, with a comparison window that grows with the lag. A candidate
// period T therefore only needs about two periods of signal: high violin
// notes are found within a few milliseconds, the low strings of a 7-string
// instrument take proportionally longer, and nothing waits for a fixed frame.
//
// 2.2: long windows are summed from cached block correlations. Every block of
// samples (one analysis hop) is correlated with the long lags once, when it is
// first needed; later analyses only add the cached rows up and compute the
// part of the oldest block directly. The cost per analysis grows with the lag
// range instead of its square, so the low strings of a 6/7-string cost little
// more than a violin's.
#pragma once

#include <vector>

namespace vm
{

class PitchDetector
{
public:
    struct Result
    {
        bool  valid   = false;
        float period  = 0.0f; ///< samples, fractional
        float clarity = 0.0f; ///< normalised correlation at the chosen period, 0..1
        float hintClarity = 0.0f; ///< how periodic the signal still is at the hinted period
        /** 2.3.1: for an estimate a tritone or more above the hinted period: power at the hinted
            period's own fundamental against that at the estimate's, dB (0 when not measured) */
        float hintFundamentalDb = 0.0f;
        bool  octaveDoubt = false; ///< a period two or three times as long fits clearly better
    };

    /** Allocates for the widest range that can ever be requested.
        @param blockSize  2.2: samples per cached correlation block; fastest when it is the
                          number of samples pushed between two analyses */
    void prepare (double sampleRate, float absoluteMinHz, float absoluteMaxHz, int blockSize = 64);

    /** Narrows the search range. Never allocates. */
    void setRange (float minHz, float maxHz) noexcept;

    /** Comparison window = max (minWindowMs, periods * lag). Never allocates. */
    void setWindow (float periods, float minWindowMs) noexcept;

    /** 2.2: the instrument's open strings in Hz, lowest first, tuned in fifths (at most 7).
        A chosen period at an open string, or at the common period of two neighbouring
        strings, whose own fundamental is 20 dB or more below the partial of a candidate
        at a half or a third of it, is replaced by that shorter candidate: a neighbouring
        or sympathetic string sounding along, not the played note. 0 strings: no check
        (the default). Never allocates. */
    void setOpenStrings (const float* openHz, int count) noexcept;

    /** 2.3: the search range, window and open strings of `other`, which was prepared with the
        same arguments (BleedGuard's second detector). Never allocates. */
    void follow (const PitchDetector& other) noexcept;

    void reset() noexcept;

    /** Appends samples to the history. */
    void push (const float* samples, int count) noexcept;

    /** Analyses the most recent samples.
        @param hintPeriod  period of the note currently sounding, or 0
        @param preferHint  keep the estimate at the hinted period while it is
                           still plausible, so it cannot flip between octaves
        @param onsetSamples  if positive, only accept periods supported entirely by the
                             new attack. Do not bias the choice towards the previous bow. */
    Result analyse (float hintPeriod, bool preferHint, int onsetSamples = 0) noexcept;

    /** Mean square of the most recent `count` samples. */
    double meanSquare (int count) const noexcept;

    double sampleRate() const noexcept { return fs; }

private:
    struct Candidate { float tau; float value; };

    // 2.2: correlation of the window ending at the newest sample, all lags 1..tauHi + 1, into corr
    void correlate (const float* y, int n) noexcept;
    const float* blockRow (long long index, int from, const float* y, int n) noexcept;

    int  windowFor (int tau) const noexcept;
    const Candidate* openStringCheck (const Candidate* chosen, const float* y, int n, float hintPeriod) noexcept;
    float refine (float tau, float value) const noexcept;
    void updateNeed() noexcept;

    double fs = 48000.0;
    int tauLo = 2, tauHi = 2;         // current search range (inclusive)
    int absTauHi = 2;                 // allocation limit
    int need = 0;                     // history samples used by analyse()
    int keep = 0;                     // history samples preserved when the buffer wraps
    int writePos = 0;
    float windowPeriods = 1.0f;
    int minWindow = 1;
    int maxMinWindow = 1;
    int refineLimit = 1;              // longest lag used to sharpen short periods
    static constexpr int kMaxOpenPeriods = 14;
    float openPeriod[kMaxOpenPeriods] = {}; // 2.2: open strings and their common periods, samples
    bool  openCommon[kMaxOpenPeriods] = {}; // 2.3.1: this one is the common period of two strings
    int openCount = 0;
    Candidate commonPart { 0.0f, 0.0f };    // 2.3.1: openStringCheck()'s note under a common period

    std::vector<float>  buffer;
    std::vector<double> prefix;       // running sum of squares
    std::vector<float>  nsdf;
    std::vector<Candidate> candidates;

    // 2.2: cached block correlations (a ring of rows, one per block of `block` samples)
    int block = 64;
    long long total = 0;              // samples pushed since reset()
    int rowLength = 0;                // floats per row (lags 0..absTauHi + 1)
    int rowCount = 0;                 // rows in the ring
    std::vector<float> rows;
    std::vector<long long> rowBlock;  // which block a row holds
    std::vector<int> rowFrom;         // the lags it holds: rowFrom..rowTau (rowTau 0 = empty)
    std::vector<int> rowTau;
    std::vector<float> corr;          // the window's correlation per lag
    std::vector<int> windows;         // windowFor (tau), for 0..tauHi + 1
    std::vector<const float*> rowPtr; // the rows of the blocks in the window, newest first
};

} // namespace vm
