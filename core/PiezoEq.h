// ViolinMIDI core - 2.4: the position-adaptive piezo EQ (spec 2.2).
//
// Three second-order sections on the audio output only (the engine runs them on
// the audio harmonizer's copy of the input, so the dry violin and every voice get
// them; the detection keeps the raw signal):
//   - piezo harshness cut: a bell (Q 2) whose centre moves from 2.8 kHz (index 0)
//     to 4.2 kHz (index 1), 0 .. -9 dB in proportion to index x piezoTame;
//   - air: a high shelf at 6.5 kHz, 0 .. -6 dB x piezoTame, only for high,
//     overtone-rich notes (index above 0.6; the low strings are untouched);
//   - low-string presence: a peak at 1.8 .. 2.8 kHz (Q 1), 0 .. +lowPresenceDb,
//     inverse to the index and only below index 0.5 (the low strings).
// The index is the string-brightness index of StringToneEstimator. The band
// parameters glide (20 ms) and the coefficients are recomputed every 32 samples
// while they move, so nothing clicks; no latency, no allocation after prepare().
#pragma once

#include <cmath>

namespace vm
{
struct Settings;

class PiezoEq
{
public:
    struct Params
    {
        float bellHz = 3500.0f, bellDb = 0.0f;
        float shelfDb = 0.0f;
        float presenceHz = 2300.0f, presenceDb = 0.0f;
    };

    static constexpr double kShelfHz = 6500.0, kBellQ = 2.0, kPresenceQ = 1.0;
    static constexpr double kGlideSec = 0.02;
    static constexpr int kSubBlock = 32;

    /** The bands for this index (0 .. 1), piezoTame (0 .. 1) and lowPresenceDb (0 .. 6). */
    static Params target (float index, float tame, float presenceDb) noexcept;

    void prepare (double sampleRate);
    void reset() noexcept;

    /** out = EQ (in); `in` and `out` may be the same. Uses Settings::piezoTame and lowPresenceDb. */
    void process (const float* in, float* out, int numSamples, float index, const Settings&) noexcept;

    /** The bands in force (after the glide). */
    const Params& current() const noexcept   { return cur; }
    /** The magnitude response of the bands in force at `hz`, in dB (tests). */
    double responseDb (double hz) const noexcept;

private:
    struct Section
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
        void peak (double fs, double hz, double q, double db) noexcept;
        void highShelf (double fs, double hz, double db) noexcept;
        inline double run (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            if (! (std::abs (z1) >= 1.0e-30)) z1 = 0.0;   // also clears NaN
            if (! (std::abs (z2) >= 1.0e-30)) z2 = 0.0;
            return y;
        }
        double magnitudeDb (double w) const noexcept;
    };

    void design() noexcept;

    double fs = 48000.0, glide = 0.0;
    Params cur, designed;
    bool idle = true;
    Section presence, bell, shelf;
};

} // namespace vm
