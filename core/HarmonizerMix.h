// Per-companion controls, in the same order as the harmony notes with
// the played note removed. Shared by both audio renderers and MIDI.
#pragma once
#include "Biquad.h"
#include "Types.h"
#include <algorithm>
#include <cmath>

namespace vm::companion
{
inline float gain (const Settings& s, int index) noexcept
{
    const float db = s.voiceGainDb[index];
    if (s.voiceSilent (index))
        return 0;
    return std::abs (db) > 0 && std::isfinite (db) ? std::pow (10.0f, std::min (db, 6.0f) * 0.05f) : 1.0f;
}

// Trim towards either edge, leaving the automatic position untouched
// at centre. Consequently both endpoints are reachable at every width.
inline float pan (const Settings& s, int index, float automatic) noexcept
{
    const float offset = std::clamp (s.voicePan[index], -1.0f, 1.0f);
    if (! std::isfinite (offset) || std::abs (offset) < 1.0e-8f)
        return automatic;
    return automatic * (1.0f - std::abs (offset)) + offset;
}

// A bright harmonic can be very periodic. The flatness detector upstream
// correctly identifies a tone, but cannot catch a harsh shifted partial.
// Measure the actual companion sum before effects instead. The stereo pair
// shares a single gain envelope, so the stereo image does not wander.
class ResonanceControl
{
public:
    void prepare (double fs) noexcept
    {
        available = fs >= 16000;
        if (available)
            for (auto& f : reject) f.setNotch (fs, 3920, 1.6);
        measure = 1 - std::exp (-1 / (.014 * fs));
        attack = 1 - std::exp (-1 / (.021 * fs));
        recover = 1 - std::exp (-1 / (.120 * fs));
        reset();
    }

    void reset() noexcept
    {
        for (auto& f : reject) f.reset();
        energy = band = amount = 0;
        active = false;
    }

    void process (float& left, float& right, const Settings& s, float blend,
                  float rootL = 0, float rootR = 0) noexcept
    {
        if (! available || blend <= 0 || ! s.artifactGate || ! (s.artifactStrength > 0)
            || ! (s.artifactThreshold > 0))
        {
            if (active) reset();
            return;
        }

        const double l = left - rootL, r = right - rootR;
        if (! (std::abs (l) < 1.0e6 && std::abs (r) < 1.0e6)) return;
        active = true;
        const double a = l - reject[0].process (l);
        const double b = r - reject[1].process (r);
        energy += (l * l + r * r - energy) * measure;
        band += (a * a + b * b - band) * measure;
        // Smooth knee above 12% of the power around the bridge resonance.
        // Cap at -3.1 dB in the centre. Preserve short bow and pick attacks.
        const double t = std::clamp ((band / (energy + 1.0e-9) - .12) * 5, 0.0, 1.0);
        const double target = .30 * t * t * (3 - 2 * t);
        amount += (target - amount) * (target > amount ? attack : recover);
        const double depth = amount * blend * std::min (s.artifactStrength, 1.0f)
                           * std::min (s.artifactThreshold * 2, 1.0f);
        left -= (float) (a * depth);
        right -= (float) (b * depth);
        if (energy < 1.0e-28) reset();
    }

private:
    Biquad reject[2];
    double energy = 0, band = 0, amount = 0;
    double measure = 0, attack = 0, recover = 0;
    bool available = false, active = false;
};
} // namespace vm::companion
