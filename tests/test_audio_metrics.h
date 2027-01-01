#pragma once

namespace
{

/** RMS of `x` over [from, to) seconds. */
inline double ofRms (const std::vector<float>& x, double fs, double from, double to)
{
    double e = 0.0;
    size_t n = 0;
    for (size_t i = (size_t) (from * fs); i < (size_t) (to * fs) && i < x.size(); ++i, ++n)
        e += (double) x[i] * x[i];
    return n > 0 ? std::sqrt (e / (double) n) : 0.0;
}

/** Lowest and highest RMS of `ms` windows over [from, to) seconds. */
inline std::pair<double, double> ofSwing (const std::vector<float>& x, double fs, double from, double to, double ms)
{
    double lo = 1.0e9, hi = 0.0;
    for (double t = from; t + 0.001 * ms <= to; t += 0.001 * ms)
    {
        const double r = ofRms (x, fs, t, t + 0.001 * ms);
        lo = std::min (lo, r);
        hi = std::max (hi, r);
    }
    return { lo, hi };
}
}
