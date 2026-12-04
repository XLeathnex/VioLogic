#include "DoubleString.h"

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
    constexpr int    kOnAnalyses = 4;          // a second note starts after this many analyses in a row
    constexpr int    kOffAnalyses = 4;         // ... and ends after this many without it
    constexpr int    kSwitchAnalyses = 6;      // a sounding second note moves to another after this many
    constexpr int    kOctaveSwitchAnalyses = 12;   // ... to its own octave (a weak fundamental read either way)
    constexpr int    kOctaves[5] = { -24, -12, 0, 12, 24 };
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
    fresh = false;
    pairAgree = 0;
    pairNotes[0] = pairNotes[1] = -1;
    second = pending = -1;
    secondPitch = pendingPitch = 0.0f;
    agree = misses = voiceCount = 0;
    std::fill (std::begin (stageMain), std::end (stageMain), false);
    std::fill (std::begin (stageHarmony), std::end (stageHarmony), false);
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
    if (sinceAnalysis < step)
        return false;

    sinceAnalysis = 0;
    if (wanted)
        analyse (s);
    else
        found = Pitches();
    fresh = true;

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
    return wanted;
}

bool DoubleString::stablePair (float& lower, float& upper) const noexcept
{
    if (pairAgree < kPairAnalyses || found.count != 2)
        return false;
    lower = std::min (found.pitch[0], found.pitch[1]);
    upper = std::max (found.pitch[0], found.pitch[1]);
    return true;
}

//==============================================================================
void DoubleString::fft (int n) noexcept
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
    for (int len = 2; len <= n; len <<= 1)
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

void DoubleString::analyse (const Settings& s) noexcept
{
    ++analysisCount;
    found = Pitches();
    peakCount = 0;

    const int lowest  = clampi (s.lowestNote, kAbsLowestNote, kAbsHighestNote - 12);
    const int highest = clampi (s.highestNote, lowest + 12, kAbsHighestNote);
    const float a4 = std::isfinite (s.a4Hz) ? std::min (std::max (s.a4Hz, kMinA4Hz), kMaxA4Hz) : 440.0f;

    // Low strings need the longer window to tell their partials apart.
    const int n = lowest < 48 ? kMaxFft : kMaxFft / 2;
    if (filled < n)
        return;

    const int stride = kMaxFft / n;
    int at = (ringPos - n) & (kMaxFft - 1);
    for (int i = 0; i < n; ++i)
    {
        re[(size_t) i] = ring[(size_t) at] * window[(size_t) (i * stride)];
        im[(size_t) i] = 0.0f;
        at = (at + 1) & (kMaxFft - 1);
    }
    fft (n);

    binHz = (float) (fsD / n);
    fLo = noteToHz ((float) lowest - 0.5f, a4);
    fHi = std::min (noteToHz ((float) highest + 0.5f, a4), (float) (0.2 * fsD));
    fTop = std::min (kTopHz, (float) (0.45 * fsD));
    const int kLo = std::max (1, (int) (0.8f * fLo / binHz));
    const int kHi = std::min (n / 2 - 1, (int) (fTop / binHz) + 1);
    if (kHi - kLo < 4)
        return;

    const float toFullScale = 4.0f / (float) n;   // a full-scale sine reads 0 dB
    float maxDb = -200.0f;
    for (int k = kLo - 1; k <= kHi + 1; ++k)
    {
        const float mag = toFullScale * std::sqrt (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]);
        db[(size_t) k] = 20.0f * std::log10 (mag + 1.0e-9f);
        if (k >= kLo && k <= kHi)
            maxDb = std::max (maxDb, db[(size_t) k]);
    }
    if (maxDb < kFloorDbFs)
        return;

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
        return;

    // Candidates: each strong partial as the 1st to 4th harmonic of a note in range.
    float candidates[4 * kMaxPeaks];
    int candidateCount = 0;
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

    // The first note: the strongest harmonic series.
    Fit first;
    for (int i = 0; i < candidateCount; ++i)
    {
        const Fit f = fitRefined (candidates[i], 0, 1.0f);
        if (f.score > first.score)
            first = f;
    }
    if (first.hits < 1 || first.score < 0.5f)
        return;

    found.count = 1;
    found.pitch[0] = hzToNote (first.f0, a4);
    found.salience[0] = first.score;
    found.ownDb[0] = first.ownDb - maxDb;

    // The second note: the strongest series among the rest, on partials of its own.
    Fit other;
    for (int i = 0; i < candidateCount; ++i)
    {
        if (std::abs (hzToNote (candidates[i], a4) - found.pitch[0]) < 0.7f)
            continue;
        const Fit f = fitRefined (candidates[i], first.used, kShared);
        if (f.fresh >= 2 && f.freshLow >= 1 && f.score >= kMinSecondScore && f.score >= kMinSecondRatio * first.score
            && f.ownDb >= maxDb - kSecondLevelDb && f.score > other.score)
            other = f;
    }

    if (other.hits > 0)
    {
        found.count = 2;
        found.pitch[1] = hzToNote (other.f0, a4);
        found.salience[1] = other.score;
        found.ownDb[1] = other.ownDb - maxDb;
    }
}

//==============================================================================
void DoubleString::noteOn (int channel, int note, int velocity, int offset, MidiEventList& out) noexcept
{
    MidiEvent e;
    e.sampleOffset = offset;
    e.size = 3;
    e.bytes[0] = (uint8_t) (0x90 | channel);
    e.bytes[1] = (uint8_t) note;
    e.bytes[2] = (uint8_t) clampi (velocity, 1, 127);
    out.push_back (e);
}

void DoubleString::noteOff (int channel, int note, int offset, MidiEventList& out, size_t from) noexcept
{
    MidiEvent e;
    e.sampleOffset = offset;
    e.size = 3;
    e.bytes[0] = (uint8_t) (0x80 | channel);
    e.bytes[1] = (uint8_t) note;
    e.bytes[2] = 0;

    // The stage starts this very note in this hop: the note-off goes before its note-on.
    for (size_t i = from; i < out.size(); ++i)
    {
        const MidiEvent& o = out[i];
        if (o.size >= 3 && o.bytes[0] == (uint8_t) (0x90 | channel) && o.bytes[1] == (uint8_t) note && o.bytes[2] > 0)
        {
            if (out.size() < out.capacity())   // never allocates; without room the stage's note-on takes the key over
            {
                e.sampleOffset = o.sampleOffset;
                out.insert (out.begin() + (std::ptrdiff_t) i, e);
            }
            return;
        }
    }
    out.push_back (e);
}

void DoubleString::learnStage (const MidiEventList& out, size_t from) noexcept
{
    for (size_t i = from; i < out.size(); ++i)
    {
        const MidiEvent& e = out[i];
        if (e.size < 3)
            continue;
        const int type = e.bytes[0] & 0xF0, channel = e.bytes[0] & 0x0F, note = e.bytes[1] & 0x7F;
        bool* map = channel == mainChannel ? stageMain : (channel == harmonyChannel ? stageHarmony : nullptr);
        if (map == nullptr)
            continue;

        if (type == 0x90 && e.bytes[2] > 0)
        {
            map[note] = true;
            if (channel == mainChannel)
                mainVelocity = e.bytes[2];
            else
            {
                harmonyVelocity = e.bytes[2];
                harmonyKnown = true;
            }
        }
        else if (type == 0x80 || type == 0x90)
        {
            map[note] = false;
        }
        else if (type == 0xB0 && (e.bytes[1] == 123 || e.bytes[1] == 120))
        {
            std::fill (map, map + 128, false);
        }
    }
}

void DoubleString::end (int offset, MidiEventList& out) noexcept
{
    if (second >= 0)
        noteOff (mainChannel, second, offset, out, out.size());
    for (int i = 0; i < voiceCount; ++i)
        noteOff (harmonyChannel, voices[i], offset, out, out.size());
    second = pending = -1;
    agree = misses = voiceCount = 0;
}

void DoubleString::midi (const Settings& s, const Main& main, int offset, MidiEventList& out, size_t stageStart) noexcept
{
    const int mc = clampi (s.midiChannel, 1, 16) - 1;
    const int hc = clampi (s.triadChannel, 1, 16) - 1;
    if (mc != mainChannel || hc != harmonyChannel)
    {
        end (offset, out);
        mainChannel = mc;
        harmonyChannel = hc;
        std::fill (std::begin (stageMain), std::end (stageMain), false);
        std::fill (std::begin (stageHarmony), std::end (stageHarmony), false);
    }
    const bool sameChannel = mc == hc;
    bool* harmonyMap = sameChannel ? stageMain : stageHarmony;

    // What the stage holds: its events of this hop, and its notes now (after switching on).
    learnStage (out, stageStart);
    if (main.note >= 0 && main.note < 128)
        stageMain[main.note] = true;
    for (int i = 0; i < main.harmonyCount; ++i)
        if (main.harmony[i] >= 0 && main.harmony[i] < 128)
            harmonyMap[main.harmony[i]] = true;

    // MPE has no shared main channel for a second note.
    if (! main.sounding || s.mpe)
    {
        if (second >= 0 || voiceCount > 0)
        {
            if (second >= 0)
                noteOff (mc, second, offset, out, stageStart);
            second = -1;
            if (! s.freezeHarmony)
            {
                for (int i = 0; i < voiceCount; ++i)
                    noteOff (hc, voices[i], offset, out, stageStart);
                voiceCount = 0;
            }
        }
        pending = -1;
        agree = misses = 0;
        fresh = false;
        return;
    }

    // The stage took the key of the second note (a new main note or one still ringing).
    if (second >= 0 && stageMain[second])
    {
        noteOff (mc, second, offset, out, stageStart);
        second = -1;
        misses = 0;
    }

    if (fresh)
    {
        fresh = false;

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
            int pick = -1;
            if (isMain (a) != isMain (b))
                pick = isMain (a) ? 1 : 0;
            else if (! isMain (a) && nearMain (a) != nearMain (b))
                pick = nearMain (a) ? 1 : 0;
            if (pick >= 0)
            {
                candidate = pick == 0 ? a : b;
                candidatePitch = found.pitch[pick];
            }
        }
        if (candidate == main.note || candidate < 0 || candidate > 127)
            candidate = -1;

        if (candidate >= 0 && candidate == pending)
            ++agree;
        else
        {
            pending = candidate;
            agree = candidate >= 0 ? 1 : 0;
        }
        pendingPitch = candidatePitch;

        if (second >= 0)
        {
            if (candidate == second)
            {
                misses = 0;
                secondPitch = candidatePitch;
            }
            else if (++misses >= kOffAnalyses)
            {
                noteOff (mc, second, offset, out, stageStart);
                second = -1;
                misses = 0;
            }
        }

        // Nothing new on a frozen solo track.
        const int needed = second < 0 ? kOnAnalyses
                         : (std::abs (candidate - second) % 12 == 0 ? kOctaveSwitchAnalyses : kSwitchAnalyses);
        if (candidate >= 0 && candidate != second && agree >= needed && ! s.freezeSolo && ! stageMain[candidate])
        {
            if (second >= 0)
                noteOff (mc, second, offset, out, stageStart);
            second = candidate;
            secondPitch = pendingPitch;
            misses = 0;
            noteOn (mc, second, mainVelocity, offset, out);
        }
    }

    // Its octave voices on the harmony channel (nothing changes there while the harmony is frozen).
    if (s.freezeHarmony)
        return;

    int want[5];
    int wantCount = 0;
    if (second >= 0 && s.triad)
    {
        const uint64_t mask = voicingMask (s) & kOctaveBits;
        for (int o : kOctaves)
        {
            if ((mask & scale::maskBit (o)) == 0 || (o == 0 && (! s.rootInHarmony || sameChannel)))
                continue;
            const int v = second + o;
            if (v < 0 || v > 127 || harmonyMap[v] || (sameChannel && (v == main.note || v == second)))
                continue;
            want[wantCount++] = v;
        }
    }

    int kept = 0;
    for (int i = 0; i < voiceCount; ++i)
    {
        const int v = voices[i];
        if (std::find (want, want + wantCount, v) != want + wantCount)
            voices[kept++] = v;
        else
            noteOff (hc, v, offset, out, stageStart);
    }
    voiceCount = kept;

    const int velocity = harmonyKnown ? harmonyVelocity
                                      : (int) std::lround (mainVelocity * (1.0f + std::min (0.0f, std::max (-0.5f, s.harmonyOffset))));
    for (int i = 0; i < wantCount && voiceCount < 5; ++i)
    {
        if (std::find (voices, voices + voiceCount, want[i]) != voices + voiceCount)
            continue;
        voices[voiceCount++] = want[i];
        noteOn (hc, want[i], velocity, offset, out);
    }
}

} // namespace vm
