// Optional detector pre-filter. Never feed this signal to Solo Dry.
#pragma once
#include "Biquad.h"
#include "Types.h"
#include <algorithm>
#include <cmath>

namespace vm
{
class InputFilter
{
    struct Chain
    {
        Biquad hp, lp, notch;
        bool low = false, high = false, cut = false;
        float highHz = 0, lowHz = 0, stop = 0, q = 0;
        bool matches (const Settings& s) const noexcept
        {
            const auto same = [] (float a, float b)
            {
                return std::abs (a - b) < 1e-6f || (! std::isfinite (a) && ! std::isfinite (b));
            };
            return s.preHighPass == high && s.preLowPass == low && s.preNotch == cut
                && (!high || same (s.preHighHz, highHz)) && (!low || same (s.preLowHz, lowHz))
                && (!cut || (same (s.preNotchHz, stop) && same (s.preNotchQ, q)));
        }
        double process (double x) noexcept
        {
            if (cut)  x = notch.process (x);
            if (high) x = hp.process (x);
            if (low)  x = lp.process (x);
            return x;
        }
    } now, previous;
    double rate = 44100;
    int ramp = 1, remaining = 0;
    bool started = false;
public:
    void prepare (double sampleRate) noexcept
    {
        *this = {};
        rate = sampleRate > 1000 && sampleRate < 1.0e6 ? sampleRate : 44100;
        ramp = std::max (1, (int) (rate * 0.008));
    }
    void configure (const Settings& s) noexcept
    {
        if (remaining > 0) return;
        if (! now.matches (s))
        {
            previous = now;
            now = {};
            now.high = s.preHighPass; now.highHz = s.preHighHz;
            now.low = s.preLowPass; now.lowHz = s.preLowHz;
            now.cut = s.preNotch; now.stop = s.preNotchHz; now.q = s.preNotchQ;
            const auto hz = [this] (double v, double lo, double hi)
            {
                return std::min (0.45 * rate, std::clamp (std::isfinite (v) ? v : lo, lo, hi));
            };
            if (now.high) now.hp.setHighpass (rate, hz (now.highHz, 20, 200), 0.707107);
            if (now.low) now.lp.setLowpass (rate, hz (now.lowHz, 1500, 18000), 0.707107);
            if (now.cut) now.notch.setNotch (rate, hz (now.stop, 40, 120),
                std::isfinite (now.q) ? std::clamp (now.q, 2.f, 40.f) : 12.f);
            if (started) remaining = ramp;
        }
        started = true;
    }
    double process (double x) noexcept
    {
        const double y = now.process (x);
        if (!remaining) return y;
        return y + (previous.process (x) - y) * ((double) --remaining / ramp);
    }
};
} // namespace vm
