// R11: one diatonic decision for MIDI and the audio harmonizer. No allocation,
// randomness or lookahead. Compute only on note, level gate or setting changes.
#pragma once

#include "Types.h"

#include <algorithm>
#include <cstdlib>

namespace vm::smart
{
using Shape = SmartChord;
using Role = SmartRole;
struct Formula
{
    int count;
    int steps[5];   // zero-based scale degrees, measured from the chord root
};
constexpr Formula palette[] = {
    { 3, { 0, 2, 4 } },         // triad
    { 3, { 0, 1, 4 } },         // sus2
    { 3, { 0, 3, 4 } },         // sus4
    { 4, { 0, 2, 4, 6 } },      // seventh
    { 5, { 0, 2, 4, 6, 8 } },   // ninth
    { 4, { 0, 2, 4, 8 } },      // add9
    { 2, { 0, 4 } }             // power chord: always a perfect fifth
};
static_assert (sizeof (palette) / sizeof (Formula) == static_cast<int> (Shape::Count));

struct Chord
{
    int melody = -1, root = -1, motion = 0;
    Shape shape = Shape::Triad;
    scale::Voices notes;
};
struct History
{
    Chord current, previous;
    unsigned attack = 0;
};

inline bool changed (const Settings& a, const Settings& b) noexcept
{
    return a.smartChord != b.smartChord || a.smartRole != b.smartRole || a.smartLeading != b.smartLeading
        || a.smartDrop2 != b.smartDrop2 || a.smartLow != b.smartLow || a.smartHigh != b.smartHigh
        || a.smartBass != b.smartBass || a.smartColour != b.smartColour || a.smartSeventh != b.smartSeventh
        || a.smartNinth != b.smartNinth || a.smartAdd9 != b.smartAdd9 || a.smartSus2 != b.smartSus2
        || a.smartSus4 != b.smartSus4 || a.rootInHarmony != b.rootInHarmony;
}

inline bool inRegister (const Settings& s, int note) noexcept
{
    return note >= s.smartLow && note <= s.smartHigh;
}

struct Key
{
    const scale::ScaleDef& mode;
    int tonic;

    explicit Key (const Settings& s) noexcept
        : mode (scale::kScales[scale::kScales[scale::clampMode (s.scaleMode)].parent]), tonic (s.keyRoot) {}

    int degree (int note) const noexcept
    {
        for (int i = 0; i < 7; ++i)
            if (mode.steps[i] == scale::pitchClass (note - tonic))
                return i;
        return -1;
    }

    // Chromatic fallback for a melody outside the key, as in Scale.h.
    int offset (int index, int steps) const noexcept
    {
        const int base = index < 0 ? 0 : index;
        const int octave = scale::floorDiv (base + steps, 7);
        const auto& scaleSteps = index < 0 ? scale::kScales[0].steps : mode.steps;
        return scaleSteps[base + steps - octave * 7] + 12 * octave - scaleSteps[base];
    }
};

struct Choice
{
    Shape shape;
    int anchor;   // the degree played by the violin, relative to the chord root
};

// R11d. Thresholds encode musical preference: lower ones allow the strongest
// cues at low colour. Do not draw again when the same note is revoiced.
inline Choice choose (int played, const Settings& s, bool open, const Key& key, const Chord& last) noexcept
{
    const bool power = s.smartChord == Shape::Power;
    const bool automatic = s.smartRole == Role::Automatic;
    const bool top = s.smartRole == Role::Top;
    int anchor = top || s.smartRole == Role::Fifth ? 4 : (! power && s.smartRole == Role::Third ? 2 : 0);
    const int degree = key.degree (played);
    if (degree < 0)
        return { power ? Shape::Power : Shape::Triad, anchor };

    const int prior = last.melody >= 0 && last.root >= 0 ? key.degree (last.root) : -1;
    const int over = prior < 0 ? -1 : (degree - prior + 7) % 7;
    const int delta = played - last.melody;
    const bool step = prior >= 0 && key.degree (last.melody) >= 0 && delta != 0 && std::abs (delta) <= 2;
    const bool passing = step && std::abs (last.motion) <= 2 && last.motion * delta > 0;
    const bool resolving = last.shape == Shape::Sus2 || last.shape == Shape::Sus4;
    const int colour = s.smartColour;
    const bool extensions = ! s.smartDynamics || open;
    if (automatic)
    {
        // Keep the existing harmony when the melody already belongs to it.
        // Otherwise favour the tonic and its two neighbours on the circle of fifths.
        if (over == 0 || over == 4 || (over == 2 && ! power))
            anchor = over;
        else if (! power && (degree == 2 || degree == 5 || degree == 6))
            anchor = 2;
        else if (degree == 1)
            anchor = 4;
    }
    if (power)
        return { Shape::Power, anchor };

    // An approaching second or fourth can suspend the previous chord's third.
    // The following attack must release it, even on a repeated pitch.
    if ((automatic || top) && step && ! resolving && colour >= (passing ? 24 : 32))
    {
        if (over == 1 && s.smartSus2)
            return { Shape::Sus2, 1 };
        if (over == 3 && s.smartSus4)
            return { Shape::Sus4, 3 };
    }
    if ((automatic || top) && resolving && over == 2)
        return { Shape::Triad, 2 };
    if ((automatic || top) && extensions && prior >= 0 && delta != 0)
    {
        if (over == 6 && colour >= 44 && s.smartSeventh)
            return { Shape::Seventh, 6 };
        if (over == 1 && key.offset (degree, 1) > 1)
        {
            if (s.smartNinth && colour >= (prior == 4 ? 55 : 78))
                return { Shape::Ninth, 8 };
            if (s.smartAdd9 && colour >= (step ? 23 : 50))
                return { Shape::Add9, 8 };
        }
    }

    const int root = (degree + 7 - anchor) % 7;
    const bool dominant = root == 4;
    const bool resting = root == 0 || root == 3;
    const bool minor = key.offset (root, 2) == 3 && key.offset (root, 4) == 7;
    const bool calm = prior < 0 || std::abs (delta) <= 2 || std::abs (delta) == 5 || std::abs (delta) == 7;
    // A prepared neighbour of the new root may linger as an inner suspension.
    if (prior >= 0 && ! resolving && anchor != 2 && colour >= 31)
    {
        const int prepared = (key.degree (last.melody) + 7 - root) % 7;
        if (prepared == 1 && step && s.smartSus2)
            return { Shape::Sus2, anchor };
        if (prepared == 3 && delta == -key.offset (root, 3) && s.smartSus4)
            return { Shape::Sus4, anchor };
    }
    if (! extensions || resolving)
        return { Shape::Triad, anchor };

    const bool target = step && (degree == 5 || degree == 6);
    const int sevenAt = dominant ? 40 : (minor && step) || target ? 48 : minor ? 61 : passing ? 65 : step ? 78 : 94;
    // Never rub the ninth a semitone against the third, even at full colour.
    const bool clearNinth = key.offset (root, 2) - key.offset (root, 1) > 1;
    const int nineAt = resting && calm ? (last.shape == Shape::Add9 ? 54 : 26) : resting ? 54 : dominant ? 63 : 91;
    if (clearNinth && s.smartNinth && colour >= std::max (sevenAt, nineAt))
        return { Shape::Ninth, anchor };
    if (s.smartSeventh && colour >= sevenAt && (dominant || ! resting || target))
        return { Shape::Seventh, anchor };
    if (clearNinth && s.smartAdd9 && colour >= nineAt)
        return { Shape::Add9, anchor };
    if (s.smartSeventh && colour >= sevenAt)
        return { Shape::Seventh, anchor };
    return { Shape::Triad, anchor };
}

// For sorted voices, crossing two paths can never lower total travel. When
// the number of voices differs, choose the cheapest ordered subset to retain.
inline int movement (const scale::Voices& a, const scale::Voices& b) noexcept
{
    const auto& small = a.count < b.count ? a : b;
    const auto& large = a.count < b.count ? b : a;
    int cost[scale::kMaxVoices + 1] {};
    for (int i = 1; i <= small.count; ++i)
        cost[i] = 10000;
    for (int j = 1; j <= large.count; ++j)
        for (int i = std::min (j, small.count); i > 0; --i)
            cost[i] = std::min (cost[i], cost[i - 1] + std::abs (small.notes[i - 1] - large.notes[j - 1]));
    return cost[small.count];
}

// Fold by whole octaves, never clip to a different pitch class.
inline int fit (int n, int low, int high) noexcept
{
    if (n < low)
        n += 12 * ((low - n + 11) / 12);
    if (n > high)
        n -= 12 * ((n - high + 11) / 12);
    return n >= low && n <= high ? n : -1;
}

inline Chord arrange (int played, Choice choice, const Key& key, const Settings& s, const Chord& previous) noexcept
{
    const auto& f = palette[(int) choice.shape];
    const bool power = choice.shape == Shape::Power;
    const bool top = s.smartRole == Role::Top;
    const bool lead = s.smartLeading && previous.notes.count > 0;
    const int degree = key.degree (played);
    // Allow a little pitch correction inside the harmonizer's +/-48 semitones.
    const int low = std::max (s.smartLow, played - 47);
    const int high = std::min ({ s.smartHigh, played + 47, top ? played : 127 });
    Chord best;
    best.melody = played;
    best.motion = previous.melody < 0 ? 0 : played - previous.melody;
    best.shape = choice.shape;
    int least = 10000;
    // Try the original spacing first, then close inversions. With melody on
    // top the fifth, third and root may carry it, except for a targeted tone.
    const bool freeTop = top && choice.anchor == 4 && lead && ! power;
    const int alternatives = freeTop ? 3 : lead && ! top ? f.count + 1 : 1;
    for (int k = 0; k < alternatives; ++k)
    {
        const int anchor = freeTop ? f.steps[2 - k] : choice.anchor;
        const int root = played + (power ? (anchor == 4 ? -7 : 0) : key.offset (degree, -anchor));
        const int ceiling = ! top && k > 0 ? (f.steps[k - 1] - anchor + 14) % 7 : 0;
        scale::Voices trial;
        for (int i = 0; i < f.count; ++i)
        {
            int steps = f.steps[i] - anchor;
            if (top || k > 0)
            {
                while (steps > ceiling)
                    steps -= 7;
                while (steps <= ceiling - 7)
                    steps += 7;
            }
            const int fifth = anchor == 4 ? played : played + (steps > 0 ? 7 : -5);
            const int note = power ? (i == 0 ? root : fifth) : played + key.offset (degree, steps);
            if (note >= 0 && note <= 127)
                trial.notes[trial.count++] = note;
        }
        std::sort (trial.notes, trial.notes + trial.count);
        if (s.smartDrop2 && trial.count >= 3)
        {
            int& second = trial.notes[trial.count - 2];
            if (second != played)
                second -= 12;
        }

        // Fit the bass first. If the register is too narrow, omit impossible
        // voices rather than introducing an out-of-key note or a wrong bass.
        int bass = s.smartBass ? fit (root, low, high) : -1;
        if (s.smartBass && bass < 0)
            continue;
        // A seventh above the fifth or an inner voice moved down by Drop-2
        // may sit below the intended bass. Give it room beneath a fixed top.
        if (s.smartBass && anchor != 0 && bass >= low + 12)
            for (int i = 0; i < trial.count; ++i)
                if (trial.notes[i] < bass && scale::pitchClass (trial.notes[i] - root) != 0
                    && (s.smartDrop2 || fit (trial.notes[i], bass, high) < 0))
                {
                    bass -= 12;
                    break;
                }
        int n = 0;
        for (int i = 0; i < trial.count; ++i)
        {
            const int note = trial.notes[i];
            const bool isRoot = scale::pitchClass (note - root) == 0;
            const int placed = s.smartBass && isRoot ? bass
                             : note == played ? (played >= low && played <= high && played >= bass ? played : -1)
                             : fit (note, std::max (low, bass), high);
            if (placed >= 0)
                trial.notes[n++] = placed;
        }
        trial.count = n;
        std::sort (trial.notes, trial.notes + trial.count);
        const int cost = lead ? movement (previous.notes, trial) : 0;
        if (trial.count > best.notes.count || (trial.count == best.notes.count && cost < least))
        {
            best.notes = trial;
            best.root = root;
            least = cost;
        }
    }
    return best;
}

inline scale::Voices voices (int played, const Settings& s, bool open, const History& history,
                             unsigned attack, History* remember = nullptr) noexcept
{
    // A threshold crossing or settings preview does not advance the phrase.
    const bool same = attack == history.attack && played == history.current.melody;
    const Chord& last = same ? history.previous : history.current;
    const Key key (s);
    const auto chord = arrange (played, choose (played, s, open, key, last), key, s, last);
    if (remember != nullptr)
        *remember = { chord, last, attack };
    return chord.notes;
}
} // namespace vm::smart
