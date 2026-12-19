// Synthetic tests run the same wet-only stereo API a caller will use.
#include "../core/DiffuseHall.h"

namespace halltest
{

struct Stereo
{
    explicit Stereo (int samples) : left (samples), right (samples) {}
    std::vector<float> left, right;
};

int samples (int sampleRate, double seconds)
{
    return static_cast<int> (std::lround (sampleRate * seconds));
}

Stereo render (int sampleRate, const vm::DiffuseHall::Parameters& p,
               const std::vector<float>& left, const std::vector<float>& right)
{
    vm::DiffuseHall hall;
    hall.setParameters (p);
    hall.prepare (sampleRate);
    Stereo wet (static_cast<int> (left.size()));
    hall.process (left.data(), right.data(), wet.left.data(), wet.right.data(), static_cast<int> (left.size()));
    return wet;
}

double energy (const Stereo& w, int first, int end)
{
    double sum = 0.0;
    for (int i = first; i < end; ++i)
        sum += static_cast<double> (w.left[i]) * w.left[i]
             + static_cast<double> (w.right[i]) * w.right[i];
    return sum;
}

// For a Gaussian-like diffuse response this fraction is about 0.317.
// Sparse or periodic taps put their energy in far fewer above-RMS samples.
double density (const std::vector<float>& x, int first, int end)
{
    double sum = 0.0;
    for (int i = first; i < end; ++i)
        sum += static_cast<double> (x[i]) * x[i];
    const double rms = std::sqrt (sum / (end - first));
    int count = 0;
    for (int i = first; i < end; ++i)
        count += std::abs (x[i]) > rms ? 1 : 0;
    return static_cast<double> (count) / (end - first);
}

double correlation (const Stereo& w, int first, int end)
{
    double x2 = 0.0, y2 = 0.0, xy = 0.0;
    for (int i = first; i < end; ++i)
    {
        const double x = w.left[i], y = w.right[i];
        x2 += x * x;
        y2 += y * y;
        xy += x * y;
    }
    return xy / std::sqrt (x2 * y2);
}

bool finiteNormal (const Stereo& w, float bound)
{
    for (const auto* ch : { &w.left, &w.right })
        for (const float x : *ch)
            if (! std::isfinite (x) || std::abs (x) > bound || std::fpclassify (x) == FP_SUBNORMAL)
                return false;
    return true;
}

bool equal (const Stereo& a, const Stereo& b)
{
    return a.left == b.left && a.right == b.right;
}

void addBow (std::vector<float>& input, std::vector<float>& marker, int start, int rate, double hz)
{
    const int duration = samples (rate, 0.035);
    const int markerSamples = samples (rate, 0.004);
    unsigned random = 0x92345eafu;
    constexpr double pi = 3.14159265358979323846;
    marker.resize (markerSamples);
    for (int i = 0; i < duration; ++i)
    {
        const double t = static_cast<double> (i) / rate;
        const double phase = 2.0 * pi * hz * t;
        const double envelope = std::min (1.0, t / 0.005) * std::min (1.0, (0.035 - t) / 0.007);
        const double string = 0.30 * envelope * (std::sin (phase) + 0.5 * std::sin (2.0 * phase)
            + 0.3 * std::sin (3.0 * phase) + 0.2 * std::sin (5.0 * phase));
        float attack = 0.0f;
        if (i < markerSamples)
        {
            // Known bow-noise signature, not a pure tone whose periodicity
            // could give a high match even without a recognisable attack.
            random ^= random << 13;
            random ^= random >> 17;
            random ^= random << 5;
            const double noise = static_cast<double> (random & 65535u) / 32767.5 - 1.0;
            attack = static_cast<float> (0.28 * noise * std::sin (pi * i / markerSamples));
            marker[i] = attack;
        }
        input[start + i] += static_cast<float> (string) + attack;
    }
}

// Matched amplitude of a shifted copy of the marker, relative to the input.
// A copy at half amplitude scores around 0.5 regardless of the delay.
double strongestMarker (const Stereo& wet, const std::vector<float>& marker, int first, int end)
{
    // First difference reduces the sustained fundamental's contribution
    // without reducing the relative score of a dry repeated stroke.
    std::vector<double> gradient (marker.size());
    double markerEnergy = 0.0;
    for (std::size_t j = 1; j < marker.size(); ++j)
    {
        gradient[j] = static_cast<double> (marker[j]) - marker[j - 1];
        markerEnergy += gradient[j] * gradient[j];
    }
    double strongest = 0.0;
    for (int i = first; i < end; ++i)
    {
        double left = 0.0, right = 0.0;
        for (std::size_t j = 1; j < gradient.size(); ++j)
        {
            left += (static_cast<double> (wet.left[i + j]) - wet.left[i + j - 1]) * gradient[j];
            right += (static_cast<double> (wet.right[i + j]) - wet.right[i + j - 1]) * gradient[j];
        }
        strongest = std::max ({ strongest, std::abs (left), std::abs (right) });
    }
    return strongest / markerEnergy;
}

double strongestEnergyRise (const Stereo& wet, int first, int end, int window)
{
    double rise = 0.0, peak = 0.0;
    for (int i = 0; i + window <= end; i += window)
        peak = std::max (peak, energy (wet, i, i + window));
    for (int i = first; i + window <= end; i += window)
    {
        const double current = energy (wet, i, i + window);
        const double preceding = energy (wet, i - 4 * window, i) / 4.0;
        // Cap the comparison floor at 20 dB below the strongest observed
        // window, so absolute silence does not create an unbounded score.
        rise = std::max (rise, current / std::max ({ preceding, 0.01 * peak, 1.0e-8 }));
    }
    return rise;
}

double timeToMinus30 (const Stereo& w, int sampleRate)
{
    const int length = static_cast<int> (w.left.size());
    const int from = samples (sampleRate, 0.05);
    const double threshold = 0.001 * energy (w, from, length);
    double tail = 0.0;
    for (int i = length - 1; i >= from; --i)
    {
        tail += static_cast<double> (w.left[i]) * w.left[i] + static_cast<double> (w.right[i]) * w.right[i];
        if (tail >= threshold)
            return static_cast<double> (i - from) / sampleRate;
    }
    return 0.0;
}

std::vector<float> tone (int rate, double hz)
{
    std::vector<float> v (samples (rate, 0.7), 0.0f);
    const int on = samples (rate, 0.180);
    constexpr double pi = 3.14159265358979323846;
    for (int i = 0; i < on; ++i)
    {
        const double envelope = std::sin (pi * i / on);
        v[i] = static_cast<float> (0.5 * envelope * envelope * std::sin (2.0 * pi * hz * i / rate));
    }
    return v;
}

} // namespace halltest

void diffuseHallDensity()
{
    using namespace halltest;
    for (const int rate : { 44100, 48000, 96000 })
    {
        for (const float diffusion : { 0.0f, 0.8f, 1.0f })
        {
            vm::DiffuseHall::Parameters p;
            p.diffusion = diffusion;
            p.decaySeconds = 8.0f;
            p.preDelayMs = 0.0f;
            std::vector<float> impulse (samples (rate, 0.30), 0.0f);
            impulse[0] = 1.0f;
            const Stereo wet = render (rate, p, impulse, impulse);
            const int a = samples (rate, 0.013), b = samples (rate, 0.04);
            const int c = samples (rate, 0.10), d = samples (rate, 0.18);
            const double early = std::min (density (wet.left, a, b), density (wet.right, a, b));
            const double built = std::min (density (wet.left, b, c), density (wet.right, b, c));
            const double late = std::min (density (wet.left, c, d), density (wet.right, c, d));
            const double stereo = correlation (wet, b, d);
            check (energy (wet, 0, samples (rate, 0.012)) == 0.0 && energy (wet, a, b) > 0.001,
                   "%d Hz: early wet reflections arrive without a dry copy", rate);
            check (early > 0.18 && built > 0.26 && late > 0.26,
                   "%d Hz/diff %.1f: echo density %.3f early, %.3f built, %.3f late",
                   rate, diffusion, early, built, late);
            check (std::abs (stereo) < 0.25, "%d Hz/diff %.1f: wet channels correlate %.3f", rate, diffusion, stereo);
            if (gVerbose)
                info ("%d Hz/diff %.1f: above-RMS fraction %.3f / %.3f / %.3f, stereo correlation %+.3f",
                      rate, diffusion, early, built, late, stereo);
        }
    }
}

void diffuseHallShortBow()
{
    using namespace halltest;
    for (const int rate : { 44100, 48000 })
    {
        const int length = samples (rate, 0.7);
        std::vector<float> dry (length, 0.0f), marker;
        addBow (dry, marker, 0, rate, 442.0);
        vm::DiffuseHall::Parameters p;
        p.decaySeconds = 8.0f;
        p.preDelayMs = 0.0f;
        const Stereo wet = render (rate, p, dry, dry);
        Stereo repeat (length);
        const int delay = samples (rate, 0.139);
        for (int i = 0; i < length; ++i)
        {
            repeat.left[i] = i >= delay ? 0.5f * (dry[i - delay] + repeat.left[i - delay]) : 0.0f;
            repeat.right[i] = repeat.left[i];
        }
        const int markerFirst = samples (rate, 0.070), markerEnd = samples (rate, 0.500);
        const double markerPeak = strongestMarker (wet, marker, markerFirst, markerEnd);
        const double repeatPeak = strongestMarker (repeat, marker, markerFirst, markerEnd);
        const int window = samples (rate, 0.010);
        const double energyRise = strongestEnergyRise (wet, samples (rate, 0.10), markerEnd, window);
        const double repeatRise = strongestEnergyRise (repeat, samples (rate, 0.10), markerEnd, window);
        check (markerPeak < 0.05 && repeatPeak > 0.45,
               "%d Hz: late shifted attack %.3f vs %.3f for a feedback echo", rate, markerPeak, repeatPeak);
        check (energyRise < 4.0 && repeatRise > 10.0,
               "%d Hz: late 10-ms energy rise %.2fx vs %.2fx for a feedback echo", rate, energyRise, repeatRise);
        check (energy (wet, samples (rate, 0.30), samples (rate, 0.50)) > 0.01,
               "%d Hz: reducing repeated attacks did not just silence the tail", rate);
        if (gVerbose)
            info ("%d Hz: strongest late attack %.3f vs %.3f; 10-ms energy rise %.2fx vs %.2fx",
                  rate, markerPeak, repeatPeak, energyRise, repeatRise);

        // A second bow can begin over the first note's tail. Verify the return
        // contains both and is not reset when a new source arrives.
        std::vector<float> next (length, 0.0f);
        const int start = samples (rate, 0.10);
        addBow (next, marker, start, rate, 660.0);
        const Stereo onlyNext = render (rate, p, next, next);
        for (int i = 0; i < length; ++i)
            next[i] += dry[i];
        const Stereo both = render (rate, p, next, next);
        float maxError = 0.0f;
        for (int i = start; i < length; ++i)
        {
            maxError = std::max ({ maxError, std::abs (both.left[i] - (wet.left[i] + onlyNext.left[i])),
                                  std::abs (both.right[i] - (wet.right[i] + onlyNext.right[i])) });
        }
        const int stop = samples (rate, 0.18);
        check (maxError < 2.0e-6f && energy (wet, start, stop) > 0.01 && energy (onlyNext, start, stop) > 0.01,
               "%d Hz: wet return carries overlapping bows (sum error %.3g)", rate, maxError);
    }
}

void diffuseHallDecayFilters()
{
    using namespace halltest;
    for (const int rate : { 44100, 48000 })
    {
        vm::DiffuseHall::Parameters p;
        p.preDelayMs = 0.0f;
        p.dampingHz = 18000.0f;
        p.lowCutHz = 20.0f;
        std::vector<float> impulse (samples (rate, 12.0), 0.0f);
        impulse[0] = 1.0f;
        p.decaySeconds = 0.5f;
        const Stereo brief = render (rate, p, impulse, impulse);
        p.decaySeconds = 2.5f;
        const Stereo mid = render (rate, p, impulse, impulse);
        p.decaySeconds = 8.0f;
        const Stereo extended = render (rate, p, impulse, impulse);
        const double shortTime = timeToMinus30 (brief, rate);
        const double midTime = timeToMinus30 (mid, rate);
        const double longTime = timeToMinus30 (extended, rate);
        check (shortTime > 0.10 && shortTime < 0.40 && midTime > 0.80 && midTime < 1.40
               && longTime > 2.45 && longTime < 4.30, "%d Hz: -30 dB decay %.2f / %.2f / %.2f s",
               rate, shortTime, midTime, longTime);
        if (gVerbose)
            info ("%d Hz: -30 dB decay %.3f / %.3f / %.3f s (0.5 / 2.5 / 8 s nominal RT60)",
                  rate, shortTime, midTime, longTime);

        p.decaySeconds = 2.5f;
        p.highCutHz = 18000.0f;
        const auto highTone = tone (rate, 5500.0);
        const Stereo bright = render (rate, p, highTone, highTone);
        p.dampingHz = 1000.0f;
        const Stereo dark = render (rate, p, highTone, highTone);
        const int tailStart = samples (rate, 0.24), tailEnd = samples (rate, 0.42);
        const double darkRatio = energy (dark, tailStart, tailEnd) / energy (bright, tailStart, tailEnd);
        p.dampingHz = 18000.0f;
        p.highCutHz = 1000.0f;
        const Stereo dull = render (rate, p, highTone, highTone);
        const int nearStart = samples (rate, 0.04), nearEnd = samples (rate, 0.19);
        const double dullRatio = energy (dull, nearStart, nearEnd) / energy (bright, nearStart, nearEnd);
        check (darkRatio < 0.20 && dullRatio < 0.07,
               "%d Hz: damping tail energy %.4f, high-cut near energy %.4f of open controls", rate, darkRatio, dullRatio);

        p.highCutHz = 18000.0f;
        const auto lowTone = tone (rate, 80.0);
        const Stereo bass = render (rate, p, lowTone, lowTone);
        p.lowCutHz = 500.0f;
        const Stereo thin = render (rate, p, lowTone, lowTone);
        const int end = static_cast<int> (lowTone.size());
        const double bassRatio = energy (thin, 0, end) / energy (bass, 0, end);
        check (bassRatio < 0.08, "%d Hz: low-cut energy %.4f of open control", rate, bassRatio);
        if (gVerbose)
            info ("%d Hz: damping/high-cut/low-cut relative energies %.4f / %.4f / %.4f",
                  rate, darkRatio, dullRatio, bassRatio);
    }
}

void diffuseHallLifecycle()
{
    using namespace halltest;
    const int rate = 48000, n = samples (rate, 0.63);
    std::vector<float> left (n, 0.0f), right (n, 0.0f), marker;
    addBow (left, marker, 0, rate, 422.0);
    addBow (right, marker, 2331, rate, 634.0);

    vm::DiffuseHall hall;
    Stereo uninitialised (n);
    uninitialised.left[0] = 1.0f;
    hall.reset();
    hall.process (nullptr, nullptr, nullptr, nullptr, 0);
    hall.process (left.data(), right.data(), uninitialised.left.data(), uninitialised.right.data(), n);
    check (energy (uninitialised, 0, n) == 0.0, "wet return before prepare is exact silence");

    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    const float max = std::numeric_limits<float>::max(), tiny = std::numeric_limits<float>::denorm_min();
    vm::DiffuseHall::Parameters invalid { inf, 200.0f, -20.0f, -1.0f, nan, 45000.0f };
    vm::DiffuseHall::Parameters bounded { 2.4f, 100.0f, 0.0f, 20.0f, 9500.0f, 18000.0f };
    left[4] = nan; right[4] = -inf;
    left[9] = max; right[9] = -max;
    left[15] = tiny;
    Stereo safe = render (rate, invalid, left, right);
    left[4] = right[4] = left[15] = 0.0f;
    left[9] = 4.0f; right[9] = -4.0f;
    const Stereo reference = render (rate, bounded, left, right);
    check (equal (safe, reference) && finiteNormal (safe, 2.0f), "non-finite/outlier send and controls sanitise");

    vm::DiffuseHall::Parameters withNoDelay = bounded;
    withNoDelay.preDelayMs = 0.0f;
    const Stereo immediate = render (rate, withNoDelay, left, right);
    const int delay = samples (rate, 0.10);
    check (energy (reference, 0, delay) == 0.0
           && std::equal (reference.left.begin() + delay, reference.left.end(), immediate.left.begin())
           && std::equal (reference.right.begin() + delay, reference.right.end(), immediate.right.begin()),
           "100 ms predelay shifts only the wet response, without changing its shape");

    hall.setParameters (bounded);
    hall.prepare (nan);
    Stereo inPlace (n);
    inPlace.left = left;
    inPlace.right = right;
    hall.process (inPlace.left.data(), inPlace.right.data(), inPlace.left.data(), inPlace.right.data(), n);
    check (equal (inPlace, reference), "invalid rate falls back to 48 kHz, in-place works");

    const auto runWithAutomation = [&] (int block)
    {
        vm::DiffuseHall live;
        live.prepare (rate);
        Stereo out (n);
        for (int pos = 0; pos < n;)
        {
            // Same update sample, but distinct partitioning on each run.
            const int change = pos < 1233 ? 1233 : pos < 1459 ? 1459 : n;
            if (pos == 1233)
                live.setParameters (bounded);
            if (pos == 1459)
                live.setParameters (withNoDelay); // second tap while first is still fading
            const int count = std::min (block, change - pos);
            live.process (left.data() + pos, right.data() + pos, out.left.data() + pos, out.right.data() + pos, count);
            pos += count;
        }
        return out;
    };
    const Stereo large = runWithAutomation (2048);
    const Stereo small = runWithAutomation (17);
    check (equal (large, small) && finiteNormal (large, 2.0f), "block invariance through parameter automation");

    hall.setParameters (withNoDelay);
    hall.process (nullptr, nullptr, safe.left.data(), safe.right.data(), n);
    check (energy (safe, 0, n) > 0.1, "null input processes an already ringing tail");
    hall.reset();
    hall.process (nullptr, nullptr, safe.left.data(), safe.right.data(), n);
    check (energy (safe, 0, n) == 0.0, "reset flushes pre-delay, scattering, feedback and filters");
    hall.process (left.data(), right.data(), safe.left.data(), safe.right.data(), n);
    check (equal (safe, immediate), "reset takes latest params and exactly matches a fresh instance");

    // Same host can re-prepare at a new rate, and no energy survives a silence
    // reset. Extreme rate/parameter combinations also handle full-scale send.
    for (const int edgeRate : { 8000, 192000 })
    {
        const int edgeN = samples (edgeRate, 0.45);
        std::vector<float> full (edgeN, 0.0f);
        std::fill_n (full.begin(), samples (edgeRate, 0.12), 1.0f);
        hall.prepare (edgeRate);
        hall.setParameters ({ 8.0f, 100.0f, 1.0f, 500.0f, 18000.0f, 18000.0f });
        hall.reset();
        Stereo edge (edgeN);
        hall.process (full.data(), full.data(), edge.left.data(), edge.right.data(), edgeN);
        check (finiteNormal (edge, 2.0f) && energy (edge, 0, edgeN) > 0.001,
               "%d Hz: full-scale signal produces a stable and finite wet return", edgeRate);
    }
}
