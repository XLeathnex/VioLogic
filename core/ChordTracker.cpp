// ViolinMIDI core - the chord keyboard (see ChordTracker.h).
#include "ChordTracker.h"

#include <algorithm>
#include <cmath>

namespace vm
{

namespace
{
    inline uint16_t andNot (uint16_t a, uint16_t b) noexcept
    {
        return static_cast<uint16_t> (a & ~b & 0x0FFF);
    }

    inline uint16_t clearBits (uint16_t a, uint16_t b) noexcept
    {
        return static_cast<uint16_t> (a & ~b & 0xFFFF);
    }

    inline bool hasPc (uint16_t mask, int pitchClass) noexcept
    {
        return (mask & chord::pcBit (pitchClass)) != 0;
    }

    inline int hopsFor (double seconds, double rate) noexcept
    {
        return std::max (1, static_cast<int> (std::lround (seconds * rate)));
    }

    constexpr int kMajorSteps[7] = { 0, 2, 4, 5, 7, 9, 11 };
}

ChordTracker::Config ChordTracker::configFor (const Settings& s) noexcept
{
    Config c;
    c.split = s.chordSplit;
    c.wholeKeyboard = s.chordWholeKeyboard;
    c.latch = s.chordLatch;
    c.homeRoot = s.keyRoot;
    c.homeMode = s.scaleMode;
    return c;
}

void ChordTracker::prepare (double hopsPerSecond) noexcept
{
    const double rate = hopsPerSecond > 1.0 ? hopsPerSecond : 750.0;
    quietLimit = hopsFor (kQuietSec, rate);
    gatherLimit = std::max (quietLimit, hopsFor (kMaxGatherSec, rate));
    shrinkLimit = hopsFor (kShrinkSec, rate);
}

void ChordTracker::reset() noexcept
{
    for (int n = 0; n < 128; ++n)
        down[n] = sustained[n] = 0;
    pedal = 0;
    struck = 0;
    struckLowest = 128;
    gathering = shrinkPending = false;
    gatherHops = quietHops = shrinkHops = 0;
    current = chord::Chord();

    keyContext.seed (chord::homeCollection (cfg.homeRoot, cfg.homeMode));
    publish (chord::startKey (cfg.homeRoot, cfg.homeMode));
}

void ChordTracker::keysUp() noexcept
{
    bool removed = false;
    for (int n = 0; n < 128; ++n)
    {
        if (held (n) && inRange (n))
            removed = true;
        down[n] = sustained[n] = 0;
    }
    pedal = 0;

    // A strike that was being gathered is dropped: its keys are gone, maybe not all of them arrived.
    gathering = false;
    struck = 0;
    struckLowest = 128;

    if (removed)
    {
        shrinkPending = true;
        shrinkHops = 0;
    }
}

//==============================================================================
bool ChordTracker::held (int note) const noexcept
{
    return down[note] != 0 || (sustained[note] != 0 && pedal != 0);
}

uint16_t ChordTracker::heldInRange (int& lowest) const noexcept
{
    uint16_t pcs = 0;
    lowest = 128;
    for (int n = 0; n < 128; ++n)
    {
        if (held (n) && inRange (n))
        {
            pcs = static_cast<uint16_t> (pcs | chord::pcBit (n));
            lowest = std::min (lowest, n);
        }
    }
    return pcs;
}

void ChordTracker::heldKeys (uint32_t (&words)[4]) const noexcept
{
    for (auto& w : words)
        w = 0;
    for (int n = 0; n < 128; ++n)
        if (held (n))
            words[n / 32] |= 1u << (n % 32);
}

//==============================================================================
void ChordTracker::midi (const MidiEvent& e) noexcept
{
    if (e.size >= 1 && e.bytes[0] == 0xFF)
    {
        keysUp();
        return;
    }
    if (e.size < 3)
        return;

    const int status = e.bytes[0] & 0xF0;
    const uint16_t bit = static_cast<uint16_t> (1u << (e.bytes[0] & 0x0F));
    const int data1 = e.bytes[1] & 0x7F, data2 = e.bytes[2] & 0x7F;

    if (status == 0x90 && data2 > 0)
    {
        noteOn (data1, bit);
    }
    else if (status == 0x80 || status == 0x90)
    {
        noteOff (data1, bit);
    }
    else if (status == 0xB0)
    {
        if (data1 == 64)
        {
            if (data2 >= 64)
                pedal = static_cast<uint16_t> (pedal | bit);
            else
                pedalUp (bit);
        }
        else if (data1 == 120 || data1 == 123)
        {
            releaseChannel (bit);
        }
        else if (data1 == 121)
        {
            pedalUp (bit);
        }
    }
}

void ChordTracker::noteOn (int note, uint16_t bit) noexcept
{
    down[note] = static_cast<uint16_t> (down[note] | bit);
    sustained[note] = clearBits (sustained[note], bit);

    if (! inRange (note))
        return;

    if (! gathering)
    {
        gathering = true;
        struck = 0;
        struckLowest = 128;
        gatherHops = 0;
    }
    struck = static_cast<uint16_t> (struck | chord::pcBit (note));
    struckLowest = std::min (struckLowest, note);
    quietHops = 0;
    shrinkPending = false;
}

void ChordTracker::noteOff (int note, uint16_t bit) noexcept
{
    const bool was = held (note);
    if (pedal != 0 && (down[note] & bit) != 0)
        sustained[note] = static_cast<uint16_t> (sustained[note] | bit);   // only a key that was down
    down[note] = clearBits (down[note], bit);

    // A release during a strike is seen by the strike's commit.
    if (was && ! held (note) && inRange (note) && ! gathering)
    {
        shrinkPending = true;
        shrinkHops = 0;
    }
}

void ChordTracker::pedalUp (uint16_t bit) noexcept
{
    pedal = clearBits (pedal, bit);
    if (pedal != 0)
        return;   // the pedal of another channel still holds them

    bool removed = false;
    for (int n = 0; n < 128; ++n)
    {
        if (sustained[n] != 0 && down[n] == 0 && inRange (n))
            removed = true;
        sustained[n] = 0;
    }

    if (removed && ! gathering)
    {
        shrinkPending = true;
        shrinkHops = 0;
    }
}

void ChordTracker::releaseChannel (uint16_t bit) noexcept
{
    bool removed = false;
    for (int n = 0; n < 128; ++n)
    {
        const bool was = held (n);
        down[n] = clearBits (down[n], bit);
        sustained[n] = clearBits (sustained[n], bit);
        if (was && ! held (n) && inRange (n))
            removed = true;
    }

    if (removed && ! gathering)
    {
        shrinkPending = true;
        shrinkHops = 0;
    }
}

//==============================================================================
void ChordTracker::advance (const Config& c) noexcept
{
    applyConfig (c);

    if (gathering)
    {
        // the strike is complete when no key came for kQuietSec, or kMaxGatherSec after its first key
        if (quietHops >= quietLimit || gatherHops >= gatherLimit)
        {
            gathering = false;
            commitStrike();
        }
        else
        {
            ++quietHops;
            ++gatherHops;
        }
    }
    else if (shrinkPending)
    {
        if (shrinkHops >= shrinkLimit)
        {
            shrinkPending = false;
            commitShrink();
        }
        else
        {
            ++shrinkHops;
        }
    }

    if (ctx.gathering != gathering)
    {
        ctx.gathering = gathering;
        ++ctx.serial;
    }
}

void ChordTracker::applyConfig (const Config& c) noexcept
{
    Config n = c;
    n.homeRoot = scale::pitchClass (c.homeRoot);
    n.homeMode = scale::clampMode (c.homeMode);

    if (! configured)
    {
        configured = true;
        cfg = n;
        keyContext.seed (chord::homeCollection (n.homeRoot, n.homeMode));
        if (! ctx.active)
            publish (chord::startKey (n.homeRoot, n.homeMode));
        return;
    }

    const bool rangeChanged = n.split != cfg.split || n.wholeKeyboard != cfg.wholeKeyboard;
    const bool homeChanged = n.homeRoot != cfg.homeRoot || n.homeMode != cfg.homeMode;
    const bool latchOff = cfg.latch && ! n.latch;
    cfg = n;

    if (homeChanged)
    {
        // A new start key: the key context begins there again, the chord in force gets its scale in it.
        keyContext.seed (chord::homeCollection (n.homeRoot, n.homeMode));
        if (! ctx.active)
        {
            publish (chord::startKey (n.homeRoot, n.homeMode));
        }
        else if (ctx.hasChord && current.valid())
        {
            chord::Context next = chord::scaleFor (current, keyContext.key);
            next.active = next.hasChord = true;
            publish (next);
        }
        else
        {
            noChord();
        }
    }

    if (gathering)
        return;   // the strike's commit applies the new range

    if (rangeChanged)
        reevaluate();

    if (latchOff && ctx.hasChord)
    {
        int lowest = 128;
        if (heldInRange (lowest) == 0)
            noChord();
    }
}

//==============================================================================
void ChordTracker::commitStrike() noexcept
{
    int lowestHeld = 128;
    const uint16_t heldPcs = heldInRange (lowestHeld);
    const uint16_t all = static_cast<uint16_t> (heldPcs | struck), fresh = struck;
    const int bassAll = std::min (lowestHeld, struckLowest), bassFresh = struckLowest;
    struck = 0;
    struckLowest = 128;

    // Keys released while the strike was gathered: the held keys are looked at again after kShrinkSec.
    if (andNot (all, heldPcs) != 0)
    {
        shrinkPending = true;
        shrinkHops = 0;
    }

    const uint16_t keyMask = chord::collection (keyContext.key);
    const int countAll = chord::count (all);

    if (countAll >= 3)
    {
        // Held keys count only where they belong to the chord: C held + B-flat struck = C7.
        const chord::Chord withHeld = chord::recognise (all, bassAll, keyMask, current);
        if (withHeld.valid())
        {
            const uint16_t tensions = chord::transpose (chord::qualityInfo (withHeld.quality).tensions, withHeld.root);
            const bool freshFits = andNot (fresh, static_cast<uint16_t> (withHeld.tones | tensions)) == 0;
            const bool heldFits = andNot (andNot (all, fresh), withHeld.tones) == 0;
            if (freshFits && heldFits)
            {
                take (withHeld, true);
                return;
            }
        }

        // A newly struck chord wins over left-over keys (pedal, a stuck key after a network drop).
        if (chord::count (fresh) >= 3)
        {
            const chord::Chord struckChord = chord::recognise (fresh, bassFresh, keyMask, current);
            if (struckChord.valid())
                take (struckChord, true);
        }
        return;
    }

    if (countAll == 2)
    {
        if (current.valid() && andNot (all, current.tones) == 0)
            return;   // part of the chord in force (an octave, a fifth)

        const chord::Chord dyad = chord::recognise (all, bassAll, keyMask, current);
        if (dyad.valid())
            take (dyad, true);
        return;
    }

    if (countAll == 1)
    {
        const int p = scale::pitchClass (bassAll);
        if (current.valid() && hasPc (current.tones, p))
        {
            keepWithBass (p);   // C with E in the bass: C/E
            return;
        }

        // The left hand plays the root, the chord is above the split: the triad of that degree of the key.
        const int rel = scale::pitchClass (p - keyContext.key);
        int index = -1;
        for (int i = 0; i < 7; ++i)
            if (kMajorSteps[i] == rel)
                index = i;
        if (index < 0)
            return;   // not in the key: a passing bass note

        const int third = scale::pitchClass (kMajorSteps[(index + 2) % 7] - rel);
        const int fifth = scale::pitchClass (kMajorSteps[(index + 4) % 7] - rel);
        if (fifth != 7 || (third != 3 && third != 4))
            return;   // the diminished degree

        chord::Chord triad;
        triad.root = static_cast<int8_t> (p);
        triad.quality = third == 4 ? chord::Quality::Major : chord::Quality::Minor;
        triad.bass = static_cast<int8_t> (p);
        triad.tones = chord::transpose (chord::qualityInfo (triad.quality).tones, p);
        triad.played = chord::pcBit (p);
        take (triad, true);
    }
}

void ChordTracker::commitShrink() noexcept
{
    int lowest = 128;
    const uint16_t pcs = heldInRange (lowest);
    const int notes = chord::count (pcs);

    if (notes == 0)
    {
        if (! cfg.latch && ctx.hasChord)
            noChord();
        return;   // latch: the chord stays
    }

    if (notes <= 2)
        return;   // releasing never invents a chord

    const chord::Chord r = chord::recognise (pcs, lowest, chord::collection (keyContext.key), current);
    if (r.valid())
        take (r, false);   // C7, B-flat released: C (a release does not move the key context)
}

void ChordTracker::reevaluate() noexcept
{
    int lowest = 128;
    const uint16_t pcs = heldInRange (lowest);
    const int notes = chord::count (pcs);

    if (notes == 0)
    {
        if (! cfg.latch && ctx.hasChord)
            noChord();
        return;
    }

    if (notes >= 2)
    {
        const chord::Chord r = chord::recognise (pcs, lowest, chord::collection (keyContext.key), current);
        if (r.valid())
            take (r, false);
    }
}

void ChordTracker::take (const chord::Chord& c, bool strike) noexcept
{
    if (strike)
        keyContext.update (c);

    chord::Context next = chord::scaleFor (c, keyContext.key);
    next.active = true;
    next.hasChord = true;
    current = next.chord;
    publish (next);
}

void ChordTracker::keepWithBass (int bassPitchClass) noexcept
{
    if (current.bass == bassPitchClass)
        return;
    current.bass = static_cast<int8_t> (bassPitchClass);
    chord::Context next = ctx;
    next.chord.bass = current.bass;
    publish (next);
}

void ChordTracker::noChord() noexcept
{
    current = chord::Chord();
    chord::Context next = chord::keyOnly (keyContext.key);
    next.active = ctx.active;
    next.hasChord = false;
    publish (next);
}

void ChordTracker::publish (const chord::Context& next) noexcept
{
    const uint32_t serial = ctx.serial;
    const bool changed = next.active != ctx.active || next.hasChord != ctx.hasChord
                      || next.chordMask != ctx.chordMask || next.scaleRoot != ctx.scaleRoot
                      || next.scaleType != ctx.scaleType || next.scaleMask != ctx.scaleMask
                      || next.pentaMask != ctx.pentaMask || gathering != ctx.gathering;
    ctx = next;
    ctx.gathering = gathering;
    ctx.serial = changed ? serial + 1 : serial;
}

} // namespace vm
