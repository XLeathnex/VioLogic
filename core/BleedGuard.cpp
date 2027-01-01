// ViolinMIDI core - 2.3 open-string bleed suppression (see BleedGuard.h).
#include "BleedGuard.h"
#include "Calibration.h"   // calib::Instrument, the open strings

#include <algorithm>
#include <cmath>

namespace vm
{

namespace
{
    constexpr float  kOpenTolerance = 0.35f;     // semitones: the tracker plays an open string
    constexpr int    kArmHops = 8;               // ... for this many hops (about 11 ms)
    constexpr float  kPeriodFollow = 0.1f;       // P follows the tracked pitch while it stays there
    constexpr double kOpenShareToMask = 0.05;    // the open string makes at least 5 % of the energy
    constexpr double kRestShareToMask = 0.1;     // ... and the rest at least 10 % (less for kEndHops: the mask ends)
    constexpr double kRestShareToReplace = 0.25; // a replacement needs the rest to make a quarter of the energy,
    constexpr double kRestShareOpenNote = 0.5;   // ... half of it when the new note is another open string (it may ring along)
    constexpr double kFallingRatio = 0.5;        // the whole 3 dB under its recent maximum: a stroke ending, no attack
    constexpr double kAttackRiseDb = 6.0;        // an attack: the rest rises 6 dB within kRecent hops ...
    constexpr double kAttackMarginDb = 2.0;      // ... 2 dB more than the whole
    constexpr double kOpenShareGone = 0.01;      // under 1 %: nothing left to mask
    constexpr double kOpenShareDead = 0.003;     // under 0.3 %: the string has died away
    constexpr int    kEndHops = 8;               // the end conditions must hold this long
    constexpr int    kDeadHops = 30;
    constexpr double kRingDecayDbPerSec = 8.0;   // a ringing string loses at least this much
    // a fresh stroke on the open string: the whole rises kRebowRise dB, kRebowMargin dB more than the rest (2.4: below)
    constexpr int    kRebowHoldHops = 45;        // then no mask for 60 ms
    constexpr float  kMinReplaceClarity = 0.8f;  // the comb-filtered estimate must be this clear ...
    constexpr int    kStableHops = 3;            // ... and stay on its note this many hops
    constexpr float  kPeriodMatch = 0.03f;       // half a semitone
    constexpr float  kSameNote = 1.03f;
    // 2.4
    constexpr float  kOpenToleranceCal = 0.15f;  // +-15 cents of a calibrated open string
    constexpr float  kCalPlausible = 1.0f;       // a calibrated f0 more than a semitone off the nominal one is not used
    constexpr double kRebowRise[3]   = { 9.0, 6.0, 4.0 };   // Re-Trigger Low / Medium (2.3) / High
    constexpr double kRebowMargin[3] = { 6.0, 4.0, 2.5 };
    constexpr double kNotchDbPerStrength = 40.0; // the comb's notch depth at strength 1
    constexpr double kNoiseUnderOutDb = 20.0;    // the open string counts as ringing down to 20 dB under Out
    constexpr int    kSumEvery = 4;              // hops between two spectral searches while masking
    constexpr int    kSumPeaks = 6;              // the strongest peaks tried as a sum frequency
    constexpr double kSumCrossDb = 20.0;         // f_target and 2 f_target within this of the peak (strength 75 %)
    constexpr float  kSumOpenCents = 30.0f;      // f_target this close to the open string or a partial of it: rejected
    constexpr int    kSumAgree = 2;              // analyses on the same note before it replaces
    constexpr double kSumDominantDb = 10.0;      // a sum peak within 10 dB of the strongest peak in the range ...
    constexpr double kSumOverFloorDb = 15.0;     // ... and 15 dB over the range's median (a line, not noise)
    constexpr double kPartialOverFloorDb = 10.0; // f_target and 2 f_target 10 dB over that median
    constexpr float  kSumClarity = 0.8f;         // the clarity a replacement by the sum path reports at least

    inline double noteToHz (double note, double a4) noexcept
    {
        return a4 * std::pow (2.0, (note - 69.0) / 12.0);
    }
}

void BleedGuard::prepare (double sampleRate, int hopSize, float absoluteMinHz, float absoluteMaxHz)
{
    fs = sampleRate;
    hop = std::max (1, hopSize);
    detector.prepare (fs, absoluteMinHz, absoluteMaxHz, hop);
    ring.assign ((size_t) kRing, 0.0f);
    comb.assign ((size_t) hop, 0.0f);
    // 2.4: the sum-frequency search (about 46 ms at 44.1 kHz)
    fft.prepare (kSumSize);
    sumRing.assign ((size_t) kSumSize, 0.0f);
    sumRe.assign ((size_t) kSumSize, 0.0f);
    sumIm.assign ((size_t) kSumSize, 0.0f);
    sumPower.assign ((size_t) kSumSize / 2 + 1, 0.0);
    sumScratch.assign ((size_t) kSumSize / 2 + 1, 0.0);
    sumWindow.resize ((size_t) kSumSize);
    for (int i = 0; i < kSumSize; ++i)
        sumWindow[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * (double) i / (double) kSumSize));
    optionsFor = -1;
    ringDecay = std::pow (10.0, -kRingDecayDbPerSec * (double) hop / fs / 10.0);
    reset();
}

void BleedGuard::reset() noexcept
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    ringPos = 0;
    lastHop = -2;
    onOpenHops = 0;
    onOpenString = -1;
    disarm();
}

void BleedGuard::disarm() noexcept
{
    armedString = -1;
    mask = false;
    attackSamples = attackMatches = 0;
    quietHops = goneHops = deadHops = rebowHold = 0;
    hopsFilled = recentFilled = recentPos = 0;
    ringEnergy = 0.0;
    for (int i = 0; i < kHops; ++i)
        hy[i] = hd[i] = 0.0;
    // 2.4
    afterOpenHops = 0;
    windowOver = false;
    decay = false;
    searched = false;
    sumPos = sumFilled = sumCountdown = sumAgree = 0;
    sumHz = targetHz = chosenHz = lastTargetHz = 0.0f;
    targetOk = false;
}

void BleedGuard::configure (const PitchDetector& main, int lowestNote, float a4, int highestNote) noexcept
{
    detector.follow (main);
    a4Hz = a4;
    highest = highestNote;
    ++configureCount;   // 2.4: setOptions maps the calibration onto these strings again
    const calib::Instrument instrument = calib::Instrument::fromLowestNote (lowestNote);
    strings = std::min (instrument.strings, kMaxStrings);
    for (int i = 0; i < strings; ++i)
    {
        openNotes[i] = instrument.open[i];
        openFreq[i] = (float) noteToHz ((double) instrument.open[i], a4);
    }
    disarm();
}

void BleedGuard::setOptions (const Settings& s) noexcept
{
    const float newStrength = std::min (std::max (s.bleedStrength, 0.0f), 1.0f);
    const float newWindow = std::min (std::max (s.bleedWindowMs, 100.0f), 2500.0f);
    const int newRetrigger = std::min (std::max (s.bleedRetrigger, 0), 2);
    bool same = optionsFor == configureCount && newStrength == strength && newWindow == windowMs && newRetrigger == retrigger;
    for (int i = 0; same && i < kMaxStrings; ++i)
        same = s.stringCal[i].openHz == cal[i].openHz && s.stringCal[i].decayMs == cal[i].decayMs;
    if (same)
        return;
    optionsFor = configureCount;
    strength = newStrength;
    windowMs = newWindow;
    retrigger = newRetrigger;
    for (int i = 0; i < kMaxStrings; ++i)
        cal[i] = s.stringCal[i];

    combGain = strength <= 0.0f ? 0.0f : (float) (1.0 - std::pow (10.0, -kNotchDbPerStrength * (double) strength / 20.0));
    restToReplace = std::min (0.6, std::max (0.1, kRestShareToReplace * 0.75 / std::max (0.05, (double) strength)));
    crossDb = kSumCrossDb + 24.0 * ((double) strength - 0.75);   // 50 %: 14 dB, 100 %: 26 dB

    // The calibrated open strings: plausible ones only (a profile of another string set, a bad take).
    double decaySum = 0.0;
    int decayCount = 0;
    for (int i = 0; i < strings; ++i)
    {
        const StringCal& c = cal[kMaxStrings - strings + i];   // kept per absolute string (index 0 = B-flat 1)
        const float nominal = openFreq[i];
        const float hz = c.openHz;
        calHz[i] = hz > 0.0f && nominal > 0.0f && std::abs (12.0f * std::log2 (hz / nominal)) <= kCalPlausible ? hz : 0.0f;
        if (c.decayMs > 0.0f)
        {
            decaySum += (double) c.decayMs;
            ++decayCount;
        }
    }
    const double meanDecay = decayCount > 0 ? decaySum / (double) decayCount : 0.0;
    for (int i = 0; i < kMaxStrings; ++i)
    {
        double scale = 1.0;
        const float ms = i < strings ? cal[kMaxStrings - strings + i].decayMs : 0.0f;
        if (i < strings && meanDecay > 0.0 && ms > 0.0f)
            scale = std::min (2.0, std::max (0.5, (double) ms / meanDecay));
        windowHopsOf[i] = std::max (1, (int) std::lround ((double) windowMs * scale * 0.001 * fs / (double) hop));
    }
}

void BleedGuard::setDelay (float p) noexcept
{
    period = std::min (std::max (p, 4.0f), (float) (kRing - 8));
    // y[n - P] by 3rd-order Lagrange interpolation over y[n - D - 2 .. n - D + 1], D = floor (P):
    // nodes at -1, 0, 1, 2 relative to y[n - D - 1] (forward = newer), the point at 1 - f
    delayInt = (int) std::floor (period);
    const float t = 1.0f - (period - (float) delayInt);
    lag[0] = -t * (t - 1.0f) * (t - 2.0f) / 6.0f;
    lag[1] = (t + 1.0f) * (t - 1.0f) * (t - 2.0f) / 2.0f;
    lag[2] = -(t + 1.0f) * t * (t - 2.0f) / 2.0f;
    lag[3] = (t + 1.0f) * t * (t - 1.0f) / 6.0f;
    windowHops = std::min (kHops, std::max (4, (int) std::ceil (1.5 * (double) period / (double) hop)));
}

void BleedGuard::arm (int string, float p) noexcept
{
    disarm();
    armedString = string;
    setDelay (p);
    detector.reset();
}

bool BleedGuard::atOpen (float tau) const noexcept
{
    if (! (tau > 0.0f) || armedString < 0)
        return false;
    for (int m = 1; m <= 4; ++m)
    {
        // a multiple of P (the string, the common period with another note) or a fraction (its partials)
        const float up = tau / (period * (float) m), down = tau * (float) m / period;
        if (std::abs (up - 1.0f) < kPeriodMatch || std::abs (down - 1.0f) < kPeriodMatch)
            return true;
    }
    return false;
}

void BleedGuard::windowSums (double& ey, double& ed) const noexcept
{
    ey = ed = 0.0;
    const int count = std::min (windowHops, hopsFilled);
    for (int k = 0; k < count; ++k)
    {
        const int i = (hopIndex - 1 - k + kHops) % kHops;
        ey += hy[i];
        ed += hd[i];
    }
}

void BleedGuard::push (long long hopNumber, const float* x, int count, bool trackerActive, float trackerPitch,
                       float gateOffDb) noexcept
{
    if (ring.empty())
        return;
    if (hopNumber != lastHop + 1)
    {
        reset();   // the setting was off (or the engine was reset): nothing of the old state is valid
        lastHop = hopNumber;
    }
    lastHop = hopNumber;
    gateOffPower = std::pow (10.0, (double) gateOffDb / 10.0);

    // Which open string the tracker plays now, if any. 2.4: a calibrated string within +-15 cents of
    // its measured f0, otherwise the nominal tuning within 0.35 semitones (2.3).
    int string = -1;
    bool sameString = false;
    if (trackerActive)
    {
        const float trackerHz = (float) noteToHz ((double) trackerPitch, (double) a4Hz);
        for (int i = 0; i < strings; ++i)
            if (calHz[i] > 0.0f ? std::abs (12.0f * std::log2 (trackerHz / calHz[i])) < kOpenToleranceCal
                                : std::abs (trackerPitch - (float) openNotes[i]) < kOpenTolerance)
                string = i;
        // D8: crossing the edge of the arming tolerance during a vibrato
        // is not a departure from the open note. Keep the existing lock
        // until a real pitch step or note-off. Never retune the comb from
        // an excursion, or widen the initial calibration tolerance.
        if (string < 0 && armedString >= 0 && onOpenString == armedString
            && std::abs (12.0 * std::log2 (trackerHz * period / fs)) < 0.80)
        {
            string = armedString;
            sameString = true;
        }
    }
    onOpenHops = string >= 0 && string == onOpenString ? onOpenHops + 1 : (string >= 0 ? 1 : 0);
    onOpenString = string;
    if (! sameString && string >= 0 && onOpenHops >= kArmHops)
    {
        const float p = (float) (fs / noteToHz ((double) trackerPitch, (double) a4Hz));
        if (string != armedString)
            arm (string, p);
        else if (! mask)
            setDelay (period + kPeriodFollow * (p - period));
    }

    // The raw history (always, so the comb has its past at once when it is armed).
    const int mask4 = kRing - 1;
    if (armedString < 0 || count > (int) comb.size())
    {
        for (int i = 0; i < count; ++i)
            ring[(size_t) ((ringPos + i) & mask4)] = x[i];
        ringPos = (ringPos + count) & mask4;
        return;
    }

    double sy = 0.0, sd = 0.0;
    for (int i = 0; i < count; ++i)
    {
        const int n = ringPos;
        ring[(size_t) n] = x[i];
        const int base = n - delayInt - 1;   // y[n - D - 1]
        const float delayed = lag[0] * ring[(size_t) ((base - 1) & mask4)] + lag[1] * ring[(size_t) (base & mask4)]
                            + lag[2] * ring[(size_t) ((base + 1) & mask4)] + lag[3] * ring[(size_t) ((base + 2) & mask4)];
        const float d = x[i] - combGain * delayed;   // 2.4: notch depth by strength
        comb[(size_t) i] = d;
        sumRing[(size_t) sumPos] = d;                 // 2.4: the history of the sum-frequency search
        sumPos = (sumPos + 1) & (kSumSize - 1);
        sy += (double) x[i] * (double) x[i];
        sd += (double) d * (double) d;
        ringPos = (n + 1) & mask4;
    }
    detector.push (comb.data(), count);
    sumFilled = std::min (sumFilled + count, kSumSize);

    hy[hopIndex] = sy;
    hd[hopIndex] = sd;
    hopIndex = (hopIndex + 1) % kHops;
    hopsFilled = std::min (hopsFilled + 1, kHops);
    if (hopsFilled >= windowHops)
        update();
}

// Once per hop while armed: the energies over the window, the open string's estimated part,
// and the mask's state.
void BleedGuard::update() noexcept
{
    double ey = 0.0, ed = 0.0;
    windowSums (ey, ed);
    const double samples = (double) (windowHops * hop);
    const double rest = 0.5 * ed;   // the comb doubles the power of the rest on average

    // Rise of the total and of the rest over the last kRecent hops.
    double yMin = 1.0e30, dMin = 1.0e30, yMax = 0.0;
    const int recent = std::min (recentFilled, kRecent);
    for (int k = 0; k < recent; ++k)
    {
        yMin = std::min (yMin, recentY[k]);
        yMax = std::max (yMax, recentY[k]);
        dMin = std::min (dMin, recentD[k]);
    }
    recentY[recentPos] = ey;
    recentD[recentPos] = ed;
    recentPos = (recentPos + 1) % kRecent;
    recentFilled = std::min (recentFilled + 1, kRecent);
    const auto riseDb = [] (double now, double before) {
        return now > 1.0e-15 && before > 1.0e-15 && before < 1.0e29 ? 10.0 * std::log10 (now / before) : 0.0;
    };
    const double yRise = riseDb (ey, yMin), dRise = riseDb (ed, dMin);

    // The open string's part: its level while the tracker plays it, then decaying no faster than a
    // ringing string, and never more than the rest leaves (the comb at most quadruples the rest's power).
    const double bound = std::max (0.0, ey - 0.25 * ed);
    if (onOpenString == armedString)
        ringEnergy = bound;
    else
        ringEnergy = std::min (ringEnergy * ringDecay, bound);
    const double share = ey > 1.0e-15 ? ringEnergy / ey : 0.0;
    const bool restAudible = rest >= gateOffPower * samples;
    restShare = ey > 1.0e-15 ? rest / ey : 0.0;
    falling = ey < kFallingRatio * yMax;

    if (rebowHold > 0)
        --rebowHold;

    // The string has died away and something else is played: disarm (the tracker arms it again).
    deadHops = share < kOpenShareDead && onOpenString != armedString ? deadHops + 1 : 0;
    if (deadHops >= kDeadHops)
    {
        disarm();
        return;
    }
    // 2.4: the decay window after the tracker left it bounds the 2.4 part (the known interferer, the
    // sum-frequency search). The 2.3 masking goes on until the string has died away, as in 2.3: a
    // slowly decaying open string still pulls a held note an octave down after the window.
    afterOpenHops = onOpenString == armedString ? 0 : afterOpenHops + 1;
    windowOver = afterOpenHops > windowHopsOf[armedString];
    // 2.4: a known interferer while it rings after its end, above the noise
    decay = ! windowOver && onOpenString != armedString && share >= kOpenShareGone
         && ringEnergy >= gateOffPower * samples * std::pow (10.0, -kNoiseUnderOutDb / 10.0);

    // A fresh stroke on the open string itself: the whole rises, the rest much less. Never hold it back.
    // 2.4: how much, by the re-trigger sensitivity (Medium = 2.3)
    if ((mask || decay) && yRise >= kRebowRise[retrigger] && yRise - dRise >= kRebowMargin[retrigger])
    {
        mask = false;
        rebowHold = kRebowHoldHops;
        ringEnergy = bound;
        return;
    }

    if (! mask)
    {
        // A new attack on another pitch: the rest rises, more than the whole, and is audible.
        if (rebowHold == 0 && strength > 0.0f && restAudible && share >= kOpenShareToMask && restShare >= kRestShareToMask
            && dRise >= kAttackRiseDb && dRise >= yRise + kAttackMarginDb)
        {
            mask = true;
            attackSamples = hop;
            attackMatches = 0;
            quietHops = goneHops = stableHops = 0;
        }
        return;
    }

    if (attackSamples < (int) (0.080 * fs))
        attackSamples += hop;
    quietHops = restAudible && restShare >= kRestShareToMask ? 0 : quietHops + 1;
    goneHops = share < kOpenShareGone ? goneHops + 1 : 0;
    if (quietHops >= kEndHops || goneHops >= kEndHops)
        mask = false;
}

bool BleedGuard::rejectTail (float pitch, bool secondary) const noexcept
{
    if (! decay || strength <= 0.0f || rebowHold > 0 || armedString < 0 || period <= 0)
        return false;
    const float open = (float) (69.0 + 12.0 * std::log2 (fs / (period * a4Hz)));
    // A stopped note falling away exposes an almost pure open-string period.
    // The secondary tracker hands us a rounded note number.
    if (secondary)
        return (int) std::lround (open) == (int) pitch;
    if (std::abs (pitch - open) >= kOpenTolerance || restShare >= 0.15 + 0.35 * strength)
        return false;
    // A re-bow can replace the stopped note without a rise in *total*
    // energy. With both notes present, compare the open component to its
    // decay envelope. Below 2% residual energy the string is alone again:
    // only a measured rise can distinguish a new stroke from a slow decay.
    double whole = 0, residual = 0;
    windowSums (whole, residual);
    return restShare < 0.02 || whole - 0.5 * residual <= ringEnergy * std::pow (10.0, kRebowMargin[retrigger] / 10.0);
}

PitchDetector::Result BleedGuard::analyse (PitchDetector& main, float hintPeriod, bool preferHint) noexcept
{
    // Do the transient search before the main detector can lock to a harmonic
    // of the old note. A quiet attack can be much weaker than the ringing
    // string, so demand a cleaner and more stable residual instead of volume.
    const bool fresh = attackSamples < (int) (0.080 * fs);
    if (mask && (fresh || attackMatches >= 2) && strength > 0.0f
        && restShare >= std::max (0.10, 0.4 * restToReplace) && quietHops == 0)
    {
        const auto candidate = detector.analyse (0, false, attackSamples);
        bool usable = candidate.valid && candidate.clarity >= 0.88f && ! candidate.octaveDoubt
                   && ! atOpen (candidate.period);
        if (usable && restShare < kRestShareOpenNote)
        {
            // A sympathetic open string should not win on the attack either.
            const float note = (float) (69.0 + 12.0 * std::log2 (fs / candidate.period / a4Hz));
            for (int i = 0; i < strings; ++i)
                if (std::abs (note - (float) openNotes[i]) < kOpenTolerance)
                    usable = false;
        }
        const bool same = attackMatches > 0 && candidate.period <= attackPeriod * 1.018f
                                         && attackPeriod <= candidate.period * 1.018f;
        attackMatches = usable ? (same ? 2 : 1) : 0;
        attackPeriod = candidate.period;
        if (attackMatches >= 2)
        {
            searched = targetOk = false;
            sumCountdown = sumAgree = 0;
            stablePeriod = candidate.period;
            stableHops = kStableHops;
            ++priorityHops;
            ++maskHopsTotal;
            ++replacements;
            if (decayActive())
                ++decayHopsTotal;
            return candidate;
        }
    }
    else
        attackMatches = 0;
    auto result = main.analyse (hintPeriod, preferHint);
    decide (result, hintPeriod, preferHint);
    return result;
}

bool BleedGuard::decide (PitchDetector::Result& main, float hintPeriod, bool preferHint) noexcept
{
    searched = false;
    if (decayActive())
        ++decayHopsTotal;
    if (! mask)
    {
        sumHz = targetHz = chosenHz = 0.0f;
        targetOk = false;
        sumAgree = 0;
        sumCountdown = 0;
        return false;
    }
    ++maskHopsTotal;
    if (restShare < restToReplace || falling)
    {
        stableHops = 0;
        sumAgree = 0;
        return false;   // the rest is a by-product (a resonance, the bow) or the stroke ends: the open string is the note
    }

    // Masking: the comb-filtered estimate (everything but the open string) replaces the main one
    // when it is clear, not itself at the open string, and the main one is not already there.
    PitchDetector::Result other = detector.analyse (hintPeriod, preferHint);
    bool fromSum = false;
    if (! other.valid || other.clarity < kMinReplaceClarity || atOpen (other.period))
    {
        stableHops = 0;

        // 2.4: no clear estimate without the open string: the sum frequency f_open + f_target in the
        // rest, within the decay window
        if (windowOver)
        {
            sumAgree = 0;
            return false;
        }
        if (--sumCountdown <= 0)
        {
            sumCountdown = kSumEvery;
            searchSum();
            searched = true;
            const bool same = targetOk && lastTargetHz > 0.0f && std::abs (12.0f * std::log2 (chosenHz / lastTargetHz)) < 0.5f;
            sumAgree = targetOk ? (same ? sumAgree + 1 : 1) : 0;
            lastTargetHz = targetOk ? chosenHz : 0.0f;
        }
        if (sumAgree < kSumAgree || ! (chosenHz > 0.0f) || ! targetOk)
            return false;
        // Confirmed by the signal without the open string: it must be periodic at that target as
        // clearly as a comb estimate must be (the real recordings: a sum peak alone was wrong in
        // 98 % of the cases; the pickup makes little energy at f_open + f_target). Then the sum
        // frequency only picks the right one among the periods the comb's output has.
        const float guess = (float) (fs / (double) chosenHz);
        const PitchDetector::Result refined = detector.analyse (guess, true);
        if (! refined.valid || refined.hintClarity < kMinReplaceClarity || atOpen (guess))
            return false;
        other = PitchDetector::Result();
        other.valid = true;
        other.period = std::abs (12.0f * std::log2 (refined.period / guess)) < 0.5f ? refined.period : guess;
        other.clarity = std::max (kSumClarity, refined.hintClarity);
        other.hintClarity = refined.hintClarity;
        fromSum = true;
    }
    else
    {
        const float drift = other.period > stablePeriod ? other.period / stablePeriod : stablePeriod / other.period;
        stableHops = stableHops > 0 && drift < kSameNote ? stableHops + 1 : 1;
        stablePeriod = other.period;
        if (stableHops < kStableHops)
            return false;
    }
    // another open string: it may only ring along (sympathetic); then it must carry half of the energy
    const float note = (float) (69.0 + 12.0 * std::log2 (fs / (double) other.period / (double) a4Hz));
    for (int i = 0; i < strings; ++i)
        if (std::abs (note - (float) openNotes[i]) < kOpenTolerance && restShare < kRestShareOpenNote)
            return false;
    if (main.valid)
    {
        const float ratio = main.period > other.period ? main.period / other.period : other.period / main.period;
        if (ratio < kSameNote)
            return false;   // the main estimate has the same note
        if (! atOpen (main.period) && main.clarity > other.clarity)
            return false;   // a clearer estimate elsewhere: not the open string's doing
    }
    main = other;
    ++replacements;
    if (fromSum)
        ++sumReplacements;
    return true;
}

// 2.4: the strongest bin within one bin of `hz` in the last search's power spectrum.
double BleedGuard::binPower (float hz) const noexcept
{
    const double bin = (double) hz * (double) kSumSize / fs;
    const int k = (int) std::lround (bin);
    const int last = kSumSize / 2;
    double p = 0.0;
    for (int j = k - 1; j <= k + 1; ++j)
        if (j >= 1 && j < last)
            p = std::max (p, sumPower[(size_t) j]);
    return p;
}

// 2.4: the spectral search of the comb's output for a sum frequency f_open + f_target.
void BleedGuard::searchSum() noexcept
{
    sumHz = targetHz = chosenHz = 0.0f;
    targetOk = false;
    if (sumFilled < kSumSize || ! (period > 0.0f) || strength <= 0.0f)
        return;

    // The last kSumSize samples of the comb's output, oldest first, Hann-windowed.
    for (int i = 0; i < kSumSize; ++i)
    {
        sumRe[(size_t) i] = sumRing[(size_t) ((sumPos + i) & (kSumSize - 1))] * sumWindow[(size_t) i];
        sumIm[(size_t) i] = 0.0f;
    }
    fft.transform (sumRe.data(), sumIm.data());
    const int last = kSumSize / 2;
    for (int k = 0; k <= last; ++k)
        sumPower[(size_t) k] = (double) sumRe[(size_t) k] * sumRe[(size_t) k] + (double) sumIm[(size_t) k] * sumIm[(size_t) k];

    const double open = fs / (double) period;
    const double lowHz = noteToHz ((double) openNotes[0] - 0.5, (double) a4Hz);   // the instrument's range
    const double highHz = noteToHz ((double) highest + 0.5, (double) a4Hz);
    const double hzPerBin = fs / (double) kSumSize;
    const int from = std::max (2, (int) std::floor ((open + lowHz) / hzPerBin));
    const int to = std::min (last - 2, (int) std::ceil (std::min (open + highHz, 0.45 * fs) / hzPerBin));
    if (to <= from)
        return;

    // the noise floor of the range: its median power
    const int span = to - from + 1;
    std::copy (sumPower.begin() + from, sumPower.begin() + to + 1, sumScratch.begin());
    std::nth_element (sumScratch.begin(), sumScratch.begin() + span / 2, sumScratch.begin() + span);
    const double noise = sumScratch[(size_t) (span / 2)];

    // The strongest local maxima in the range of possible sums.
    int peaks[kSumPeaks];
    int count = 0;
    for (int k = from; k <= to; ++k)
    {
        const double p = sumPower[(size_t) k];
        if (! (p > sumPower[(size_t) k - 1] && p >= sumPower[(size_t) k + 1]))
            continue;
        int at = count < kSumPeaks ? count++ : kSumPeaks;
        if (at == kSumPeaks)
        {
            if (p <= sumPower[(size_t) peaks[kSumPeaks - 1]])
                continue;
            at = kSumPeaks - 1;
        }
        while (at > 0 && sumPower[(size_t) peaks[at - 1]] < p)
        {
            peaks[at] = peaks[at - 1];
            --at;
        }
        peaks[at] = k;
    }

    for (int n = 0; n < count; ++n)
    {
        const int k = peaks[n];
        // dominant: near the strongest peak and a clear line over the noise
        if (sumPower[(size_t) k] < sumPower[(size_t) peaks[0]] * std::pow (10.0, -kSumDominantDb / 10.0)
            || sumPower[(size_t) k] < noise * std::pow (10.0, kSumOverFloorDb / 10.0))
            break;
        // parabolic interpolation on the log power
        const double a = std::log (sumPower[(size_t) k - 1] + 1.0e-30), b = std::log (sumPower[(size_t) k] + 1.0e-30),
                     c = std::log (sumPower[(size_t) k + 1] + 1.0e-30);
        const double den = a - 2.0 * b + c;
        const double delta = std::abs (den) > 1.0e-12 ? std::min (0.5, std::max (-0.5, 0.5 * (a - c) / den)) : 0.0;
        const float fSum = (float) (((double) k + delta) * hzPerBin);
        const float fTarget = fSum - (float) open;
        if (n == 0)
        {
            sumHz = fSum;   // logged even when it fails the cross-check
            targetHz = fTarget;
        }
        if (fTarget < (float) lowHz || fTarget > (float) highHz)
            continue;

        // not the open string or one of its partials (or a fraction of it)
        bool atString = false;
        for (int m = 1; m <= 4 && ! atString; ++m)
            atString = std::abs (1200.0f * std::log2 (fTarget / ((float) open * (float) m))) < kSumOpenCents
                    || std::abs (1200.0f * std::log2 (fTarget * (float) m / (float) open)) < kSumOpenCents;
        if (atString)
            continue;

        // the cross-check: the rest spectrum has the target's fundamental and its second partial
        const double threshold = std::max (sumPower[(size_t) k] * std::pow (10.0, -crossDb / 10.0),
                                           noise * std::pow (10.0, kPartialOverFloorDb / 10.0));
        const double p1 = binPower (fTarget);
        const double p2 = 2.0f * fTarget < (float) (0.45 * fs) ? binPower (2.0f * fTarget) : threshold;
        if (p1 < threshold || p2 < threshold)
            continue;
        // an octave below with its own fundamental and the fifth over it: that is the note
        const float down = 0.5f * fTarget;
        const bool lower = down >= (float) lowHz && binPower (down) >= 0.3 * p1 && binPower (1.5f * fTarget) >= threshold;

        sumHz = fSum;
        targetHz = fTarget;
        chosenHz = lower ? down : fTarget;
        targetOk = true;
        return;
    }
}

} // namespace vm
