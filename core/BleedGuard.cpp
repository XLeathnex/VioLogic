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
    constexpr double kRebowRiseDb = 6.0;         // a fresh stroke on the open string: the whole rises 6 dB ...
    constexpr double kRebowMarginDb = 4.0;       // ... 4 dB more than the rest
    constexpr int    kRebowHoldHops = 45;        // then no mask for 60 ms
    constexpr float  kMinReplaceClarity = 0.8f;  // the comb-filtered estimate must be this clear ...
    constexpr int    kStableHops = 3;            // ... and stay on its note this many hops
    constexpr float  kPeriodMatch = 0.03f;       // half a semitone
    constexpr float  kSameNote = 1.03f;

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
    quietHops = goneHops = deadHops = rebowHold = 0;
    hopsFilled = recentFilled = recentPos = 0;
    ringEnergy = 0.0;
    for (int i = 0; i < kHops; ++i)
        hy[i] = hd[i] = 0.0;
}

void BleedGuard::configure (const PitchDetector& main, int lowestNote, float a4) noexcept
{
    detector.follow (main);
    a4Hz = a4;
    const calib::Instrument instrument = calib::Instrument::fromLowestNote (lowestNote);
    strings = std::min (instrument.strings, kMaxStrings);
    for (int i = 0; i < strings; ++i)
    {
        openNotes[i] = instrument.open[i];
        openFreq[i] = (float) noteToHz ((double) instrument.open[i], a4);
    }
    disarm();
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

    // Which open string the tracker plays now, if any.
    int string = -1;
    if (trackerActive)
        for (int i = 0; i < strings; ++i)
            if (std::abs (trackerPitch - (float) openNotes[i]) < kOpenTolerance)
                string = i;
    onOpenHops = string >= 0 && string == onOpenString ? onOpenHops + 1 : (string >= 0 ? 1 : 0);
    onOpenString = string;
    if (string >= 0 && onOpenHops >= kArmHops)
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
        const float d = x[i] - delayed;
        comb[(size_t) i] = d;
        sy += (double) x[i] * (double) x[i];
        sd += (double) d * (double) d;
        ringPos = (n + 1) & mask4;
    }
    detector.push (comb.data(), count);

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

    if (! mask)
    {
        // A new attack on another pitch: the rest rises, more than the whole, and is audible.
        if (rebowHold == 0 && restAudible && share >= kOpenShareToMask && restShare >= kRestShareToMask
            && dRise >= kAttackRiseDb && dRise >= yRise + kAttackMarginDb)
        {
            mask = true;
            quietHops = goneHops = stableHops = 0;
        }
        return;
    }

    // A fresh stroke on the open string itself: the whole rises, the rest much less. Never hold it back.
    if (yRise >= kRebowRiseDb && yRise - dRise >= kRebowMarginDb)
    {
        mask = false;
        rebowHold = kRebowHoldHops;
        ringEnergy = bound;
        return;
    }

    quietHops = restAudible && restShare >= kRestShareToMask ? 0 : quietHops + 1;
    goneHops = share < kOpenShareGone ? goneHops + 1 : 0;
    if (quietHops >= kEndHops || goneHops >= kEndHops)
        mask = false;
}

bool BleedGuard::decide (PitchDetector::Result& main, float hintPeriod, bool preferHint) noexcept
{
    if (! mask)
        return false;
    ++maskHopsTotal;
    if (restShare < kRestShareToReplace || falling)
    {
        stableHops = 0;
        return false;   // the rest is a by-product (a resonance, the bow) or the stroke ends: the open string is the note
    }

    // Masking: the comb-filtered estimate (everything but the open string) replaces the main one
    // when it is clear, not itself at the open string, and the main one is not already there.
    const PitchDetector::Result other = detector.analyse (hintPeriod, preferHint);
    if (! other.valid || other.clarity < kMinReplaceClarity || atOpen (other.period))
    {
        stableHops = 0;
        return false;
    }
    const float drift = other.period > stablePeriod ? other.period / stablePeriod : stablePeriod / other.period;
    stableHops = stableHops > 0 && drift < kSameNote ? stableHops + 1 : 1;
    stablePeriod = other.period;
    if (stableHops < kStableHops)
        return false;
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
    return true;
}

} // namespace vm
