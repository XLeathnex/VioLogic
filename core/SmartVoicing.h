// R11: a small diatonic chord palette shared by MIDI and the audio harmonizer.
// All work is bounded by the five voices of a ninth chord, on chord changes only.
#pragma once

#include "Types.h"

#include <algorithm>
#include <cstdlib>

namespace vm::smart
{
struct Formula
{
    int count;
    int steps[5];   // semitones of the template, read diatonically as in Scale.h
};

constexpr Formula palette[] = {
    { 3, { 0, 4, 7 } },         // triad
    { 3, { 0, 2, 7 } },         // sus2
    { 3, { 0, 5, 7 } },         // sus4
    { 4, { 0, 4, 7, 10 } },     // seventh
    { 5, { 0, 4, 7, 10, 14 } }, // ninth
    { 4, { 0, 4, 7, 14 } }      // add9
};
static_assert (sizeof (palette) / sizeof (Formula) == static_cast<int> (SmartChord::Count));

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

inline scale::Voices voices (int played, const Settings& s, bool open, const scale::Voices& previous) noexcept
{
    const auto& f = palette[std::clamp ((int) s.smartChord, 0, (int) SmartChord::Count - 1)];
    const int count = s.smartDynamics && ! open ? 3 : f.count;
    scale::Voices best;
    int least = 10000;
    const bool lead = s.smartLeading && previous.count > 0;
    // First candidate wins ties. Start in root position, or with the fifth
    // on top. With the melody on top, the root or third may also carry it.
    // The melody can never be an extension that the RMS switch removes.
    const int alternatives = ! lead ? 1 : (s.smartMelodyTop ? 3 : count + 1);
    for (int k = 0; k < alternatives; ++k)
    {
        const int anchor = s.smartMelodyTop ? (2 - k) : 0;
        const int ceiling = s.smartMelodyTop || k == 0 ? 0 : f.steps[k - 1] % 12;
        scale::Voices trial;
        for (int i = 0; i < count; ++i)
        {
            int distance = f.steps[i] - f.steps[anchor];
            if (s.smartMelodyTop || k != 0)
                while (distance > ceiling)
                    distance -= 12;
            const int n = played + scale::templateInterval (played, s.keyRoot, s.scaleMode, distance, true);
            if (n >= 0 && n <= 127)
                trial.notes[trial.count++] = n;
        }
        std::sort (trial.notes, trial.notes + trial.count);
        if (s.smartDrop2 && trial.count >= 3)
        {
            int& second = trial.notes[trial.count - 2];
            if (second == played)   // never move the player's own note
                continue;
            if (second >= 12)
                second -= 12;
            std::sort (trial.notes, trial.notes + trial.count);
        }
        const int cost = lead ? movement (previous, trial) : 0;
        if (trial.count > best.count || (trial.count == best.count && cost < least))
        {
            least = cost;
            best = trial;
        }
    }
    return best;
}
} // namespace vm::smart
