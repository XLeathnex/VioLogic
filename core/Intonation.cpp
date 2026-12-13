#include "Intonation.h"

#include "Scale.h"

#include <algorithm>
#include <cmath>

namespace vm
{

namespace
{
    // 5-limit just intervals above the tonic, in cents: 1/1, 16/15, 9/8, 6/5, 5/4, 4/3, 45/32, 3/2,
    // 8/5, 5/3, 9/5, 15/8 (the minor seventh as in the just minor scale)
    constexpr float kJust[12] = { 0.0f, 111.731f, 203.910f, 315.641f, 386.314f, 498.045f,
                                  590.224f, 701.955f, 813.686f, 884.359f, 1017.596f, 1088.269f };

    int pitchClass (int note) noexcept   { return ((note % 12) + 12) % 12; }

    int16_t toCentiCents (float cents) noexcept
    {
        const float v = std::round (cents * 100.0f);
        return (int16_t) std::max (-32767.0f, std::min (32767.0f, std::isfinite (v) ? v : 0.0f));
    }
}

//==============================================================================
Intonation::Key Intonation::keyOf (int root, int scaleMode) noexcept
{
    Key k;
    k.root = pitchClass (root);
    k.mask = (uint16_t) scale::mask (root, scaleMode, false);
    return k;
}

Intonation::Key Intonation::keyOf (int root, const int8_t* steps, int count) noexcept
{
    Key k;
    k.root = pitchClass (root);
    for (int i = 0; i < count; ++i)
        k.mask = (uint16_t) (k.mask | (1u << pitchClass (root + steps[i])));
    return k;
}

float Intonation::justCents (int semitones) noexcept
{
    return kJust[pitchClass (semitones)];
}

float Intonation::justOffsetCents (int note, const Key& key) noexcept
{
    if (! key.valid() || note < 0 || ((key.mask >> pitchClass (note)) & 1u) == 0)
        return 0.0f;
    const int interval = pitchClass (note - key.root);
    return kJust[interval] - 100.0f * (float) interval;
}

Intonation::State Intonation::classify (float cents, State previous, float slack) noexcept
{
    const float limit = kInTuneCents + (previous == State::InTune ? kStateHysteresisCents : 0.0f);
    const float away = std::abs (cents), margin = std::max (0.0f, slack);
    if (away + margin <= limit)
        return State::InTune;
    if (away - margin > limit)
        return cents > 0.0f ? State::Sharp : State::Flat;
    // it could still go either way: no verdict yet; one already given stays while the needle is on its side
    // (so a passing wobble of the mean does not blink it off, and it never contradicts the needle)
    if ((previous == State::InTune && away <= limit) || (previous == State::Sharp && cents > limit)
        || (previous == State::Flat && cents < -limit))
        return previous;
    return State::None;
}

const char* Intonation::pitchName (int note) noexcept
{
    static const char* const names[12] = { "C", "C\xe2\x99\xaf", "D", "D\xe2\x99\xaf", "E", "F",
                                           "F\xe2\x99\xaf", "G", "G\xe2\x99\xaf", "A", "A\xe2\x99\xaf", "B" };
    return names[pitchClass (note)];
}

int Intonation::octaveOf (int note) noexcept
{
    return scale::floorDiv (note, 12) - 1;
}

float Intonation::noteHz (float note, float a4Hz) noexcept
{
    return a4Hz * std::pow (2.0f, (note - 69.0f) / 12.0f);
}

//==============================================================================
float Intonation::Box::push (float x) noexcept
{
    if (count == len)
        sum -= buf[pos];
    else
        ++count;
    buf[pos] = x;
    sum += x;
    if (++pos == len)
        pos = 0;
    return (float) (sum / (double) count);
}

void Intonation::prepare (double hopsPerSecond) noexcept
{
    hopRate = hopsPerSecond > 1.0 ? hopsPerSecond : 750.0;
    const auto hops = [this] (double sec) { return std::max (1, (int) std::lround (sec * hopRate)); };
    boxA.len = std::min (kMaxBox, hops (kMeanA));
    boxB.len = std::min (kMaxBox, hops (kMeanB));
    leapHops = hops (kLeapSec);
    stepHops = hops (kStepSec);
    holdHops = hops (kHoldSec);
    gapMinHops = hops (kGapSec);
    vibCoeff = (float) (1.0 - std::exp (-1.0 / (kVibratoSec * hopRate)));
    reset();
}

void Intonation::reset() noexcept
{
    boxA.clear();
    boxB.clear();
    ref = vibSquare = vibWeight = 0.0f;
    awayCandidate = -1;
    awayHops = leapRun = gapHops = unsureHops = 0;
    lastState = State::None;
    const unsigned serial = out.serial;
    out = Reading();
    out.serial = serial;
}

void Intonation::restart (int note, float pitch) noexcept
{
    boxA.clear();
    boxB.clear();
    ref = pitch;
    vibSquare = vibWeight = 0.0f;
    awayCandidate = -1;
    awayHops = leapRun = unsureHops = 0;
    lastState = State::None;   // a new target: the verdict starts again
    out.note = std::max (0, std::min (127, note));
    out.active = true;
    ++out.serial;
}

const Intonation::Reading& Intonation::update (const Input& in) noexcept
{
    const bool voiced = in.voiced && std::isfinite (in.pitch) && in.pitch > 0.0f && in.pitch < 140.0f;

    if (! voiced)
    {
        // a short gap (a bow change, a stray hop) keeps everything; a pause ends the reading, the
        // last target stays for the display
        if (out.active && ++gapHops > holdHops)
        {
            out.active = false;
            out.settled = false;
            out.provisional = false;
            out.state = State::None;
            lastState = State::None;
        }
        else if (out.active)
        {
            // the averages count hops: the gap is filled with the mean, so they stay in step with the vibrato.
            // What the gap misses of the vibrato moves the mean until it has left both averages: provisional.
            pushMean (out.meanPitch - ref);
            if (gapHops >= gapMinHops)
                unsureHops = boxA.len + boxB.len;
        }
        return out;
    }
    gapHops = 0;

    const float pitch = in.pitch;
    bool stray = false;
    if (! out.active)
    {
        restart ((int) std::lround (pitch), pitch);   // a new note: its name at once
    }
    else
    {
        if (in.onset && std::abs (pitch - (float) out.note) > kDriftSemis)
        {
            restart ((int) std::lround (pitch), pitch);
        }
        else
        {
            // a step that stays: beyond kStepSemis for kStepSec, or beyond kLeapSemis for kLeapSec, on
            // the same neighbour every hop (a vibrato's peak passes in less, a stray hop starts it over)
            const float away = std::abs (pitch - (float) out.note);
            if (away > kStepSemis)
            {
                const int candidate = (int) std::lround (pitch);
                if (candidate == awayCandidate)
                    ++awayHops;
                else
                {
                    awayCandidate = candidate;
                    awayHops = 1;
                }
                // the leap counter: hops beyond kLeapSemis in a row (reset below when it falls back)
                leapRun = away > kLeapSemis ? leapRun + 1 : 0;
                if (awayHops >= stepHops || leapRun >= leapHops)
                    restart (candidate, pitch);
                else
                    stray = away > kStraySemis;
            }
            else
            {
                awayCandidate = -1;
                awayHops = 0;
                leapRun = 0;
            }
        }
    }

    // A stray hop (an octave or period error of the detector, a few ms) is kept out of the mean and the
    // vibrato: it only counts towards a new note above. A vibrato's peaks stay well within kStraySemis.
    if (stray)
    {
        pushMean (out.meanPitch - ref);   // in step with time, as in a gap
        finish (in);
        return out;
    }

    // the slow mean: the first average until it holds a whole period, then the second over it. Settled
    // with the first; until the second is full a slow vibrato (4.5 to 6 Hz) may still move the mean by up
    // to a third of its width, so a verdict that this could change waits (Reading::slack()).
    const float mean = pushMean (pitch - ref);
    out.meanPitch = mean;
    out.settled = boxA.full();
    if (unsureHops > 0)
        --unsureHops;
    out.provisional = boxA.full() && (! boxB.full() || unsureHops > 0);

    // a glide: the target follows the mean once it is far enough (no restart: the needle goes on)
    if (std::abs (mean - (float) out.note) > kDriftSemis)
    {
        out.note = std::max (0, std::min (127, (int) std::lround (mean)));
        awayCandidate = -1;
        awayHops = 0;
        leapRun = 0;
    }

    // the vibrato apart from the mean: a smoothed mean square, corrected for its start at 0 (vibWeight is the
    // same smoothing of a constant 1), so the width is not too small in a note's first quarter second
    const float excursion = pitch - mean;
    vibSquare += (excursion * excursion - vibSquare) * vibCoeff;
    vibWeight += (1.0f - vibWeight) * vibCoeff;
    out.excursion = excursion * 100.0f;
    out.vibrato = std::sqrt (2.0f * vibSquare / std::max (vibWeight, 1.0e-6f)) * 100.0f;
    if (out.provisional)
    {
        // the provisional verdict's slack must not come from too small a width: the excursions measured so
        // far are against a mean that was still forming. Half the range of the last 1/6 s is at least 0.85
        // of a 4.5 to 7 Hz vibrato's width (that window holds at least three quarters of a period).
        float lo = boxA.buf[0], hi = boxA.buf[0];
        for (int i = 1; i < boxA.count; ++i)
        {
            lo = std::min (lo, boxA.buf[i]);
            hi = std::max (hi, boxA.buf[i]);
        }
        out.vibrato = std::max (out.vibrato, (hi - lo) * 50.0f);
    }

    finish (in);
    return out;
}

float Intonation::pushMean (float x) noexcept
{
    const float a = boxA.push (x);
    return ref + (boxA.full() ? boxB.push (a) : a);
}

void Intonation::finish (const Input& in) noexcept
{
    out.keyRoot = in.key.valid() ? in.key.root : -1;
    out.justOffset = justOffsetCents (out.note, in.key);
    out.inScale = in.key.valid() && ((in.key.mask >> pitchClass (out.note)) & 1u) != 0;
    out.temperedCents = (out.meanPitch - (float) out.note) * 100.0f;
    out.cents = out.centsFor (in.reference);
    out.state = out.settled ? classify (out.cents, lastState, out.slack()) : State::None;   // no verdict before the first average
    lastState = out.state;
    const float target = (float) out.note + (in.reference == Reference::Just ? out.justOffset * 0.01f : 0.0f);
    out.targetHz = noteHz (target, in.a4Hz > 0.0f ? in.a4Hz : 440.0f);
}

//==============================================================================
uint64_t Intonation::pack (const Reading& r) noexcept
{
    if (r.note < 0)
        return 0;
    uint64_t w = (uint64_t) (std::min (127, r.note) + 1);
    w |= (uint64_t) (r.active ? 1 : 0) << 8;
    w |= (uint64_t) (r.settled ? 1 : 0) << 9;
    w |= (uint64_t) (r.inScale ? 1 : 0) << 10;
    w |= (uint64_t) (r.keyRoot >= 0 && r.keyRoot < 12 ? r.keyRoot + 1 : 0) << 11;
    w |= (uint64_t) (r.provisional ? 1 : 0) << 15;
    w |= (uint64_t) (uint16_t) toCentiCents (r.temperedCents) << 16;
    w |= (uint64_t) (uint16_t) toCentiCents (r.justOffset) << 32;
    const float vib = std::round (r.vibrato * 100.0f);
    w |= (uint64_t) (uint16_t) std::max (0.0f, std::min (65535.0f, std::isfinite (vib) ? vib : 0.0f)) << 48;
    return w;
}

Intonation::Reading Intonation::unpack (uint64_t w) noexcept
{
    Reading r;
    const int note = (int) (w & 0xFF) - 1;
    if (note < 0)
        return r;
    r.note = note;
    r.active = ((w >> 8) & 1u) != 0;
    r.settled = ((w >> 9) & 1u) != 0;
    r.inScale = ((w >> 10) & 1u) != 0;
    r.keyRoot = (int) ((w >> 11) & 0xF) - 1;
    r.provisional = ((w >> 15) & 1u) != 0;
    r.temperedCents = (float) (int16_t) (uint16_t) ((w >> 16) & 0xFFFF) * 0.01f;
    r.justOffset = (float) (int16_t) (uint16_t) ((w >> 32) & 0xFFFF) * 0.01f;
    r.vibrato = (float) (uint16_t) ((w >> 48) & 0xFFFF) * 0.01f;
    r.meanPitch = (float) note + r.temperedCents * 0.01f;
    r.cents = r.temperedCents;
    return r;
}

} // namespace vm
