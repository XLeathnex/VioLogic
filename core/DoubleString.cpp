#include "DoubleString.h"
#include "Calibration.h"   // 2.3: calib::Instrument, the open strings

#include <algorithm>
#include <cmath>
#include <iterator>

namespace vm
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kAnalysisRate = 12000.0;  // the spectrum is taken at about this rate
    constexpr double kStepSec = 0.0107;        // one analysis every 10.7 ms
    constexpr float  kRangeDb = 45.0f;         // partials down to this far below the strongest count
    constexpr float  kFloorDbFs = -75.0f;      // a spectrum whose strongest partial is below this is silence
    constexpr int    kMaxHarmonics = 12;
    constexpr float  kTopHz = 4500.0f;         // partials above this are not used
    constexpr float  kTolerance = 0.025f;      // a partial this far from its harmonic still belongs to it (43 cents)
    constexpr float  kMissPenalty = 0.35f;     // an expected harmonic that is not there
    constexpr float  kMissFundamental = 0.5f;  // ... the fundamental itself
    constexpr float  kShared = 0.3f;           // a partial of the first note counts this much for the second
    constexpr float  kFreshSalience = 0.25f;   // a partial of its own (about 34 dB below the strongest at most)
    constexpr float  kMinSecondScore = 1.0f;
    constexpr float  kMinSecondRatio = 0.2f;   // of the first note's score
    constexpr float  kSecondLevelDb = 6.0f;    // its strongest own partial at most this far under the strongest of all:
                                               // a bowed second string, not a neighbour ringing along
    constexpr float  kStoppedLevelDb = 9.0f;  // 2.3: ... for a note that is no open string (it cannot ring along
                                               // sympathetically; bowed double stops are often 4 to 10 dB apart)
    constexpr float  kOpenToleranceSemis = 0.35f;   // 2.3: this close to an open string counts as one
    constexpr int    kOnAnalyses = 4;          // a second note starts after this many analyses in a row
    constexpr int    kOffAnalyses = 4;         // ... and ends after this many without it
    constexpr int    kSwitchAnalyses = 6;      // a sounding second note moves to another after this many
    constexpr int    kOctaveSwitchAnalyses = 12;   // ... to its own octave (a weak fundamental read either way)
    constexpr int    kPairAnalyses = 2;        // the same two notes this often in a row: a double stop

    inline float hzToNote (float hz, float a4) noexcept { return 69.0f + 12.0f * std::log2 (hz / a4); }
    inline float noteToHz (float note, float a4) noexcept { return a4 * std::exp2 ((note - 69.0f) / 12.0f); }
    inline int clampi (int x, int lo, int hi) noexcept { return std::min (hi, std::max (lo, x)); }
}

//==============================================================================
Settings DoubleString::restrict (const Settings& s) noexcept
{
    Settings e = s;
    e.freeVoicing   = voicingMask (s) & kOctaveBits;
    e.voicing       = scale::kFreeVoicing;
    e.voicingEdited = false;
    e.harmonyMode   = HarmonyMode::Chromatic;
    e.harmonySource = HarmonySource::FixedKey;
    e.jumpGuard     = false;
    e.glissLock     = false;   // 2.2: the OctaveShifter cannot hold a note, so neither does the MIDI harmony
    return e;
}

unsigned DoubleString::octaveShifts (const Settings& s) noexcept
{
    const uint64_t mask = voicingMask (s);
    return ((mask & scale::maskBit (-24)) != 0 ? 1u : 0u) | ((mask & scale::maskBit (-12)) != 0 ? 2u : 0u)
         | ((mask & scale::maskBit (12)) != 0 ? 4u : 0u) | ((mask & scale::maskBit (24)) != 0 ? 8u : 0u);
}

bool DoubleString::rootVoice (const Settings& s) noexcept
{
    return s.rootInHarmony && (voicingMask (s) & scale::maskBit (0)) != 0;
}

void DoubleString::prepare (double sampleRate)
{
    fs = sampleRate > 1000.0 ? sampleRate : 48000.0;
    decim = std::max (1, (int) std::lround (fs / kAnalysisRate));
    fsD = fs / (double) decim;
    step = std::max (16, (int) std::lround (fsD * kStepSec));

    analysisCount = 0;
    ring.assign ((size_t) kMaxFft, 0.0f);
    re.assign ((size_t) kMaxFft, 0.0f);
    im.assign ((size_t) kMaxFft, 0.0f);
    db.assign ((size_t) kMaxFft / 2 + 1, -200.0f);
    window.resize ((size_t) kMaxFft);
    for (int i = 0; i < kMaxFft; ++i)
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / kMaxFft));   // periodic Hann
    cosT.resize ((size_t) kMaxFft / 2);
    sinT.resize ((size_t) kMaxFft / 2);
    for (int i = 0; i < kMaxFft / 2; ++i)
    {
        cosT[(size_t) i] = (float) std::cos (2.0 * kPi * i / kMaxFft);
        sinT[(size_t) i] = (float) std::sin (2.0 * kPi * i / kMaxFft);
    }
    reset();
}

void DoubleString::reset() noexcept
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    ringPos = filled = sinceAnalysis = decimPhase = 0;
    decimSum = 0.0f;
    found = Pitches();
    peakCount = 0;
    candidateCount = 0;
    stage = 0;
    fresh = false;
    pairAgree = 0;
    pairNotes[0] = pairNotes[1] = -1;
    lowAgree = 0;
    lowNote = -1;
    lastMain = oldMain = -1;
    oldMainAge = 1000;
    forget();
}

bool DoubleString::push (const float* x, int n, const Settings& s, bool wanted) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        decimSum += x[i];
        if (++decimPhase < decim)
            continue;
        ring[(size_t) ringPos] = decimSum / (float) decim;   // averaging: with the engine's 5 kHz low-pass, enough against aliasing
        ringPos = (ringPos + 1) & (kMaxFft - 1);
        decimSum = 0.0f;
        decimPhase = 0;
        filled = std::min (filled + 1, kMaxFft);
        ++sinceAnalysis;
    }
    // An analysis takes two hops, so no hop carries all of it: the spectrum and its peaks, then the
    // sieves. (Spread wider, the result came later and the tracker lost the double stop on s2-f.)
    bool done = false;
    while (stage > 0 && ! done)
        done = analyseStep();
    if (sinceAnalysis >= step)
    {
        sinceAnalysis = 0;
        while (stage > 0)   // not reached with the engine's hops; never two analyses at once
            done = analyseStep();
        if (wanted && ! analyseBegin (s))
            done = analyseStep();   // the spectrum and its peaks in this hop, the sieves in the next
        else if (wanted)
            done = true;
        else
        {
            found = Pitches();
            done = true;
        }
    }
    if (! done)
        return false;

    fresh = true;
    // 2.3: how long the lowest note found has stayed the same, and the last pair seen
    {
        const int low = found.count == 0 ? -1
                      : (int) std::lround (found.count == 2 ? std::min (found.pitch[0], found.pitch[1]) : found.pitch[0]);
        lowAgree = low >= 0 && low == lowNote ? lowAgree + 1 : (low >= 0 ? 1 : 0);
        lowNote = low;
    }
    if (found.count == 2)
    {
        const int a = (int) std::lround (std::min (found.pitch[0], found.pitch[1]));
        const int b = (int) std::lround (std::max (found.pitch[0], found.pitch[1]));
        pairAgree = a == pairNotes[0] && b == pairNotes[1] ? pairAgree + 1 : 1;
        pairNotes[0] = a;
        pairNotes[1] = b;
    }
    else
    {
        pairAgree = 0;
        pairNotes[0] = pairNotes[1] = -1;
    }
    return true;
}

bool DoubleString::stablePair (float& lower, float& upper) const noexcept
{
    if (pairAgree < kPairAnalyses || found.count != 2)
        return false;
    lower = std::min (found.pitch[0], found.pitch[1]);
    upper = std::max (found.pitch[0], found.pitch[1]);
    return true;
}

bool DoubleString::confirms (float estimate) const noexcept
{
    if (lowAgree < kPairAnalyses)
        return false;
    for (int i = 0; i < found.count; ++i)
        if (std::abs (estimate - found.pitch[i]) < 0.5f)
            return true;
    return false;
}

bool DoubleString::underneath (float estimate, float& lowest) const noexcept
{
    if (lowAgree < kPairAnalyses || found.count == 0)
        return false;
    lowest = found.count == 2 ? std::min (found.pitch[0], found.pitch[1]) : found.pitch[0];
    const float upper = found.count == 2 ? std::max (found.pitch[0], found.pitch[1]) : lowest;
    return estimate < lowest - 6.5f && subharmonic (estimate, lowest, upper);
}

bool DoubleString::isOpen (float note) const noexcept
{
    for (int i = 0; i < openCount; ++i)   // also an octave or two up: a ringing string's weak fundamental read there
        for (int up = 0; up <= 24; up += 12)
            if (std::abs (note - (float) (openNotes[i] + up)) < kOpenToleranceSemis)
                return true;
    return false;
}

bool DoubleString::subharmonic (float note, float lower, float upper) noexcept
{
    const auto whole = [note] (float over) {
        const float r = std::exp2 ((over - note) / 12.0f), k = std::round (r);
        return k >= 2.0f && k <= 8.0f && std::abs (r - k) <= 0.04f * k;
    };
    return whole (lower) && whole (upper);
}

//==============================================================================
void DoubleString::fftReorder (int n) noexcept
{
    float* r = re.data();
    float* m = im.data();
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
        {
            std::swap (r[i], r[j]);
            std::swap (m[i], m[j]);
        }
    }
}

void DoubleString::fftStages (int n, int fromLen, int toLen) noexcept
{
    float* r = re.data();
    float* m = im.data();
    for (int len = fromLen; len <= std::min (n, toLen); len <<= 1)
    {
        const int half = len >> 1, stride = kMaxFft / len;
        for (int i = 0; i < n; i += len)
        {
            for (int k = 0; k < half; ++k)
            {
                const float wr = cosT[(size_t) (k * stride)], wi = -sinT[(size_t) (k * stride)];
                const int a = i + k, b = a + half;
                const float tr = r[b] * wr - m[b] * wi;
                const float ti = r[b] * wi + m[b] * wr;
                r[b] = r[a] - tr;
                m[b] = m[a] - ti;
                r[a] += tr;
                m[a] += ti;
            }
        }
    }
}

DoubleString::Fit DoubleString::fit (float f0, uint64_t explained, float shared) const noexcept
{
    Fit r;
    r.f0 = f0;
    const int harmonics = std::min (kMaxHarmonics, (int) (fTop / f0));
    if (harmonics < 1)
        return r;

    float score = 0.0f;
    double num = 0.0, den = 0.0;
    for (int h = 1; h <= harmonics; ++h)
    {
        const float target = (float) h * f0;
        const float tolerance = std::max (kTolerance * target, 0.6f * binHz);

        // the peaks are in rising order: the nearest one to the target
        int lo = 0, hi = peakCount;
        while (lo < hi)
        {
            const int mid = (lo + hi) / 2;
            if (peaks[mid].hz < target) lo = mid + 1;
            else                        hi = mid;
        }
        int best = -1;
        float bestDistance = tolerance;
        for (int j = std::max (0, lo - 1); j <= std::min (peakCount - 1, lo); ++j)
        {
            const float d = std::abs (peaks[j].hz - target);
            if (d <= bestDistance && ((r.used >> j) & 1ull) == 0)
            {
                best = j;
                bestDistance = d;
            }
        }

        const float w = 1.0f / std::sqrt ((float) h);
        if (best >= 0)
        {
            const bool isShared = ((explained >> best) & 1ull) != 0;
            const float sal = peaks[best].sal;
            score += w * sal * (isShared ? shared : 1.0f);
            r.used |= 1ull << best;
            r.salience[h - 1] = sal;
            ++r.hits;
            if (! isShared)
                r.ownDb = std::max (r.ownDb, peaks[best].db);
            if (! isShared && sal >= kFreshSalience)
            {
                ++r.fresh;
                if (h <= 4)
                    ++r.freshLow;
            }
            num += (double) sal * h * peaks[best].hz;
            den += (double) sal * h * h;
        }
        else
        {
            score -= w * (h == 1 ? kMissFundamental : kMissPenalty);
        }
    }
    r.harmonics = harmonics;
    r.score = score;
    r.refined = den > 0.0 ? (float) (num / den) : f0;
    return r;
}

DoubleString::Fit DoubleString::fitRefined (float f0, uint64_t explained, float shared) const noexcept
{
    const Fit first = fit (f0, explained, shared);
    if (first.hits < 2 || ! (std::abs (std::log2 (first.refined / f0)) < 0.03f))
        return first;
    const Fit second = fit (first.refined, explained, shared);
    return second.score >= first.score ? second : first;
}

bool DoubleString::analyseBegin (const Settings& s) noexcept
{
    ++analysisCount;
    work = Pitches();
    peakCount = 0;
    stage = 0;

    lowestA = clampi (s.lowestNote, kAbsLowestNote, kAbsHighestNote - 12);
    highestA = clampi (s.highestNote, lowestA + 12, kAbsHighestNote);
    if (lowestA != openFor)   // 2.3: the open strings the lowest note implies (as Engine::configure)
    {
        const calib::Instrument instrument = calib::Instrument::fromLowestNote (lowestA);
        openCount = std::min (instrument.strings, (int) std::size (openNotes));
        for (int i = 0; i < openCount; ++i)
            openNotes[i] = instrument.open[i];
        openFor = lowestA;
    }
    a4A = std::isfinite (s.a4Hz) ? std::min (std::max (s.a4Hz, kMinA4Hz), kMaxA4Hz) : 440.0f;

    // Low strings need the longer window to tell their partials apart.
    fftN = lowestA < 48 ? kMaxFft : kMaxFft / 2;
    if (filled < fftN)
        return finish();

    const int stride = kMaxFft / fftN;
    int at = (ringPos - fftN) & (kMaxFft - 1);
    for (int i = 0; i < fftN; ++i)
    {
        re[(size_t) i] = ring[(size_t) at] * window[(size_t) (i * stride)];
        im[(size_t) i] = 0.0f;
        at = (at + 1) & (kMaxFft - 1);
    }
    fftReorder (fftN);
    fftStages (fftN, 2, kSplitLen);
    stage = 1;
    return false;
}

bool DoubleString::analyseStep() noexcept
{
    const int now = stage;
    stage = now + 1 < kStages ? now + 1 : 0;
    const float a4 = a4A;

    if (now == 1)
    {
        // The rest of the transform, the spectrum, its peaks and the candidates.
        fftStages (fftN, kSplitLen * 2, fftN);
        const int n = fftN;
        binHz = (float) (fsD / n);
        fLo = noteToHz ((float) lowestA - 0.5f, a4);
        fHi = std::min (noteToHz ((float) highestA + 0.5f, a4), (float) (0.2 * fsD));
        fTop = std::min (kTopHz, (float) (0.45 * fsD));
        const int kLo = std::max (1, (int) (0.8f * fLo / binHz));
        const int kHi = std::min (n / 2 - 1, (int) (fTop / binHz) + 1);
        candidateCount = 0;
        if (kHi - kLo < 4)
            return finish();

        const float toFullScale = 4.0f / (float) n;   // a full-scale sine reads 0 dB
        maxDb = -200.0f;
        for (int k = kLo - 1; k <= kHi + 1; ++k)
        {
            const float mag = toFullScale * std::sqrt (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]);
            db[(size_t) k] = 20.0f * std::log10 (mag + 1.0e-9f);
            if (k >= kLo && k <= kHi)
                maxDb = std::max (maxDb, db[(size_t) k]);
        }
        if (maxDb < kFloorDbFs)
            return finish();

        // Peaks in rising order; with too many, the threshold rises until they fit.
        const float floorDb = maxDb - kRangeDb;
        for (float threshold = floorDb; threshold < maxDb; threshold += 3.0f)
        {
            peakCount = 0;
            bool full = false;
            for (int k = kLo; k <= kHi && ! full; ++k)
            {
                const float a = db[(size_t) k - 1], b = db[(size_t) k], c = db[(size_t) k + 1];
                if (! (b > threshold && b > a && b >= c))
                    continue;
                if (peakCount == kMaxPeaks)
                {
                    full = true;
                    break;
                }
                const float d = a - 2.0f * b + c;
                const float delta = d < 0.0f ? std::min (0.5f, std::max (-0.5f, 0.5f * (a - c) / d)) : 0.0f;
                Peak& p = peaks[peakCount++];
                p.hz = ((float) k + delta) * binHz;
                p.db = b - 0.25f * (a - c) * delta;
                p.sal = std::min (1.0f, std::max (0.0f, (p.db - floorDb) / kRangeDb));
            }
            if (! full)
                break;
        }
        if (peakCount == 0)
            return finish();

        // Candidates: each strong partial as the 1st to 4th harmonic of a note in range.
        for (int p = 0; p < peakCount; ++p)
        {
            if (peaks[p].sal < 0.15f)
                continue;
            for (int h = 1; h <= 4; ++h)
            {
                const float c = peaks[p].hz / (float) h;
                if (c < fLo || c > fHi)
                    continue;
                bool seen = false;
                for (int i = 0; i < candidateCount && ! seen; ++i)
                    seen = std::abs (std::log2 (c / candidates[i])) < 0.02f;
                if (! seen)
                    candidates[candidateCount++] = c;
            }
        }
        return false;
    }

    if (now == 2)
    {
        // The first note: the strongest harmonic series.
        firstFit = Fit();
        for (int i = 0; i < candidateCount; ++i)
        {
            const Fit f = fitRefined (candidates[i], 0, 1.0f);
            if (f.score > firstFit.score)
                firstFit = f;
        }
        if (firstFit.hits < 1 || firstFit.score < 0.5f)
            return finish();

        work.count = 1;
        work.pitch[0] = hzToNote (firstFit.f0, a4);
        work.salience[0] = firstFit.score;
        work.ownDb[0] = firstFit.ownDb - maxDb;
        return false;
    }

    // The second note: the strongest series among the rest, on partials of its own.
    if (work.count == 1)
    {
        Fit other;
        for (int i = 0; i < candidateCount; ++i)
        {
            if (std::abs (hzToNote (candidates[i], a4) - work.pitch[0]) < 0.7f)
                continue;
            const Fit f = fitRefined (candidates[i], firstFit.used, kShared);
            const float levelDb = isOpen (hzToNote (f.f0, a4)) ? kSecondLevelDb : kStoppedLevelDb;   // 2.3
            if (f.fresh >= 2 && f.freshLow >= 1 && f.score >= kMinSecondScore && f.score >= kMinSecondRatio * firstFit.score
                && f.ownDb >= maxDb - levelDb && f.score > other.score)
                other = f;
        }

        if (other.hits > 0)
        {
            work.count = 2;
            work.pitch[1] = hzToNote (other.f0, a4);
            work.salience[1] = other.score;
            work.ownDb[1] = other.ownDb - maxDb;
        }
    }
    return finish();
}

bool DoubleString::finish() noexcept
{
    stage = 0;
    found = work;   // the last complete analysis stays until this one is done
    return true;
}

//==============================================================================
int DoubleString::windowAnalyses() const noexcept
{
    return fftN / std::max (1, step);   // analyses until a sound has left the window
}

void DoubleString::forget() noexcept
{
    second = pending = -1;
    secondPitch = pendingPitch = 0.0f;
    agree = misses = 0;
}

void DoubleString::follow (const Main& main) noexcept
{
    if (! main.sounding)
    {
        forget();
        fresh = false;
        lastMain = oldMain = -1;   // 2.3
        return;
    }

    // 2.3: the main note before a step (a run, legato) stays in the analysis window for a while:
    // it is no second note until the window has passed it
    if (main.note != lastMain)
    {
        if (lastMain >= 0)
        {
            oldMain = lastMain;
            oldMainAge = 0;
        }
        lastMain = main.note;
    }

    // The main note took the key of the second note (the stage ended it).
    if (second >= 0 && (second == main.note || second == main.trackerNote))
    {
        second = -1;
        misses = 0;
    }

    if (! fresh)
        return;
    fresh = false;
    if (oldMainAge < 1000)
        ++oldMainAge;

    // Of the two notes found, the one that is not the main note.
    int candidate = -1;
    float candidatePitch = 0.0f;
    if (found.count == 2)
    {
        const int a = (int) std::lround (found.pitch[0]), b = (int) std::lround (found.pitch[1]);
        const auto isMain = [&main] (int x) { return x == main.note || x == main.trackerNote; };
        const auto nearMain = [&main] (int x) {
            return std::abs (x - main.note) <= 1 || (main.trackerNote >= 0 && std::abs (x - main.trackerNote) <= 1);
        };
        // 2.3: a weak low fundamental is often read an octave up, so a note in the main note's
        // pitch class (within two octaves) counts as the main note when neither is the main note itself
        const auto mainClass = [&main] (int x) {
            const auto same = [x] (int m) { return m >= 0 && std::abs (x - m) <= 24 && (x - m) % 12 == 0; };
            return same (main.note) || same (main.trackerNote);
        };
        int pick = -1;
        if (isMain (a) != isMain (b))
            pick = isMain (a) ? 1 : 0;
        else if (! isMain (a) && nearMain (a) != nearMain (b))
            pick = nearMain (a) ? 1 : 0;
        else if (! isMain (a) && mainClass (a) != mainClass (b))
            pick = mainClass (a) ? 1 : 0;
        if (pick >= 0)
        {
            candidate = pick == 0 ? a : b;
            candidatePitch = found.pitch[pick];
        }
    }
    if (candidate == main.note || candidate < 0 || candidate > 127)
        candidate = -1;
    if (candidate >= 0 && candidate == oldMain && std::abs (oldMain - main.note) <= 2 && oldMainAge <= windowAnalyses())   // 2.3: a step
        candidate = -1;
    // 2.3: an octave of the main note is no second note: the piezo's strong even partials (E string)
    // and a weak low fundamental read it there, and its octave voices would double the main note's
    if (candidate >= 0 && main.note >= 0 && candidate != main.note && std::abs (candidate - main.note) % 12 == 0)
        candidate = -1;

    // 2.3: the same pitch class an octave or two away agrees (a weak fundamental read either
    // way); the lower reading is kept, as the sieve rather loses a weak fundamental than invents one
    const auto octaveOf = [] (int x, int y) { return x >= 0 && y >= 0 && std::abs (x - y) <= 24 && (x - y) % 12 == 0; };
    if (candidate >= 0 && octaveOf (candidate, pending))
    {
        ++agree;
        if (candidate <= pending)
        {
            pending = candidate;
            pendingPitch = candidatePitch;
        }
    }
    else
    {
        pending = candidate;
        pendingPitch = candidatePitch;
        agree = candidate >= 0 ? 1 : 0;
    }

    if (second >= 0)
    {
        if (candidate == second)
        {
            misses = 0;
            secondPitch = candidatePitch;
        }
        else if (octaveOf (candidate, second))
            misses = 0;   // 2.3: its octave reading keeps it (the note and its pitch stay)
        else if (++misses >= kOffAnalyses)
        {
            second = -1;
            misses = 0;
        }
    }

    const int needed = second < 0 ? kOnAnalyses
                     : (octaveOf (pending, second) ? kOctaveSwitchAnalyses : kSwitchAnalyses);
    if (pending >= 0 && pending != second && candidate >= 0 && agree >= needed && (second < 0 || ! octaveOf (pending, second) || pending < second))
    {
        second = pending;
        secondPitch = pendingPitch;
        misses = 0;
    }
}

} // namespace vm
