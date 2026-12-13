// ViolinMIDI core - 2.4: the position-adaptive piezo EQ (see PiezoEq.h).
#include "PiezoEq.h"

#include "Types.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace vm
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr float kIdleDb = 0.005f;      // below this a band does nothing
    constexpr float kRedesignDb = 0.002f, kRedesignHz = 0.5f;

    inline float clampF (float v, float lo, float hi) noexcept   { return std::min (hi, std::max (lo, v)); }
    inline bool finite (float v) noexcept                        { return std::isfinite (v); }
}

PiezoEq::Params PiezoEq::target (float index, float tame, float presenceDb) noexcept
{
    const float i = finite (index) ? clampF (index, 0.0f, 1.0f) : 0.5f;
    const float t = finite (tame) ? clampF (tame, 0.0f, 1.0f) : 0.0f;
    const float p = finite (presenceDb) ? clampF (presenceDb, 0.0f, 6.0f) : 0.0f;
    Params b;
    b.bellHz = 2800.0f + 1400.0f * i;
    b.bellDb = -9.0f * i * t;
    b.shelfDb = -6.0f * t * clampF ((i - 0.6f) / 0.4f, 0.0f, 1.0f);
    b.presenceHz = 1800.0f + 2000.0f * std::min (i, 0.5f);
    b.presenceDb = p * clampF (1.0f - i / 0.5f, 0.0f, 1.0f);
    return b;
}

void PiezoEq::prepare (double sampleRate)
{
    fs = sampleRate > 1000.0 ? sampleRate : 48000.0;
    glide = 1.0 - std::exp (-(double) kSubBlock / (kGlideSec * fs));
    reset();
}

void PiezoEq::reset() noexcept
{
    cur = Params();
    designed = cur;
    idle = true;
    for (Section* s : { &presence, &bell, &shelf })
        *s = Section();
    design();
}

void PiezoEq::Section::peak (double rate, double hz, double q, double db) noexcept
{
    const double A = std::pow (10.0, db / 40.0);
    const double w0 = 2.0 * kPi * std::min (hz, 0.45 * rate) / rate;
    const double c = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    const double a0 = 1.0 + alpha / A;
    b0 = (1.0 + alpha * A) / a0;
    b1 = -2.0 * c / a0;
    b2 = (1.0 - alpha * A) / a0;
    a1 = -2.0 * c / a0;
    a2 = (1.0 - alpha / A) / a0;
}

void PiezoEq::Section::highShelf (double rate, double hz, double db) noexcept
{
    // RBJ high shelf, slope 1
    const double A = std::pow (10.0, db / 40.0);
    const double w0 = 2.0 * kPi * std::min (hz, 0.45 * rate) / rate;
    const double c = std::cos (w0), alpha = std::sin (w0) / 2.0 * std::sqrt (2.0);
    const double r = 2.0 * std::sqrt (A) * alpha;
    const double a0 = (A + 1.0) - (A - 1.0) * c + r;
    b0 = A * ((A + 1.0) + (A - 1.0) * c + r) / a0;
    b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c) / a0;
    b2 = A * ((A + 1.0) + (A - 1.0) * c - r) / a0;
    a1 = 2.0 * ((A - 1.0) - (A + 1.0) * c) / a0;
    a2 = ((A + 1.0) - (A - 1.0) * c - r) / a0;
}

double PiezoEq::Section::magnitudeDb (double w) const noexcept
{
    const std::complex<double> z1c = std::polar (1.0, -w), z2c = std::polar (1.0, -2.0 * w);
    const auto num = b0 + b1 * z1c + b2 * z2c;
    const auto den = 1.0 + a1 * z1c + a2 * z2c;
    return 20.0 * std::log10 (std::max (std::abs (num) / std::max (std::abs (den), 1.0e-12), 1.0e-12));
}

void PiezoEq::design() noexcept
{
    presence.peak (fs, cur.presenceHz, kPresenceQ, cur.presenceDb);
    bell.peak (fs, cur.bellHz, kBellQ, cur.bellDb);
    shelf.highShelf (fs, kShelfHz, cur.shelfDb);
    designed = cur;
}

double PiezoEq::responseDb (double hz) const noexcept
{
    const double w = 2.0 * kPi * hz / fs;
    return presence.magnitudeDb (w) + bell.magnitudeDb (w) + shelf.magnitudeDb (w);
}

void PiezoEq::process (const float* in, float* out, int numSamples, float index, const Settings& s) noexcept
{
    const Params want = target (index, s.piezoTame, s.lowPresenceDb);
    const bool wantNothing = std::abs (want.bellDb) < kIdleDb && std::abs (want.shelfDb) < kIdleDb
                          && std::abs (want.presenceDb) < kIdleDb;

    for (int at = 0; at < numSamples; at += kSubBlock)
    {
        const int n = std::min (kSubBlock, numSamples - at);

        // glide towards the wanted bands; all three at rest at 0 dB: a plain copy (the sections are
        // exactly 1 at 0 dB, so their state may be dropped)
        const bool resting = std::abs (cur.bellDb) < kIdleDb && std::abs (cur.shelfDb) < kIdleDb
                          && std::abs (cur.presenceDb) < kIdleDb;
        if (wantNothing && resting)
        {
            if (! idle)
            {
                cur = Params();
                for (Section* sec : { &presence, &bell, &shelf })
                    sec->z1 = sec->z2 = 0.0;
                design();
                idle = true;
            }
            if (out != in)
                std::copy (in + at, in + at + n, out + at);
            continue;
        }
        idle = false;

        const auto move = [this] (float& v, float to) { v += (float) ((double) (to - v) * glide); };
        move (cur.bellHz, want.bellHz);
        move (cur.bellDb, want.bellDb);
        move (cur.shelfDb, want.shelfDb);
        move (cur.presenceHz, want.presenceHz);
        move (cur.presenceDb, want.presenceDb);
        if (std::abs (cur.bellDb - designed.bellDb) > kRedesignDb || std::abs (cur.shelfDb - designed.shelfDb) > kRedesignDb
            || std::abs (cur.presenceDb - designed.presenceDb) > kRedesignDb
            || std::abs (cur.bellHz - designed.bellHz) > kRedesignHz || std::abs (cur.presenceHz - designed.presenceHz) > kRedesignHz)
            design();

        for (int i = at; i < at + n; ++i)
        {
            const double x = std::isfinite (in[i]) ? (double) in[i] : 0.0;
            out[i] = (float) shelf.run (bell.run (presence.run (x)));
        }
    }
}

} // namespace vm
