// The parts of AudioHost that decide something, as plain C++ without JUCE, so
// the tests can check them (2.1): the chord meter packed into one word, the
// level's lowest and highest value between two snapshots, the moment a chunk
// of input was heard (for the camera's bow cue), and what of the chord
// keyboard's MIDI goes into the queue. All of it is real-time safe.
#pragma once

#include "Types.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace hostparts
{

/** The chord in force as the display gets it (Engine::Meter's chord fields). */
struct ChordFields
{
    int  root = -1, quality = 0, bass = -1;   ///< root and bass: pitch class or -1
    int  scaleRoot = 0, scaleType = 0, keyTonic = 0;
    bool active = false;
};

/** One word, so the window never sees half of a change: root + 1 (5 bits), quality (5),
    bass + 1 (5), scale type (5), scale root (4), key tonic (4), active (1). Values outside
    their range are clamped (pitch classes to -1 .. 11, quality 0 .. 31, scale type 0 .. 31). */
inline uint32_t packChord (const ChordFields& c) noexcept
{
    const auto pc  = [] (int v) { return (uint32_t) (std::min (std::max (v, -1), 11) + 1); };   // 0 .. 12
    const auto pc0 = [] (int v) { return (uint32_t) std::min (std::max (v, 0), 11); };          // 0 .. 11
    const auto f5  = [] (int v) { return (uint32_t) std::min (std::max (v, 0), 31); };
    return pc (c.root) | (f5 (c.quality) << 5) | (pc (c.bass) << 10) | (f5 (c.scaleType) << 15)
         | (pc0 (c.scaleRoot) << 20) | (pc0 (c.keyTonic) << 24) | ((c.active ? 1u : 0u) << 28);
}

inline ChordFields unpackChord (uint32_t w) noexcept
{
    ChordFields c;
    c.root      = (int) (w & 31u) - 1;
    c.quality   = (int) ((w >> 5) & 31u);
    c.bass      = (int) ((w >> 10) & 31u) - 1;
    c.scaleType = (int) ((w >> 15) & 31u);
    c.scaleRoot = (int) ((w >> 20) & 15u);
    c.keyTonic  = (int) ((w >> 24) & 15u);
    c.active    = ((w >> 28) & 1u) != 0;
    return c;
}

/** The lowest and highest level since the last take() (the display's min/max band). The
    audio thread calls note(), the window take(). Both values live in one atomic word, so
    every level noted counts for exactly one interval; lock-free on both sides. */
class LevelRange
{
public:
    static constexpr float kEmptyLow = 1000.0f, kEmptyHigh = -1000.0f;

    void note (float levelDb) noexcept
    {
        if (! (levelDb > -1000.0f && levelDb < 1000.0f))
            return;   // also NaN
        uint64_t word = both.load (std::memory_order_relaxed);
        for (;;)
        {
            float lo = 0.0f, hi = 0.0f;
            unpack (word, lo, hi);
            if (levelDb >= lo && levelDb <= hi)
                return;
            if (both.compare_exchange_weak (word, pack (std::min (lo, levelDb), std::max (hi, levelDb)), std::memory_order_relaxed))
                return;
        }
    }

    /** Starts the next interval. If nothing was noted since the last call (no block came),
        both are `levelDb`, the level shown now. */
    void take (float levelDb, float& minDb, float& maxDb) noexcept
    {
        float lo = 0.0f, hi = 0.0f;
        unpack (both.exchange (pack (kEmptyLow, kEmptyHigh)), lo, hi);
        if (lo > hi)
        {
            minDb = maxDb = levelDb;
            return;
        }
        minDb = lo;
        maxDb = hi;
    }

private:
    static uint64_t pack (float lo, float hi) noexcept
    {
        uint32_t a = 0, b = 0;
        std::memcpy (&a, &lo, sizeof (a));
        std::memcpy (&b, &hi, sizeof (b));
        return ((uint64_t) a << 32) | (uint64_t) b;
    }

    static void unpack (uint64_t w, float& lo, float& hi) noexcept
    {
        const uint32_t a = (uint32_t) (w >> 32), b = (uint32_t) (w & 0xFFFFFFFFu);
        std::memcpy (&lo, &a, sizeof (a));
        std::memcpy (&hi, &b, sizeof (b));
    }

    std::atomic<uint64_t> both { pack (kEmptyLow, kEmptyHigh) };
    static_assert (std::atomic<uint64_t>::is_always_lock_free, "read and written by the audio thread");
};

/** When the last sample of the chunk [offset, offset + n) of a block of numSamples was
    heard, on the clock of `callbackSec` (the callback's start, right after the block's last
    sample came in), in seconds. */
inline double heardSec (double callbackSec, double inputLatencySec, int numSamples, int offset, int n,
                        double sampleRate) noexcept
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    return callbackSec - std::max (0.0, inputLatencySec) - (double) std::max (0, numSamples - offset - n) / rate;
}

/** A message from the chord keyboard as a queue entry: one to three bytes, the first a status
    byte (0xFF alone means "every key up"). False for anything else. */
inline bool chordEvent (const uint8_t* data, int size, vm::MidiEvent& e) noexcept
{
    if (data == nullptr || size < 1 || size > 3 || (data[0] & 0x80) == 0)
        return false;
    e = vm::MidiEvent();
    e.size = (uint8_t) size;
    for (int i = 0; i < size; ++i)
        e.bytes[i] = data[i];
    return true;
}

} // namespace hostparts
