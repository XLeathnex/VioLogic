#include "PitchDetector.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define VIOLINMIDI_SSE 1
#elif defined (__ARM_NEON) || defined (__aarch64__) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define VIOLINMIDI_NEON 1
#endif

#ifndef VIOLINMIDI_SSE
 #define VIOLINMIDI_SSE 0
#endif
#ifndef VIOLINMIDI_NEON
 #define VIOLINMIDI_NEON 0
#endif

namespace vm
{

namespace
{
    // A peak this far below the best one is still accepted as "the same
    // periodicity". The shortest such lag is the fundamental period.
    constexpr float kOctaveRatio = 0.90f;
    // While a note sounds, its own period is kept as long as it stays this good.
    constexpr float kHintRatio = 0.80f;
    // ...and a shorter period only replaces it when it is practically perfect.
    constexpr float kStrictRatio = 0.985f;
    // A longer period that beats the chosen one by this margin raises doubt.
    constexpr float kDoubtRatio = 0.985f;
    // The hint matches candidates within about +-1 semitone.
    constexpr float kHintTolerance = 1.0595f;
    // Lobes this close above the chosen lag belong to the same period.
    constexpr float kNeighbourRatio = 1.07f;
    constexpr float kMinPeakValue = 0.25f;
    constexpr float kMinClarity = 0.35f;
    constexpr float kLargestWindowPeriods = 1.5f;
    constexpr float kLargestMinWindowMs = 6.0f;
    // Mean square below this (-90 dBFS) is treated as silence.
    constexpr double kSilenceMeanSquare = 1.0e-9;
    // 2.2: open-string check. A period within half a semitone of an open string
    // (or of two neighbours' common period) whose own fundamental is this much
    // weaker than the partial of a candidate at a half or a third of it...
    constexpr double kOpenWeakPower = 100.0;           // 20 dB
    constexpr float  kOpenMatch = 1.0293f;             // half a semitone
    constexpr float  kOpenMinValue = 0.5f;             // ...with at least this clarity
    constexpr float  kOpenRatioTolerance = 0.04f;      // per multiple
    // 2.3.1: the note found under two strings' common period is reported with at
    // least this clarity, where the other string pulls the correlation at its period
    // down: enough to hold a note, not to start one.
    constexpr float  kCommonClarity = 0.6f;
    // 2.3.1: of the two strings under a common period the sounding note stays the one
    // reported until the other one is this much stronger (3 dB; a new pluck is more)
    constexpr double kCommonTiePower = 2.0;
    // 2.3.1: an estimate a tritone or more above the hinted period (hintFundamentalDb)
    constexpr float  kAboveHint = 1.4f;

    /** Power of x at the given frequency (cycles per sample), Goertzel. */
    inline double partialPower (const float* x, int n, double cyclesPerSample) noexcept
    {
        const double c = 2.0 * std::cos (2.0 * 3.14159265358979323846 * cyclesPerSample);
        double s1 = 0.0, s2 = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double s0 = (double) x[i] + c * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        return (s1 * s1 + s2 * s2 - c * s1 * s2) / ((double) n * (double) n);
    }

    // Correlation of two sample runs. This loop is where the processing time
    // goes, so it uses the vector unit that every Mac has (SSE2 on Intel,
    // NEON on Apple Silicon).
    inline float dotProduct (const float* a, const float* b, int n) noexcept
    {
        int i = 0;
        float sum = 0.0f;

       #if VIOLINMIDI_SSE
        __m128 s0 = _mm_setzero_ps(), s1 = s0, s2 = s0, s3 = s0;
        for (; i + 16 <= n; i += 16)
        {
            s0 = _mm_add_ps (s0, _mm_mul_ps (_mm_loadu_ps (a + i),      _mm_loadu_ps (b + i)));
            s1 = _mm_add_ps (s1, _mm_mul_ps (_mm_loadu_ps (a + i + 4),  _mm_loadu_ps (b + i + 4)));
            s2 = _mm_add_ps (s2, _mm_mul_ps (_mm_loadu_ps (a + i + 8),  _mm_loadu_ps (b + i + 8)));
            s3 = _mm_add_ps (s3, _mm_mul_ps (_mm_loadu_ps (a + i + 12), _mm_loadu_ps (b + i + 12)));
        }
        for (; i + 4 <= n; i += 4)
            s0 = _mm_add_ps (s0, _mm_mul_ps (_mm_loadu_ps (a + i), _mm_loadu_ps (b + i)));
        float lanes[4];
        _mm_storeu_ps (lanes, _mm_add_ps (_mm_add_ps (s0, s1), _mm_add_ps (s2, s3)));
        sum = (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);
       #elif VIOLINMIDI_NEON
        float32x4_t s0 = vdupq_n_f32 (0.0f), s1 = s0, s2 = s0, s3 = s0;
        for (; i + 16 <= n; i += 16)
        {
            s0 = vaddq_f32 (s0, vmulq_f32 (vld1q_f32 (a + i),      vld1q_f32 (b + i)));
            s1 = vaddq_f32 (s1, vmulq_f32 (vld1q_f32 (a + i + 4),  vld1q_f32 (b + i + 4)));
            s2 = vaddq_f32 (s2, vmulq_f32 (vld1q_f32 (a + i + 8),  vld1q_f32 (b + i + 8)));
            s3 = vaddq_f32 (s3, vmulq_f32 (vld1q_f32 (a + i + 12), vld1q_f32 (b + i + 12)));
        }
        for (; i + 4 <= n; i += 4)
            s0 = vaddq_f32 (s0, vmulq_f32 (vld1q_f32 (a + i), vld1q_f32 (b + i)));
        float lanes[4];
        vst1q_f32 (lanes, vaddq_f32 (vaddq_f32 (s0, s1), vaddq_f32 (s2, s3)));
        sum = (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);
       #endif

        for (; i < n; ++i)
            sum += a[i] * b[i];
        return sum;
    }

    // 2.2: dotProduct for the short runs at the ends of a window (less set-up)
    inline float shortDot (const float* a, const float* b, int n) noexcept
    {
        int i = 0;
        float sum = 0.0f;
       #if VIOLINMIDI_SSE
        if (n >= 4)
        {
            __m128 s0 = _mm_mul_ps (_mm_loadu_ps (a), _mm_loadu_ps (b));
            for (i = 4; i + 4 <= n; i += 4)
                s0 = _mm_add_ps (s0, _mm_mul_ps (_mm_loadu_ps (a + i), _mm_loadu_ps (b + i)));
            s0 = _mm_add_ps (s0, _mm_movehl_ps (s0, s0));
            s0 = _mm_add_ss (s0, _mm_shuffle_ps (s0, s0, 1));
            sum = _mm_cvtss_f32 (s0);
        }
       #elif VIOLINMIDI_NEON
        if (n >= 4)
        {
            float32x4_t s0 = vmulq_f32 (vld1q_f32 (a), vld1q_f32 (b));
            for (i = 4; i + 4 <= n; i += 4)
                s0 = vaddq_f32 (s0, vmulq_f32 (vld1q_f32 (a + i), vld1q_f32 (b + i)));
           #if defined (__aarch64__) || defined (_M_ARM64)
            sum = vaddvq_f32 (s0);
           #else
            float lanes[4];
            vst1q_f32 (lanes, s0);
            sum = (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);
           #endif
        }
       #endif
        for (; i < n; ++i)
            sum += a[i] * b[i];
        return sum;
    }

    // 2.2: c[t] += row[t] for t = from..last
    inline void addRow (float* __restrict c, const float* __restrict row, int from, int last) noexcept
    {
        for (int t = from; t <= last; ++t)
            c[t] += row[t];
    }

    // 2.2: row[t] = sum of a[j] * a[j - t], j = 0..n-1, for the 16 lags t = tau..tau + 15.
    // Sixteen lags share each sample, so a block's correlation with every lag costs
    // less than one vector operation per product.
    inline void blockLags16 (const float* a, int n, int tau, float* row) noexcept
    {
       #if VIOLINMIDI_SSE
        __m128 s0 = _mm_setzero_ps(), s1 = s0, s2 = s0, s3 = s0;
        for (int j = 0; j < n; ++j)
        {
            const __m128 x = _mm_set1_ps (a[j]);
            const float* p = a + (j - tau - 15);   // p[15] belongs to lag tau, p[0] to tau + 15
            s0 = _mm_add_ps (s0, _mm_mul_ps (x, _mm_loadu_ps (p)));
            s1 = _mm_add_ps (s1, _mm_mul_ps (x, _mm_loadu_ps (p + 4)));
            s2 = _mm_add_ps (s2, _mm_mul_ps (x, _mm_loadu_ps (p + 8)));
            s3 = _mm_add_ps (s3, _mm_mul_ps (x, _mm_loadu_ps (p + 12)));
        }
        _mm_storeu_ps (row + tau,      _mm_shuffle_ps (s3, s3, _MM_SHUFFLE (0, 1, 2, 3)));
        _mm_storeu_ps (row + tau + 4,  _mm_shuffle_ps (s2, s2, _MM_SHUFFLE (0, 1, 2, 3)));
        _mm_storeu_ps (row + tau + 8,  _mm_shuffle_ps (s1, s1, _MM_SHUFFLE (0, 1, 2, 3)));
        _mm_storeu_ps (row + tau + 12, _mm_shuffle_ps (s0, s0, _MM_SHUFFLE (0, 1, 2, 3)));
       #elif VIOLINMIDI_NEON
        float32x4_t s0 = vdupq_n_f32 (0.0f), s1 = s0, s2 = s0, s3 = s0;
        for (int j = 0; j < n; ++j)
        {
            const float32x4_t x = vdupq_n_f32 (a[j]);
            const float* p = a + (j - tau - 15);
            s0 = vaddq_f32 (s0, vmulq_f32 (x, vld1q_f32 (p)));
            s1 = vaddq_f32 (s1, vmulq_f32 (x, vld1q_f32 (p + 4)));
            s2 = vaddq_f32 (s2, vmulq_f32 (x, vld1q_f32 (p + 8)));
            s3 = vaddq_f32 (s3, vmulq_f32 (x, vld1q_f32 (p + 12)));
        }
        const auto reverse = [] (float32x4_t v) { v = vrev64q_f32 (v); return vextq_f32 (v, v, 2); };
        vst1q_f32 (row + tau,      reverse (s3));
        vst1q_f32 (row + tau + 4,  reverse (s2));
        vst1q_f32 (row + tau + 8,  reverse (s1));
        vst1q_f32 (row + tau + 12, reverse (s0));
       #else
        float sum[16] = {};
        for (int j = 0; j < n; ++j)
            for (int t = 0; t < 16; ++t)
                sum[t] += a[j] * a[j - tau - t];
        for (int t = 0; t < 16; ++t)
            row[tau + t] = sum[t];
       #endif
    }
}

void PitchDetector::prepare (double sampleRate, float absoluteMinHz, float absoluteMaxHz, int blockSize)
{
    block = std::min (std::max (blockSize, 16), 1024);
    fs = sampleRate;
    openCount = 0;   // periods depend on the rate: set again by setOpenStrings
    absTauHi = (int) std::ceil (fs / (double) absoluteMinHz) + 2;
    maxMinWindow = (int) std::ceil (fs * kLargestMinWindowMs * 0.001) + 1;

    const int largestWindow = std::max (maxMinWindow,
                                        (int) std::ceil (kLargestWindowPeriods * (float) (absTauHi + 1)) + 1);
    keep = absTauHi + 1 + largestWindow + block + 32;   // 2.2: + the oldest block's start, + a tile of lags

    buffer.assign ((size_t) keep * 4, 0.0f);
    prefix.assign (buffer.size() + 1, 0.0);
    nsdf.assign ((size_t) absTauHi + 4, 0.0f);
    candidates.clear();
    candidates.reserve ((size_t) absTauHi + 4);

    // 2.2: enough rows for the longest window, plus the block being completed
    rowLength = absTauHi + 4 + 16;
    rowCount = largestWindow / block + 3;
    rows.assign ((size_t) rowLength * (size_t) rowCount, 0.0f);
    rowBlock.assign ((size_t) rowCount, 0);
    rowFrom.assign ((size_t) rowCount, 0);
    rowTau.assign ((size_t) rowCount, 0);
    corr.assign ((size_t) absTauHi + 4, 0.0f);
    windows.assign ((size_t) absTauHi + 4, 0);
    rowPtr.assign ((size_t) rowCount, nullptr);

    windowPeriods = 1.0f;
    minWindow = std::max (8, (int) std::lround (fs * 0.003));
    refineLimit = (int) std::lround (fs * 0.0045);
    setRange (absoluteMinHz, absoluteMaxHz);
    reset();
}

void PitchDetector::setRange (float minHz, float maxHz) noexcept
{
    minHz = std::max (minHz, 1.0f);
    maxHz = std::max (maxHz, minHz * 1.01f);
    int hi = (int) std::ceil (fs / (double) minHz);
    int lo = (int) std::floor (fs / (double) maxHz);
    hi = std::min (hi, absTauHi - 2);
    lo = std::max (lo, 2);
    if (lo >= hi)
        lo = std::max (2, hi - 1);
    tauLo = lo;
    tauHi = hi;
    updateNeed();
}

void PitchDetector::setOpenStrings (const float* openHz, int count) noexcept
{
    openCount = 0;
    for (int i = 0; i < count && openCount + 2 <= kMaxOpenPeriods; ++i)
    {
        if (! (openHz[i] > 0.0f))
            continue;
        const float period = (float) (fs / (double) openHz[i]);
        openCommon[openCount] = false;
        openPeriod[openCount++] = period;
        if (i + 1 < count)
        {
            openCommon[openCount] = true;
            openPeriod[openCount++] = 2.0f * period;   // with the string a fifth above (2:3)
        }
    }
}

void PitchDetector::follow (const PitchDetector& other) noexcept
{
    tauLo = other.tauLo;
    tauHi = std::min (other.tauHi, absTauHi - 2);
    windowPeriods = other.windowPeriods;
    minWindow = std::min (other.minWindow, maxMinWindow);
    openCount = other.openCount;
    for (int i = 0; i < openCount; ++i)
    {
        openPeriod[i] = other.openPeriod[i];
        openCommon[i] = other.openCommon[i];
    }
    updateNeed();
}

const PitchDetector::Candidate* PitchDetector::openStringCheck (const Candidate* chosen, const float* y, int n, float hintPeriod) noexcept
{
    const float tau = chosen->tau;
    const auto near = [tau] (float period) { return tau <= period * kOpenMatch && tau * kOpenMatch >= period; };
    bool atOpen = false;
    float common = 0.0f;   // 2.3.1: the common period of two strings the chosen one is, or is twice
    for (int i = 0; i < openCount; ++i)
    {
        if (near (openPeriod[i]))
        {
            atOpen = true;
            if (openCommon[i])
                common = tau;
        }
        else if (openCommon[i] && near (2.0f * openPeriod[i]) && common <= 0.0f)
        {
            common = 0.5f * tau;
        }
    }
    if (! atOpen && ! (common > 0.0f))
        return chosen;

    // two periods (or as many whole ones as there are) of the newest samples
    int length = (int) std::lround (2.0f * tau);
    if (length > n)
        length = (int) std::floor ((float) n / tau) * (int) tau;
    if (length < 16)
        return chosen;
    const float* x = y + (n - length);

    const Candidate* shorter = nullptr;
    double shorterPower = 0.0;
    int shorterK = 0;
    for (const auto& c : candidates)
    {
        if (&c == chosen || c.value < kOpenMinValue)
            continue;
        const float ratio = tau / c.tau;
        for (int k = 2; k <= 3; ++k)
            if (std::abs (ratio - (float) k) < kOpenRatioTolerance * (float) k
                && (shorter == nullptr || c.value > shorter->value))
            {
                shorter = &c;
                shorterK = k;
                shorterPower = partialPower (x, length, (double) k / (double) tau);
            }
    }
    const double fundamental = partialPower (x, length, 1.0 / (double) tau);
    if (shorter != nullptr && fundamental * kOpenWeakPower < shorterPower)
    {
        if (atOpen)
            return shorter;
        // 2.3.1: at twice a common period (A2 under open A4 and E5) a third of it is a note a
        // fourth below the lower string (E4 while A4 rings). Its own peak is pulled aside by the
        // ringing string; the period they repeat at gives it exactly.
        commonPart = { tau / (float) shorterK, shorter->value };
        return &commonPart;
    }

    // 2.3.1: two neighbouring strings a fifth apart ringing together (G3 plucked while D4 still
    // rings): the correlation repeats perfectly only at their common period, and its peak near a
    // half or a third of it is pulled aside by the other string, by up to a tenth, out of reach
    // of the search above. Then the partials at exactly two and three times the common period's
    // frequency decide: the stronger one is the note, if the common period has almost no
    // fundamental of its own and no fifth or seventh partial (a real low note has all of them).
    // The detector may also take twice the common period (open D4 and A4 at D2): then neither
    // it nor the common period itself has a fundamental.
    if (! (common > 0.0f))
        return chosen;
    const double power[2] = { partialPower (x, length, 2.0 / (double) common),
                              partialPower (x, length, 3.0 / (double) common) };
    const double bestPower = std::max (power[0], power[1]);
    int bestK = power[1] > power[0] ? 3 : 2;
    // The note already sounding stays the one reported while the other string is not clearly
    // stronger, in a transition too: a double stop on two open strings does not swap with the
    // balance of the bow.
    if (hintPeriod > 0.0f)
        for (int k = 2; k <= 3; ++k)
            if (k != bestK && std::abs (common / (float) k - hintPeriod) <= hintPeriod * (kOpenMatch - 1.0f)
                && power[k - 2] * kCommonTiePower >= bestPower)
                bestK = k;
    // A note a fourth above the upper string (G4 while D4 rings) repeats at the same common
    // period. Then the lower string's fundamental is missing while its octave is there.
    if (bestK == 3 && power[0] * kOpenWeakPower < bestPower
        && partialPower (x, length, 4.0 / (double) common) * kOpenWeakPower >= bestPower)
        return chosen;
    const double commonFundamental = common < tau ? partialPower (x, length, 1.0 / (double) common) : fundamental;
    if (! (std::max (fundamental, commonFundamental) * kOpenWeakPower < bestPower))
        return chosen;
    // At twice the common period the pair has partials only at its even multiples. An odd one
    // is a note a fourth below the lower string (E4 while A4 rings repeats at A2 as well).
    if (common < tau
        && ! (std::max (partialPower (x, length, 3.0 / (double) tau), partialPower (x, length, 5.0 / (double) tau)) * kOpenWeakPower < bestPower))
        return chosen;
    // Two strings a fifth apart have partials only at multiples of two and three of the common
    // frequency. A fifth or seventh partial means a real low note, or another pair sharing that
    // period (an open G3 ringing under E4, 3:5, repeats at C2 like C3 and G3 together).
    if (! (std::max (partialPower (x, length, 5.0 / (double) common), partialPower (x, length, 7.0 / (double) common)) * kOpenWeakPower < bestPower))
        return chosen;
    const float part = common / (float) bestK;
    const int at = (int) std::lround (part);
    if (at - 1 < tauLo || at + 1 > tauHi)
        return chosen;
    float value = std::max (nsdf[(size_t) at], std::max (nsdf[(size_t) at - 1], nsdf[(size_t) at + 1]));
    value = std::max (value, std::min (chosen->value, kCommonClarity));
    if (value < kOpenMinValue)
        return chosen;
    commonPart = { part, value };
    return &commonPart;
}

void PitchDetector::setWindow (float periods, float minWindowMs) noexcept
{
    windowPeriods = std::min (std::max (periods, 0.5f), kLargestWindowPeriods);
    minWindow = std::min (std::max (8, (int) std::lround (fs * (double) minWindowMs * 0.001)), maxMinWindow);
    updateNeed();
}

int PitchDetector::windowFor (int tau) const noexcept
{
    return std::max (minWindow, (int) std::ceil (windowPeriods * (float) tau));
}

void PitchDetector::updateNeed() noexcept
{
    need = std::min (keep, tauHi + 1 + windowFor (tauHi + 1));
    for (int tau = 0; tau <= tauHi + 1 && tau < (int) windows.size(); ++tau)
        windows[(size_t) tau] = windowFor (tau);
}

void PitchDetector::reset() noexcept
{
    std::fill (buffer.begin(), buffer.end(), 0.0f);
    std::fill (prefix.begin(), prefix.end(), 0.0);
    writePos = keep; // the history starts out as silence
    total = 0;
    std::fill (rowTau.begin(), rowTau.end(), 0);
}

void PitchDetector::push (const float* samples, int count) noexcept
{
    total += std::max (count, 0);
    const int capacity = (int) buffer.size();
    while (count > 0)
    {
        if (writePos == capacity)
        {
            std::memmove (buffer.data(), buffer.data() + (capacity - keep), (size_t) keep * sizeof (float));
            writePos = keep;
            // 2.2: the running energy starts again with what is kept
            double acc = 0.0;
            for (int i = 0; i < keep; ++i)
            {
                acc += (double) buffer[(size_t) i] * (double) buffer[(size_t) i];
                prefix[(size_t) i + 1] = acc;
            }
        }
        const int n = std::min (count, capacity - writePos);
        std::memcpy (buffer.data() + writePos, samples, (size_t) n * sizeof (float));
        // 2.2: the running energy, kept up to date here instead of summed again at every analysis
        double acc = prefix[(size_t) writePos];
        for (int i = writePos; i < writePos + n; ++i)
        {
            acc += (double) buffer[(size_t) i] * (double) buffer[(size_t) i];
            prefix[(size_t) i + 1] = acc;
        }
        writePos += n;
        samples += n;
        count -= n;
    }
}

double PitchDetector::meanSquare (int count) const noexcept
{
    count = std::min (std::max (count, 1), keep);
    const float* p = buffer.data() + (writePos - count);
    double sum = 0.0;
    for (int i = 0; i < count; ++i)
        sum += (double) p[i] * (double) p[i];
    return sum / (double) count;
}

// 2.2: the correlation of one block (absolute block index) with the lags
// from..tauHi + 1, from the cache or computed now. y[0..n) are the newest n
// samples; the history before y holds at least one more block.
const float* PitchDetector::blockRow (long long index, int from, const float* y, int n) noexcept
{
    const int slot = (int) (((index % rowCount) + rowCount) % rowCount);
    float* row = rows.data() + (size_t) slot * (size_t) rowLength;
    const int last = tauHi + 1;
    if (rowBlock[(size_t) slot] == index && rowFrom[(size_t) slot] <= from && rowTau[(size_t) slot] >= last)
        return row;

    // whole tiles of 16 lags: the row and the history have room for the lags past the last
    const float* a = y + (n - (int) (total - index * block));
    for (int tau = from; tau <= last; tau += 16)
        blockLags16 (a, block, tau, row);
    rowBlock[(size_t) slot] = index;
    rowFrom[(size_t) slot] = from;
    rowTau[(size_t) slot] = last;
    return row;
}

// 2.2: corr[tau] = sum of y[i] * y[i - tau] over the window of tau that ends with
// the newest sample, for tau = 1..tauHi + 1. A window is: the newest h samples
// (a block not yet complete, none when the analysis follows every block), the
// complete blocks from the cache, and part of the oldest block - computed
// directly, or as its cached row minus the part outside the window, whichever
// is shorter. Windows shorter than a block are computed directly.
void PitchDetector::correlate (const float* y, int n) noexcept
{
    const int h = (int) (total % block);
    const long long newest = total / block - 1;
    const int last = tauHi + 1;
    const int* w = windows.data();
    float* c = corr.data();

    int first = 1;
    for (; first <= last && w[first] - h < block; ++first)
    {
        const float* a = y + (n - w[first]);
        c[first] = dotProduct (a, a - first, w[first]);
    }
    if (first > last)
        return;

    // every block a window reaches into, the oldest one included
    const int blocks = std::min ((w[last] - h) / block + 1, rowCount - 1);
    for (int k = 0; k < blocks; ++k)
        rowPtr[(size_t) k] = blockRow (newest - k, first, y, n);

    // Block by block: the lags whose window holds exactly k complete blocks get their part
    // of block k (the oldest one they reach into); the longer ones get all of block k.
    std::fill (c + first, c + last + 1, 0.0f);
    for (int k = 0, from = first; from <= last; ++k)
    {
        int to = from;
        while (to <= last && w[to] - h < (k + 1) * block)
            ++to;

        // The part is the newest `part` samples of block k: directly, or as the block's row
        // minus the rest, whichever is shorter.
        const float* row = rowPtr[(size_t) k];
        const float* blockStart = y + (n - h - (k + 1) * block);
        for (int tau = from; tau < to; ++tau)
        {
            const int part = w[tau] - h - k * block;
            if (part <= 0)
                continue;
            if (2 * part <= block)
                c[tau] += shortDot (blockStart + (block - part), blockStart + (block - part) - tau, part);
            else
                c[tau] += row[tau] - shortDot (blockStart, blockStart - tau, block - part);
        }

        addRow (c, row, to, last);
        from = to;
    }

    if (h > 0)
        for (int tau = first; tau <= last; ++tau)
            c[tau] += dotProduct (y + (n - h), y + (n - h - tau), h);
}

// Sharpens a short period by following its multiples: the peak near m periods
// is located just as precisely in samples, so the period itself becomes m times
// more precise. This is what keeps very high notes from jittering.
float PitchDetector::refine (float tau, float value) const noexcept
{
    const int limit = std::min (refineLimit, tauHi);
    double estimate = tau;

    for (int m = 2; (double) m * estimate <= (double) limit; ++m)
    {
        const int centre = (int) std::lround ((double) m * estimate);
        const int half = std::max (1, (int) std::floor (0.25 * estimate));
        const int lo = std::max (2, centre - half), hi = std::min (limit, centre + half);
        if (lo >= hi)
            break;

        int peak = lo;
        for (int t = lo + 1; t <= hi; ++t)
            if (nsdf[(size_t) t] > nsdf[(size_t) peak])
                peak = t;

        const float v0 = nsdf[(size_t) peak - 1], v1 = nsdf[(size_t) peak], v2 = nsdf[(size_t) peak + 1];
        if (v1 < v0 || v1 < v2 || v1 < 0.6f * value)
            break; // no clean peak here, keep what we have

        const float denom = v0 - 2.0f * v1 + v2;
        float offset = denom < -1.0e-9f ? 0.5f * (v0 - v2) / denom : 0.0f;
        offset = std::min (0.5f, std::max (-0.5f, offset));
        estimate = ((double) peak + (double) offset) / (double) m;
    }

    return (float) estimate;
}

PitchDetector::Result PitchDetector::analyse (float hintPeriod, bool preferHint, int onsetSamples) noexcept
{
    Result result;
    if (onsetSamples > 0)
    {
        if (onsetSamples < minWindow + tauLo + 1)
            return result;
        hintPeriod = 0.0f;
    }
    const int n = need;
    const float* y = buffer.data() + (writePos - n);
    const double* prefix = this->prefix.data() + (writePos - n);   // 2.2: sums of squares up to y[i]

    if (prefix[(size_t) n] - prefix[(size_t) (n - minWindow)] < kSilenceMeanSquare * (double) minWindow)
        return result;

    // Normalised square-difference function, 1 = perfectly periodic at this lag.
    // It is needed from lag 1 on, because the lobe around lag 0 must be skipped.
    nsdf[0] = 1.0f;
    correlate (y, n);
    for (int tau = 1; tau <= tauHi + 1; ++tau)
    {
        const int w = windows[(size_t) tau];
        // Both sides of the comparison have to fit after the transient.
        // Mark older lags ineligible here, including for octave checks and refinement.
        if (onsetSamples > 0 && w + tau > onsetSamples)
        {
            nsdf[(size_t) tau] = 0.0f;
            continue;
        }
        const double r = (double) corr[(size_t) tau];
        const double m = (prefix[(size_t) n] - prefix[(size_t) (n - w)])
                       + (prefix[(size_t) (n - tau)] - prefix[(size_t) (n - tau - w)]);
        nsdf[(size_t) tau] = m > 1.0e-12 ? (float) (2.0 * r / m) : 0.0f;
    }

    // Key maxima: the highest point of every positive lobe after the function
    // has dipped below zero for the first time. The ripple that resonances of
    // bridge and pickup put on top of the lag-0 lobe is skipped this way, so a
    // bright low note cannot be mistaken for a high one.
    candidates.clear();
    float best = 0.0f;
    {
        int tau = 1;
        while (tau <= tauHi && nsdf[(size_t) tau] > 0.0f)
            ++tau;

        while (tau <= tauHi)
        {
            while (tau <= tauHi && nsdf[(size_t) tau] <= 0.0f)
                ++tau;
            if (tau > tauHi)
                break;

            int peak = tau;
            while (tau <= tauHi && nsdf[(size_t) tau] > 0.0f)
            {
                if (nsdf[(size_t) tau] > nsdf[(size_t) peak])
                    peak = tau;
                ++tau;
            }

            const float v0 = nsdf[(size_t) peak - 1], v1 = nsdf[(size_t) peak], v2 = nsdf[(size_t) peak + 1];
            const bool insideRange = peak >= tauLo && peak <= tauHi
                                  && (onsetSamples <= 0 || peak + 1 + windows[(size_t) peak + 1] <= onsetSamples);
            const bool isMaximum = v1 >= v0 && v1 >= v2; // false when the lobe is cut off by the range limit
            if (insideRange && isMaximum && v1 > kMinPeakValue)
            {
                const float denom = v0 - 2.0f * v1 + v2;
                float offset = denom < -1.0e-9f ? 0.5f * (v0 - v2) / denom : 0.0f;
                offset = std::min (0.5f, std::max (-0.5f, offset));
                const float value = v1 - 0.25f * (v0 - v2) * offset;
                candidates.push_back ({ (float) peak + offset, value });
                best = std::max (best, value);
            }
        }
    }

    if (candidates.empty() || best < kMinClarity)
    {
        result.clarity = std::min (1.0f, std::max (0.0f, best));
        return result;
    }

    // The shortest lag that is nearly as periodic as the best one...
    const Candidate* chosen = nullptr;
    for (const auto& c : candidates)
    {
        if (c.value >= best * kOctaveRatio)
        {
            chosen = &c;
            break;
        }
    }

    // ...moved to the top of its group if a neighbouring lobe is higher.
    if (chosen != nullptr)
    {
        const float limit = chosen->tau * kNeighbourRatio;
        for (const Candidate* c = chosen + 1; c < candidates.data() + candidates.size() && c->tau <= limit; ++c)
            if (c->value > chosen->value)
                chosen = c;
    }

    // How periodic is the signal still at the period of the sounding note?
    if (hintPeriod > 0.0f)
    {
        const int lo = std::max (1, (int) std::floor (hintPeriod / 1.03f));
        const int hi = std::min (tauHi, (int) std::ceil (hintPeriod * 1.03f));
        float v = 0.0f;
        for (int t = lo; t <= hi; ++t)
            v = std::max (v, nsdf[(size_t) t]);
        result.hintClarity = std::min (1.0f, v);
    }

    // Continuity with the note that is already sounding.
    if (hintPeriod > 0.0f && preferHint)
    {
        const Candidate* nearHint = nullptr;
        for (const auto& c : candidates)
        {
            const float ratio = c.tau > hintPeriod ? c.tau / hintPeriod : hintPeriod / c.tau;
            if (ratio <= kHintTolerance && c.value >= best * kHintRatio
                && (nearHint == nullptr || c.value > nearHint->value))
                nearHint = &c;
        }

        if (nearHint != nullptr && chosen != nullptr && chosen != nearHint)
        {
            const bool chosenIsShorter = chosen->tau < nearHint->tau;
            if (! chosenIsShorter || chosen->value < best * kStrictRatio)
                chosen = nearHint;
        }
    }

    if (chosen == nullptr)
        return result;

    // 2.2: a neighbouring or sympathetic open string sounding along makes the
    // signal repeat at that string's period, or at the common period of two
    // neighbouring strings. Is the chosen one such a period with almost no
    // fundamental of its own? Then a half or a third of it is the played note.
    if (openCount > 0 && (onsetSamples <= 0 || onsetSamples >= n))
        chosen = openStringCheck (chosen, y, n, hintPeriod);

    // Does a period two or three times as long fit clearly better? Then the
    // chosen one may be an overtone (a bowed string can start with a squeak).
    // 2.3.1: not when the longer one was just found to be the common period of
    // two strings, with hardly any fundamental of its own.
    for (const auto& c : candidates)
    {
        if (chosen == &commonPart)
            break;
        const float ratio = c.tau / chosen->tau;
        const bool multiple = std::abs (ratio - 2.0f) < 0.06f || std::abs (ratio - 3.0f) < 0.09f;
        if (multiple && chosen->value < c.value * kDoubtRatio)
            result.octaveDoubt = true;
    }

    // 2.3.1: is the sounding note's own fundamental still there under an estimate above it?
    // An overtone taking over as a string rings out leaves it, a new note does not.
    if (hintPeriod > 0.0f && chosen->tau * kAboveHint < hintPeriod)
    {
        int length = (int) std::lround (2.0f * hintPeriod);
        if (length > n)
            length = (int) std::lround (std::floor ((float) n / hintPeriod) * hintPeriod);
        if (length >= 16)
        {
            const float* x = y + (n - length);
            const double own = partialPower (x, length, 1.0 / (double) hintPeriod);
            const double estimate = partialPower (x, length, 1.0 / (double) chosen->tau);
            result.hintFundamentalDb = (float) (10.0 * std::log10 ((own + 1.0e-20) / (estimate + 1.0e-20)));
        }
    }

    result.valid = true;
    // 2.3.1: the note under a common period is exact already: sharpening it against its own
    // multiples would let the other string pull it aside
    // A multiple cut off at the onset boundary is not a refinement peak.
    const bool partialAttack = onsetSamples > 0 && onsetSamples < n;
    result.period = chosen == &commonPart || partialAttack ? chosen->tau : refine (chosen->tau, chosen->value);
    result.clarity = std::min (1.0f, std::max (0.0f, chosen->value));
    return result;
}

} // namespace vm
