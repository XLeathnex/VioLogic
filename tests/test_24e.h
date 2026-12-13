// Tests for 2.4 area E: the open strings and tone fingerprints of the calibration (step 8, the
// 3rd position), the string-brightness index (StringToneEstimator) and the adaptive piezo EQ
// (PiezoEq) on the audio output, the new values in settings text and Geigen-Preset.
// Uses the helpers of test_calibration.h.
#pragma once

namespace
{

// A steady tone of harmonics 1 .. 40 (below 0.45 fs), harmonic k at k^-rolloff, at `levelDb` RMS,
// with a short fade-in and a floor noise of -90 dB.
inline std::vector<float> e24Tone (double fs, double note, double rolloff, double seconds, double levelDb = -20.0,
                                   unsigned seed = 1)
{
    const double f0 = vmtest::noteToHz (note);
    const int harmonics = std::max (1, std::min (40, (int) (0.45 * fs / f0)));
    std::vector<double> a ((size_t) harmonics + 1, 0.0);
    double power = 0.0;
    for (int k = 1; k <= harmonics; ++k)
    {
        a[(size_t) k] = std::pow ((double) k, -rolloff);
        power += 0.5 * a[(size_t) k] * a[(size_t) k];
    }
    const double norm = vmtest::dbToLin (levelDb) / std::sqrt (power);
    std::mt19937 rng (seed);
    std::normal_distribution<double> g (0.0, vmtest::dbToLin (-90.0));
    std::vector<float> x ((size_t) (seconds * fs));
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / fs;
        double v = 0.0;
        for (int k = 1; k <= harmonics; ++k)
            v += a[(size_t) k] * std::sin (2.0 * vmtest::kPi * f0 * k * t + 0.37 * k);
        x[i] = (float) (std::min (1.0, t / 0.02) * norm * v + g (rng));
    }
    return x;
}

// The fingerprint of tones as the calibration takes it: windows every 20 ms after 100 ms of each note.
inline vm::tone::Print e24Print (double fs, const std::vector<double>& notes, double rolloff)
{
    vm::tone::Accumulator acc;
    std::vector<float> scratch ((size_t) (0.1 * fs));
    unsigned seed = 11;
    for (double note : notes)
    {
        const auto x = e24Tone (fs, note, rolloff, 0.5, -20.0, seed++);
        const double f0 = vmtest::noteToHz (note);
        const int n = vm::tone::windowLength (fs, f0);
        for (size_t end = (size_t) (0.1 * fs); end <= x.size(); end += (size_t) (0.02 * fs))
        {
            vm::tone::Features f;
            if (vm::tone::measureWindow (x.data() + end - (size_t) n, n, fs, f0, scratch.data(), f))
                acc.add (f);
        }
    }
    return acc.print();
}

//==============================================================================
// One window: the harmonics, the high band and the centroid of a tone of known spectrum.
void tone24Window()
{
    const double fs = 48000.0, note = 64.0, f0 = vmtest::noteToHz (note), rolloff = 1.3;
    const auto x = e24Tone (fs, note, rolloff, 0.3);
    const int n = vm::tone::windowLength (fs, f0);
    check (n == (int) std::lround (std::max (4.0 * fs / f0, 0.023 * fs)), "the window holds four periods, at least 23 ms (%d samples)", n);
    check (vm::tone::windowLength (fs, 60.0) == (int) std::lround (4.0 * fs / 60.0) && vm::tone::windowLength (fs, 30.0) == (int) std::lround (0.09 * fs)
               && vm::tone::windowLength (fs, 3000.0) == (int) std::lround (0.023 * fs),
           "the window is 23 .. 90 ms long");

    std::vector<float> scratch ((size_t) n);
    vm::tone::Features f;
    check (vm::tone::measureWindow (x.data() + x.size() - (size_t) n, n, fs, f0, scratch.data(), f) && f.valid, "a tone is measured");

    double worst = 0.0;
    for (int k = 2; k <= vm::tone::kHarmonics; ++k)
        worst = std::max (worst, std::abs ((double) f.harmonicDb[k - 2] - (-20.0 * rolloff * std::log10 ((double) k))));
    check (worst < 1.0, "harmonics 2 .. 8 relative to the fundamental within 1 dB (worst %.2f dB)", worst);

    // what a fourth-order Butterworth high-pass at 2.5 kHz leaves of the harmonics
    const int harmonics = std::min (40, (int) (0.45 * fs / f0));
    double high = 0.0, power = 0.0, weighted = 0.0;
    for (int k = 1; k <= harmonics; ++k)
    {
        const double p = std::pow ((double) k, -2.0 * rolloff), hz = k * f0;
        high += p / (1.0 + std::pow (2500.0 / hz, 8.0));
        if (k <= vm::tone::kHarmonics)
        {
            power += p;
            weighted += p * hz;
        }
    }
    const double hfWanted = 10.0 * std::log10 (high);
    check (std::abs (f.hfRatioDb - hfWanted) < 1.5, "high band %.2f dB, expected %.2f dB", f.hfRatioDb, hfWanted);
    check (std::abs (f.centroidHz / (weighted / power) - 1.0) < 0.02, "centroid %.0f Hz, expected %.0f Hz", f.centroidHz, weighted / power);

    // silence and garbage
    std::vector<float> zero ((size_t) n, 0.0f);
    check (! vm::tone::measureWindow (zero.data(), n, fs, f0, scratch.data(), f), "silence is no window");
    zero[10] = std::numeric_limits<float>::quiet_NaN();
    vm::tone::measureWindow (zero.data(), n, fs, f0, scratch.data(), f);
    check (std::isfinite (f.hfRatioDb) && std::isfinite (f.centroidHz), "a NaN sample gives finite features");

    // a brighter tone: higher centroid, more high band, smaller distance to its own print
    const auto bright = e24Print (fs, { 69, 71, 72, 74, 76 }, 0.8), warm = e24Print (fs, { 65, 67, 69, 71, 72, 74 }, 1.6);
    check (bright.measured() && warm.measured(), "prints of five and six notes are measured");
    check (bright.hfRatioDb > warm.hfRatioDb + 6.0, "the bright print has more high band (%.1f against %.1f dB)", bright.hfRatioDb, warm.hfRatioDb);
    const auto y = e24Tone (fs, 72.0, 0.8, 0.3, -20.0, 99);
    const int m = vm::tone::windowLength (fs, vmtest::noteToHz (72.0));
    std::vector<float> s2 ((size_t) m);
    vm::tone::measureWindow (y.data() + y.size() - (size_t) m, m, fs, vmtest::noteToHz (72.0), s2.data(), f);
    const float dBright = vm::tone::distance (f, bright), dWarm = vm::tone::distance (f, warm);
    check (dBright < 0.5f && dWarm > 3.0f * dBright + 1.0f, "a bright tone is near the bright print (%.2f) and far from the warm one (%.2f)", dBright, dWarm);
    vm::tone::Accumulator few;
    few.add (f);
    check (! few.print().measured(), "one window is no print");
}

//==============================================================================
// decayT40Ms on level curves: the slope, extrapolated when the take ends early, nothing without a decay.
void tone24Decay()
{
    const auto curve = [] (double fallDbPerSec, double ringSec, double newStrokeAfterDb)
    {
        std::pair<std::vector<double>, std::vector<float>> c;
        for (double t = 0.0; t < 1.0 + ringSec; t += 0.005)
        {
            double db = t < 1.0 ? -20.0 : -20.0 - fallDbPerSec * (t - 1.0);
            if (newStrokeAfterDb > 0.0 && db < -26.0 - newStrokeAfterDb)
                db = -30.0;   // a knock, or a soft new stroke
            c.first.push_back (t);
            c.second.push_back ((float) std::max (db, -78.0) + (float) (0.2 * std::sin (t * 37.0)));
        }
        return c;
    };
    bool ext = false;
    {
        const auto c = curve (20.0, 3.0, 0.0);
        const float ms = cal::detail::decayT40Ms (c.first, c.second, 0, c.first.size() - 1, -20.0f, -74.0f, ext);
        check (std::abs (ms - 2000.0f) < 40.0f && ! ext, "a full decay of 20 dB/s: %.0f ms (2000), measured to the end (%d)", ms, (int) ext);
    }
    {
        const auto c = curve (20.0, 0.9, 0.0);   // the take ends 18 dB down
        const float ms = cal::detail::decayT40Ms (c.first, c.second, 0, c.first.size() - 1, -20.0f, -74.0f, ext);
        check (std::abs (ms - 2000.0f) < 100.0f && ext, "a short decay: %.0f ms from the slope, extrapolated (%d)", ms, (int) ext);
    }
    {
        const auto c = curve (8.0, 4.0, 14.0);   // 14 dB of free decay, then the level rises again
        const float ms = cal::detail::decayT40Ms (c.first, c.second, 0, c.first.size() - 1, -20.0f, -74.0f, ext);
        check (std::abs (ms - 5000.0f) < 300.0f && ext, "a decay cut by a new rise: %.0f ms (5000)", ms);
    }
    {
        const auto c = curve (0.0, 2.0, 0.0);
        check (cal::detail::decayT40Ms (c.first, c.second, 0, c.first.size() - 1, -20.0f, -74.0f, ext) < 0.0f, "no decay, no time");
        const std::vector<double> t;
        const std::vector<float> l;
        check (cal::detail::decayT40Ms (t, l, 0, 0, -20.0f, -74.0f, ext) < 0.0f, "no frames, no time");
    }
}

//==============================================================================
// The calibration: open strings (pitch, decay) and the fingerprints of the 1st and 3rd position
// from a synthetic session; an old session without the 3rd-position takes still analyses.

inline cal::Take e24RenderTake (const cal::TakeId& id, const cal::Instrument& in, const CalOptions& o, unsigned seed,
                                const double decayDbPerSec[])
{
    if (id.step != cal::Step::openLong && id.step != cal::Step::thirdPosition)
        return calRenderTake (id, in, o, seed);
    cal::Take take;
    take.id = id;
    take.sampleRate = o.fs;
    const int s = id.string;
    const double open = in.open[s] + o.detuneCents[s] / 100.0;
    std::vector<Segment> segs;
    Timbre timbre;
    if (id.step == cal::Step::openLong)
    {
        // four seconds of bow, then the string rings freely to the end of the take (no rest after it)
        segs.push_back (rest (0.3));
        segs.push_back (tone (open, 3.0, o.levelDb, 0.03));
        Segment ring = tone (open, 2.5, o.levelDb, 0.0);
        ring.decayDbPerSec = decayDbPerSec[s];
        segs.push_back (ring);
    }
    else
    {
        // the 3rd position: o+5 .. o+12 up and down, detache, a darker timbre than the 1st position
        timbre.rolloff = 1.6;
        segs.push_back (rest (0.3));
        for (int d : { 5, 7, 9, 10, 12, 10, 9, 7, 5 })
        {
            segs.push_back (tone (open + d, 0.32, o.levelDb - 3.0, 0.015));
            segs.push_back (rest (0.04));
        }
        segs.push_back (rest (0.3));
    }
    Synth synth (o.fs, seed);
    take.audio = synth.render (segs, timbre, o.noiseDb).samples;
    return take;
}

void tone24Calibration()
{
    const auto in = cal::Instrument::fromLowestNote (55);   // G D A E
    CalOptions o;
    o.detuneCents[0] = 8.0;
    o.detuneCents[1] = -6.0;
    o.detuneCents[2] = 3.0;
    o.detuneCents[3] = -11.0;
    o.steps = { cal::Step::silence, cal::Step::openLong, cal::Step::runDetache, cal::Step::eHigh, cal::Step::thirdPosition };
    const double decay[cal::kMaxStrings] = { 10.0, 15.0, 25.0, 30.0 };   // dB/s: 4000, 2667, 1600, 1333 ms

    cal::Inputs inputs = calSession (in, o);
    for (size_t i = 0; i < inputs.takes.size(); ++i)
        if (! inputs.takes[i].skipped)
            inputs.takes[i] = e24RenderTake (inputs.takes[i].id, in, o, o.seed * 1000u + (unsigned) i * 17u + 3u, decay);
    const auto r = calRun (inputs);
    check (r.ok, "the analysis runs (%s)", r.error.c_str());
    if (! r.ok || (int) r.strings.size() < in.strings)
        return;

    for (int s = 0; s < in.strings; ++s)
    {
        const auto& sr = r.strings[(size_t) s];
        const double hz = vmtest::noteToHz (in.open[s] + o.detuneCents[s] / 100.0);
        const double cents = sr.openHz > 0.0f ? 1200.0 * std::log2 (sr.openHz / hz) : 999.0;
        check (std::abs (cents) < 2.0, "string %d: open %.3f Hz, played %.3f Hz (%.1f cents)", s, sr.openHz, hz, cents);
        const double t40 = 40.0 / decay[s] * 1000.0;
        check (std::abs (sr.decayMs / t40 - 1.0) < 0.15, "string %d: decay %.0f ms, rang %.0f ms", s, sr.decayMs, t40);
        check (sr.decayExtrapolated == (decay[s] * 2.5 < 42.0), "string %d: the decay of %.0f dB is %s", s, decay[s] * 2.5,
               sr.decayExtrapolated ? "extrapolated" : "measured");

        const auto& p1 = sr.tone[0];
        const auto& p3 = sr.tone[1];
        check (p1.measured() && p1.f0Hz >= vmtest::noteToHz (in.open[s] - 0.5) && p1.f0Hz <= vmtest::noteToHz (in.open[s] + 7.5),
               "string %d: a print of the 1st position (%.1f Hz)", s, p1.f0Hz);
        check (p3.measured() && p3.f0Hz >= vmtest::noteToHz (in.open[s] + 3.5) && p3.f0Hz <= vmtest::noteToHz (in.open[s] + 13.5),
               "string %d: a print of the 3rd position (%.1f Hz)", s, p3.f0Hz);
        check (p1.centroidHz > p1.f0Hz && p1.centroidHz < 8.0f * p1.f0Hz && std::isfinite (p1.hfRatioDb), "string %d: a plausible centroid", s);
        if (s < in.strings - 1 && p1.measured() && p3.measured())
        {
            // the take of the 3rd position was played darker (rolloff 1.6 against 1.0)
            double m1 = 0.0, m3 = 0.0;
            for (int k = 0; k < vm::tone::kHarmonics - 1; ++k)
            {
                m1 += p1.harmonicDb[k] / (vm::tone::kHarmonics - 1);
                m3 += p3.harmonicDb[k] / (vm::tone::kHarmonics - 1);
            }
            check (m3 < m1 - 2.0, "string %d: the darker 3rd position shows (overtones %.1f against %.1f dB)", s, m3, m1);
        }
        const int at = cal::kMaxStrings - in.strings + s;   // kept per absolute string
        check (r.detectionAfter.stringCal[at].openHz == sr.openHz && r.detectionAfter.stringCal[at].decayMs == sr.decayMs
                   && vm::tone::samePrint (r.detectionAfter.stringTone[at][0], p1) && vm::tone::samePrint (r.detectionAfter.stringTone[at][1], p3),
               "string %d: the values go into the Geigen-Preset", s);
        if (gVerbose)
            info ("string %d: %.3f Hz, %.0f ms%s; 1st %.0f Hz c %.0f hf %.1f; 3rd %.0f Hz c %.0f hf %.1f", s, sr.openHz, sr.decayMs,
                  sr.decayExtrapolated ? " (x)" : "", p1.f0Hz, p1.centroidHz, p1.hfRatioDb, p3.f0Hz, p3.centroidHz, p3.hfRatioDb);
    }
    check (calHasFinding (r, "string-data", cal::Verdict::ok), "a finding reports the string data");

    // a session of 2.3: no takes of the 3rd position, one string only
    CalOptions old = o;
    old.steps = { cal::Step::silence, cal::Step::openLong };
    old.strings = { 1 };
    cal::Inputs oldInputs = calSession (in, old);
    for (size_t i = 0; i < oldInputs.takes.size(); ++i)
        if (! oldInputs.takes[i].skipped)
            oldInputs.takes[i] = e24RenderTake (oldInputs.takes[i].id, in, old, 7u + (unsigned) i, decay);
    const auto ro = calRun (oldInputs);
    check (ro.ok && ro.strings.size() >= 2 && ro.strings[1].openHz > 0.0f && ! ro.strings[1].tone[1].measured()
               && ro.strings[0].openHz == 0.0f && ro.detectionAfter.stringCal[cal::kMaxStrings - 4].openHz == 0.0f,
           "an old session analyses: the open string it has, no prints");
}

//==============================================================================
// The estimator: string and position from the fingerprints, from the pitch alone without them.

struct E24Estimate
{
    int open = -1, position = 0;
    bool spectral = false;
    float index = 0.0f, indexMin = 1.0f, indexMax = 0.0f;
};

inline E24Estimate e24Estimate (vm::StringToneEstimator& est, const vm::Settings& s, const std::vector<float>& x, int note,
                                unsigned attack, double fs)
{
    E24Estimate e;
    const int hop = 64;
    for (size_t i = 0; i + (size_t) hop <= x.size(); i += (size_t) hop)
    {
        for (int k = 0; k < hop; ++k)
            est.push (x[i + (size_t) k]);
        est.hop (s, true, note, (float) note, attack, hop / fs);
        if ((double) i / fs > 0.25)
        {
            e.indexMin = std::min (e.indexMin, est.index());
            e.indexMax = std::max (e.indexMax, est.index());
        }
    }
    e.open = est.openNote();
    e.position = est.position();
    e.spectral = est.usesPrints();
    e.index = est.index();
    // the note ends
    for (int k = 0; k < 40; ++k)
        est.hop (s, false, -1, 0.0f, attack, hop / fs);
    return e;
}

void tone24Estimator()
{
    const double fs = 48000.0;
    vm::Settings s;   // seven strings, B-flat 1 .. E5
    const int kA = 5, kD = 4;
    s.stringTone[kA][0] = e24Print (fs, { 69, 71, 72, 74, 76 }, 0.8);       // A string, 1st position: bright
    s.stringTone[kD][1] = e24Print (fs, { 67, 69, 71, 72, 74 }, 1.6);       // D string, 3rd position: warm
    s.stringTone[kD][0] = e24Print (fs, { 62, 64, 65, 67, 69 }, 1.2);
    s.stringTone[6][0] = e24Print (fs, { 76, 78, 79, 81, 83 }, 0.7);
    check (s.stringTone[kA][0].measured() && s.stringTone[kD][1].measured(), "the prints are measured");

    vm::StringToneEstimator est;
    est.prepare (fs);

    const auto bright = e24Tone (fs, 72.0, 0.8, 0.6, -20.0, 5), warm = e24Tone (fs, 72.0, 1.6, 0.6, -20.0, 6);
    est.reset();
    const auto b = e24Estimate (est, s, bright, 72, 1, fs);
    check (b.open == 69 && b.position == 1 && b.spectral, "a bright C5: A string, 1st position (open %d, position %d, prints %d)",
           b.open, b.position, (int) b.spectral);
    est.reset();
    const auto w = e24Estimate (est, s, warm, 72, 1, fs);
    check (w.open == 62 && w.position == 3 && w.spectral, "a warm C5: D string, 3rd position (open %d, position %d)", w.open, w.position);
    check (b.index > w.index + 0.15f, "the index of the A string (%.2f) above the D string's (%.2f)", b.index, w.index);
    check (b.index > 0.55f && b.index < 0.9f && w.index > 0.25f && w.index < 0.6f, "the indices near the strings' own (%.2f, %.2f)",
           b.index, w.index);
    check (b.indexMax - b.indexMin < 0.2f, "the index of a held note stays still (%.2f .. %.2f)", b.indexMin, b.indexMax);

    // a 4-string (G D A E) reads the same absolute strings (index 3 = G3 .. 6 = E5), not the 4 lowest indices
    vm::Settings four = s;
    four.lowestNote = 55;
    check (vm::stringsForLowestNote (four.lowestNote) == 4, "lowest note G3: 4 strings");
    est.reset();
    const auto b4 = e24Estimate (est, four, bright, 72, 1, fs);
    est.reset();
    const auto w4 = e24Estimate (est, four, warm, 72, 1, fs);
    check (b4.open == 69 && b4.position == 1 && b4.spectral && w4.open == 62 && w4.position == 3 && w4.spectral,
           "4 strings: a bright C5 on A 1st (open %d, position %d, prints %d), a warm one on D 3rd (open %d, position %d)",
           b4.open, b4.position, (int) b4.spectral, w4.open, w4.position);

    // the context: a run in the 3rd position on D, then a C5 of neutral tone stays on D
    est.reset();
    unsigned attack = 1;
    for (int n : { 67, 69, 71 })
        e24Estimate (est, s, e24Tone (fs, n, 1.6, 0.4, -20.0, (unsigned) n), n, ++attack, fs);
    const auto mid = e24Estimate (est, s, e24Tone (fs, 72.0, 1.2, 0.4, -20.0, 77), 72, ++attack, fs);
    check (mid.open == 62 && mid.position == 3, "after a run on the D string in the 3rd position, a neutral C5 stays there (open %d)", mid.open);

    // without prints: the pitch range alone (the highest string that reaches the note, 1st position)
    vm::Settings plain;
    est.reset();
    struct Case { int note, open, position; };
    float lastIndex = -1.0f;
    for (const Case c : { Case { 60, 55, 1 }, Case { 66, 62, 1 }, Case { 72, 69, 1 }, Case { 79, 76, 1 }, Case { 93, 76, 5 } })
    {
        const auto e = e24Estimate (est, plain, e24Tone (fs, c.note, 1.0, 0.4, -20.0, (unsigned) c.note), c.note, ++attack, fs);
        check (e.open == c.open && e.position == c.position && ! e.spectral, "without prints note %d: open %d, position %d (got %d, %d)",
               c.note, c.open, c.position, e.open, e.position);
        check (e.index > lastIndex - 1.0e-3f, "without prints the index rises with the string (%.2f)", e.index);
        lastIndex = e.index;
    }
    check (vm::tone::stringBase (76) == 1.0f && vm::tone::stringBase (55) < 0.2f && vm::tone::stringBase (34) == 0.0f, "the strings' own brightness");

    // the cost: every sample pushed, a hop every 64 samples, a note all the time
    const auto x = e24Tone (fs, 72.0, 1.0, 1.0, -20.0, 3);
    est.reset();
    const auto start = std::chrono::steady_clock::now();
    const int seconds = 10;
    for (int rep = 0; rep < seconds; ++rep)
        for (size_t i = 0; i + 64 <= x.size(); i += 64)
        {
            for (int k = 0; k < 64; ++k)
                est.push (x[i + (size_t) k]);
            est.hop (s, true, 72, 72.0f, 1, 64.0 / fs);
        }
    const double used = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    info ("the estimator: %.2f %% of real time", 100.0 * used / seconds);
    check (used / seconds < 0.03, "the estimator costs little (%.2f %% of real time)", 100.0 * used / seconds);
}

//==============================================================================
// The EQ: the bands for index 0 and 1, the response in force, no NaN, no jump while the index moves.
void piezoEq24Bands()
{
    using P = vm::PiezoEq;
    const auto t0 = P::target (0.0f, 0.65f, 2.0f), t1 = P::target (1.0f, 0.65f, 2.0f);
    check (t0.bellDb == 0.0f && t0.shelfDb == 0.0f && std::abs (t0.presenceDb - 2.0f) < 1e-6f && std::abs (t0.presenceHz - 1800.0f) < 1e-3f,
           "index 0: no cut, the presence peak +2 dB at 1.8 kHz");
    check (std::abs (t1.bellHz - 4200.0f) < 1e-3f && std::abs (t1.bellDb + 5.85f) < 1e-4f && std::abs (t1.shelfDb + 3.9f) < 1e-4f
               && t1.presenceDb == 0.0f,
           "index 1 at 65 %%: bell -5.85 dB at 4.2 kHz, shelf -3.9 dB, no presence");
    const auto full = P::target (1.0f, 1.0f, 6.0f), half = P::target (0.5f, 1.0f, 6.0f);
    check (std::abs (full.bellDb + 9.0f) < 1e-4f && std::abs (full.shelfDb + 6.0f) < 1e-4f, "at 100 %%: -9 dB and -6 dB");
    check (std::abs (half.bellHz - 3500.0f) < 1e-3f && half.shelfDb == 0.0f && half.presenceDb == 0.0f && half.bellDb < -4.0f,
           "index 0.5: the bell at 3.5 kHz, no shelf, no presence");
    const auto off = P::target (1.0f, 0.0f, 0.0f);
    check (off.bellDb == 0.0f && off.shelfDb == 0.0f && off.presenceDb == 0.0f, "piezoTame 0 and no presence: flat");

    const double fs = 48000.0;
    vm::Settings s;
    s.piezoTame = 0.65f;
    s.lowPresenceDb = 2.0f;
    for (float index : { 0.0f, 1.0f })
    {
        P eq;
        eq.prepare (fs);
        // a sine at the band, after the glide
        const double hz = index < 0.5f ? 1800.0 : 4200.0;
        const int n = (int) (0.3 * fs);
        std::vector<float> x ((size_t) n), y ((size_t) n);
        for (int i = 0; i < n; ++i)
            x[(size_t) i] = (float) (0.3 * std::sin (2.0 * vmtest::kPi * hz * i / fs));
        for (int i = 0; i < n; i += 128)
            eq.process (x.data() + i, y.data() + i, std::min (128, n - i), index, s);
        double ex = 0.0, ey = 0.0;
        for (int i = n / 2; i < n; ++i)
        {
            ex += (double) x[(size_t) i] * x[(size_t) i];
            ey += (double) y[(size_t) i] * y[(size_t) i];
        }
        const double gain = 10.0 * std::log10 (ey / ex);
        check (std::abs (gain - eq.responseDb (hz)) < 0.2, "index %.0f: %.0f Hz through the EQ %.2f dB, response %.2f dB", index, hz, gain,
               eq.responseDb (hz));
        // index 1: the bell's -5.85 dB and a little of the shelf
        check (index < 0.5f ? std::abs (gain - 2.0) < 0.3 : gain < -5.5 && gain > -8.0, "index %.0f: the band at %.0f Hz %.2f dB", index, hz, gain);
        check (std::abs (eq.responseDb (150.0)) < 0.3, "index %.0f: the low end untouched (%.2f dB)", index, eq.responseDb (150.0));
        if (index > 0.5f)
            check (eq.responseDb (12000.0) < -3.0 && eq.responseDb (12000.0) > -5.0, "index 1: the shelf above 6.5 kHz (%.2f dB at 12 kHz)",
                   eq.responseDb (12000.0));
        else
            check (std::abs (eq.responseDb (8000.0)) < 0.5, "index 0: the air untouched (%.2f dB at 8 kHz)", eq.responseDb (8000.0));
    }

    // off: the samples go through unchanged
    {
        vm::Settings flat;
        flat.piezoTame = 0.0f;
        flat.lowPresenceDb = 0.0f;
        P eq;
        eq.prepare (fs);
        const auto x = e24Tone (fs, 76.0, 0.8, 0.2);
        std::vector<float> y (x.size());
        eq.process (x.data(), y.data(), (int) x.size(), 1.0f, flat);
        check (y == x, "EQ off: the signal unchanged, sample for sample");
    }
}

void piezoEq24Moving()
{
    const double fs = 48000.0;
    vm::Settings s;
    s.piezoTame = 1.0f;
    s.lowPresenceDb = 6.0f;
    vm::PiezoEq eq;
    eq.prepare (fs);
    const int n = (int) (3.0 * fs);
    std::vector<float> x ((size_t) n), y ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs;
        x[(size_t) i] = (float) (0.2 * std::sin (2.0 * vmtest::kPi * 440.0 * t) + 0.2 * std::sin (2.0 * vmtest::kPi * 2300.0 * t)
                                 + 0.2 * std::sin (2.0 * vmtest::kPi * 3600.0 * t));
    }
    // the index jumps between 0 and 1 every 50 ms, then sweeps; blocks of odd lengths
    std::mt19937 rng (5);
    std::uniform_int_distribution<int> blockLen (1, 700);
    int pos = 0;
    while (pos < n)
    {
        const int len = std::min (blockLen (rng), n - pos);
        const double t = pos / fs;
        const float index = t < 1.5 ? ((int) (t / 0.05) % 2 == 0 ? 0.0f : 1.0f) : (float) (0.5 + 0.5 * std::sin (t * 9.0));
        eq.process (x.data() + pos, y.data() + pos, len, index, s);
        pos += len;
    }
    double dx = 0.0, dy = 0.0, peak = 0.0;
    bool finite = true;
    for (int i = 1; i < n; ++i)
    {
        finite = finite && std::isfinite (y[(size_t) i]);
        dx = std::max (dx, (double) std::abs (x[(size_t) i] - x[(size_t) i - 1]));
        dy = std::max (dy, (double) std::abs (y[(size_t) i] - y[(size_t) i - 1]));
        peak = std::max (peak, (double) std::abs (y[(size_t) i]));
    }
    check (finite, "no NaN or Inf while the index jumps");
    // +6 dB at most on any band: a step in the coefficients would show as a larger jump than this
    check (dy < 2.0 * dx, "the largest step between samples %.3f (input %.3f): no click", dy, dx);
    check (peak < 1.2, "the output stays bounded (%.2f)", peak);

    // a wild index and settings: still finite
    vm::Settings wild;
    wild.piezoTame = 7.0f;
    wild.lowPresenceDb = -3.0f;
    vm::PiezoEq eq2;
    eq2.prepare (44100.0);
    std::vector<float> z (512, 0.5f);
    eq2.process (z.data(), z.data(), 512, std::numeric_limits<float>::quiet_NaN(), wild);
    eq2.process (z.data(), z.data(), 512, 5.0f, wild);
    bool ok = true;
    for (float v : z)
        ok = ok && std::isfinite (v);
    check (ok, "NaN index and settings out of range: finite output");
}

//==============================================================================
// The engine: the EQ only on the audio output; the detection (MIDI) the same; the meter shows the string.
void piezoEq24Engine()
{
    const double fs = 48000.0;
    Synth synth (fs, 4);
    Timbre bright;
    bright.rolloff = 0.8;
    const Signal sig = synth.render ({ rest (0.2), tone (76, 0.6), tone (81, 0.6), tone (72, 0.6), tone (64, 0.6), tone (57, 0.6), rest (0.4) },
                                     bright, -80.0);
    struct Out
    {
        std::vector<std::pair<long long, std::vector<unsigned char>>> midi;
        std::vector<float> left;
        std::vector<int> opens;
    };
    const auto runWith = [&] (float tame, float presence)
    {
        vm::Settings s = baseSettings();
        s.audioHarmony = true;
        s.piezoTame = tame;
        s.lowPresenceDb = presence;
        vm::Engine engine;
        engine.prepare (fs);
        vm::MidiEventList ev;
        ev.reserve ((size_t) engine.maxEventsFor (64));
        Out o;
        std::vector<float> l (64), r (64);
        for (size_t pos = 0; pos + 64 <= sig.samples.size(); pos += 64)
        {
            ev.clear();
            engine.process (sig.samples.data() + pos, 64, s, ev, l.data(), r.data());
            for (const auto& e : ev)
                o.midi.push_back ({ (long long) pos + e.sampleOffset, std::vector<unsigned char> (e.bytes, e.bytes + e.size) });
            o.left.insert (o.left.end(), l.begin(), l.end());
            const auto& m = engine.meter();
            if (m.active)
                o.opens.push_back (m.toneOpen * 10 + m.tonePosition);
        }
        return o;
    };
    const Out on = runWith (1.0f, 6.0f), off = runWith (0.0f, 0.0f);
    check (on.midi == off.midi && ! on.midi.empty(), "the EQ leaves the MIDI alone (%d events)", (int) on.midi.size());
    double diff = 0.0, all = 0.0;
    bool finite = true;
    for (size_t i = 0; i < on.left.size() && i < off.left.size(); ++i)
    {
        finite = finite && std::isfinite (on.left[i]);
        diff += (double) (on.left[i] - off.left[i]) * (on.left[i] - off.left[i]);
        all += (double) off.left[i] * off.left[i];
    }
    check (finite && all > 0.0 && diff > 1.0e-4 * all, "the EQ changes the audio output (%.1f dB under it)", 10.0 * std::log10 (diff / std::max (all, 1e-30)));
    int e5 = 0, known = 0;
    for (int v : on.opens)
    {
        known += v / 10 > 0 ? 1 : 0;
        e5 += v == 761 ? 1 : 0;
    }
    check (known > (int) on.opens.size() * 8 / 10 && e5 > 20, "the meter shows string and position (%d of %d hops, E string 1st position %d)",
           known, (int) on.opens.size(), e5);
}

//==============================================================================
// Settings text and Geigen-Preset: the new values, old files without them.
void stringData24Files()
{
    namespace sf = vm::settingsfile;
    vm::Settings e;
    e.stringCal[0] = { 58.27f, 3714.0f };
    e.stringCal[6] = { 658.1f, 1943.5f };
    e.stringTone[2][1].f0Hz = 160.0f;
    e.stringTone[2][1].centroidHz = 640.5f;
    e.stringTone[2][1].hfRatioDb = -21.25f;
    for (int k = 0; k < vm::tone::kHarmonics - 1; ++k)
        e.stringTone[2][1].harmonicDb[k] = -3.0f * (float) (k + 1);
    e.piezoTame = 0.4f;
    e.lowPresenceDb = 3.5f;

    vm::Settings back;
    check (sf::fromText (sf::toText (e), back), "the text reads back");
    check (back.stringCal[0].openHz == 58.27f && back.stringCal[6].decayMs == 1943.5f && back.stringCal[3].openHz == 0.0f,
           "the open strings come back");
    check (vm::tone::samePrint (back.stringTone[2][1], e.stringTone[2][1]) && ! back.stringTone[2][0].measured(), "the prints come back");
    check (back.piezoTame == 0.4f && back.lowPresenceDb == 3.5f, "the EQ settings come back");

    // a file of 2.3: none of the new keys
    vm::Settings old;
    old.stringCal[1].openHz = 99.0f;   // what was there before must not matter for the defaults below
    std::string text23;
    {
        std::istringstream lines (sf::toText (vm::Settings()));
        std::string line;
        while (std::getline (lines, line))
            if (line.rfind ("stringCal=", 0) != 0 && line.rfind ("stringTone=", 0) != 0 && line.rfind ("piezoTame=", 0) != 0
                && line.rfind ("lowPresenceDb=", 0) != 0)
                text23 += line + "\n";
    }
    vm::Settings from23;
    check (sf::fromText (text23, from23), "a file of 2.3 reads");
    check (from23.piezoTame == 0.65f && from23.lowPresenceDb == 2.0f, "a file of 2.3: Piezo Harshness Tame 65 %%, Low-String Presence +2 dB");
    bool none = true;
    for (int i = 0; i < vm::kMaxStrings; ++i)
        none = none && from23.stringCal[i].openHz == 0.0f && from23.stringCal[i].decayMs == 0.0f && ! from23.stringTone[i][0].measured()
            && ! from23.stringTone[i][1].measured();
    check (none, "a file of 2.3: no string data (not measured)");

    // garbage
    vm::Settings g;
    check (! sf::stringCalFromText ("abc 1:2:3", g) && g.stringCal[0].openHz == 0.0f, "a broken stringCal line is no data");
    check (sf::stringCalFromText ("5000:10 440:5", g) && g.stringCal[0].openHz == 0.0f && g.stringCal[1].openHz == 440.0f && g.stringCal[1].decayMs == 0.0f,
           "implausible values are not measured");
    check (! sf::stringToneFromText ("9/0:1,2,3 1/7:1,2,3,4,5,6,7,8,9,10 1/0:nan,1,2,3,4,5,6,7,8,9", g) && ! g.stringTone[1][0].measured(),
           "broken prints are dropped");

    // the field rows: the preset's sound, not the profile
    const auto* tame = sf::find ("piezoTame");
    const auto* presence = sf::find ("lowPresenceDb");
    check (tame != nullptr && presence != nullptr && tame->scope != sf::Field::Scope::profile && presence->scope != sf::Field::Scope::profile
               && tame->high == 1.0 && presence->high == 6.0,
           "the EQ rows belong to the Sound-Preset");

    // a preset load keeps the instrument's string data
    vm::Settings loaded;
    loaded.piezoTame = 0.1f;
    vm::keepOnPresetLoad (loaded, e);
    check (loaded.stringCal[0].openHz == 58.27f && vm::tone::samePrint (loaded.stringTone[2][1], e.stringTone[2][1]) && loaded.piezoTame == 0.1f,
           "a Sound-Preset keeps the instrument's string data and brings its own EQ");

    // the Geigen-Preset carries them
    const auto values = vm::ProfileValues::of (e, 0.06f);
    vm::Settings applied;
    values.applyTo (applied);
    check (applied.stringCal[6].openHz == 658.1f && vm::tone::samePrint (applied.stringTone[2][1], e.stringTone[2][1]),
           "the Geigen-Preset carries the string data");
    auto other = values;
    other.stringTone[2][1].hfRatioDb += 1.0f;
    check (! vm::sameProfileValues (values, other) && vm::sameProfileValues (values, values), "a changed print is a changed profile");
    auto broken = values;
    broken.stringCal[2] = { 9999.0f, 5.0f };
    broken.stringTone[3][0].f0Hz = std::numeric_limits<float>::quiet_NaN();
    broken.stringTone[4][0].f0Hz = 300.0f;
    broken.stringTone[4][0].centroidHz = std::numeric_limits<float>::infinity();
    const auto c = broken.clamped();
    check (c.stringCal[2].openHz == 0.0f && c.stringCal[2].decayMs == 0.0f && ! c.stringTone[3][0].measured() && ! c.stringTone[4][0].measured()
               && c.stringCal[0].openHz == 58.27f,
           "implausible string data is dropped by clamped()");
    check (! vm::ProfileValues().stringTone[0][0].measured() && vm::ProfileValues().stringCal[0].openHz == 0.0f, "a new profile: not measured");
}

// review 2.4: the string data is stored per absolute string (index 0 = B-flat 1 .. 6 = E5), so a 5-string whose
// C string was skipped in the calibration (it then runs as a 4-string) still finds each value at its own string
void stringData24Absolute()
{
    const auto in = cal::Instrument::fromLowestNote (48);
    CalOptions o;
    o.detuneCents[0] = 0.0; o.detuneCents[1] = -20.0; o.detuneCents[2] = 5.0; o.detuneCents[3] = 0.0; o.detuneCents[4] = 0.0;
    o.steps = { cal::Step::silence, cal::Step::openLong, cal::Step::runDetache, cal::Step::eHigh, cal::Step::thirdPosition };
    o.strings = { 1, 2, 3, 4 };
    const double decay[cal::kMaxStrings] = { 10.0, 15.0, 25.0, 30.0, 30.0 };
    vm::Settings before;
    before.lowestNote = 48;
    cal::Inputs inputs = calSession (in, o, before);
    for (size_t i = 0; i < inputs.takes.size(); ++i)
        if (! inputs.takes[i].skipped)
            inputs.takes[i] = e24RenderTake (inputs.takes[i].id, in, o, o.seed * 1000u + (unsigned) i * 17u + 3u, decay);
    const auto r = calRun (inputs);
    check (r.ok, "runs");
    const auto live = cal::Instrument::fromLowestNote (r.detectionAfter.lowestNote);
    check (live.strings == 4, "the skipped C string makes it a 4-string (%d)", live.strings);
    for (int i = 0; i < live.strings; ++i)
    {
        const int at = cal::kMaxStrings - live.strings + i;
        const auto& c = r.detectionAfter.stringCal[at];
        const double nominal = vmtest::noteToHz (live.open[i]);
        check (c.openHz > 0.0f && std::abs (1200.0 * std::log2 (c.openHz / nominal)) < 100.0,
               "string %d (%d) reads %.2f Hz", i, live.open[i], c.openHz);
        const auto& p = r.detectionAfter.stringTone[at][0];
        check (! p.measured() || std::abs (12.0 * std::log2 (p.f0Hz / nominal)) < 8.0, "print of string %d near its range (%.1f Hz)", i, p.f0Hz);
    }
    check (r.detectionAfter.stringCal[cal::kMaxStrings - 5].openHz == 0.0f, "the skipped C string has no value");
}

// review 2.4: switching double-string mode cross-fades the outgoing processor; it goes on getting the EQ'd input,
// so the fade has no step in it with the piezo EQ on
void piezoEq24ModeFade()
{
    const double fs = 48000.0;
    Synth synth (fs, 4);
    Timbre bright;
    bright.rolloff = 0.7;
    const Signal sig = synth.render ({ rest (0.2), tone (81, 1.6), rest (0.2) }, bright, -80.0);
    const size_t toggleAt = (size_t) (0.9 * fs) / 64 * 64;
    for (int dir = 0; dir < 2; ++dir)
        for (int pass = 0; pass < 3; ++pass)
        {
            const float tame = pass == 0 ? 0.0f : (pass == 1 ? 0.65f : 1.0f);
            const float pres = pass == 0 ? 0.0f : (pass == 1 ? 2.0f : 6.0f);
            vm::Settings s = baseSettings();
            s.audioHarmony = true;
            s.piezoTame = tame;
            s.lowPresenceDb = pres;
            vm::Engine engine;
            engine.prepare (fs);
            vm::MidiEventList ev;
            ev.reserve ((size_t) engine.maxEventsFor (64));
            std::vector<float> out, l (64), r (64);
            for (size_t pos = 0; pos + 64 <= sig.samples.size(); pos += 64)
            {
                ev.clear();
                s.doubleString = dir == 0 ? pos >= toggleAt : pos < toggleAt;
                engine.process (sig.samples.data() + pos, 64, s, ev, l.data(), r.data());
                out.insert (out.end(), l.begin(), l.end());
            }
            double before = 0.0, at = 0.0;
            for (size_t i = toggleAt - (size_t) (0.05 * fs); i < toggleAt - 1; ++i)
                before = std::max (before, (double) std::abs (out[i + 1] - out[i]));
            for (size_t i = toggleAt - 1; i < toggleAt + 4; ++i)
                at = std::max (at, (double) std::abs (out[i + 1] - out[i]));
            info ("%s, tame %.2f presence %.1f: largest step before %.4f, at the switch %.4f", dir == 0 ? "on" : "off", tame, pres, before, at);
            check (before > 0.0 && at <= 1.3 * before, "no step at the switch (%s, tame %.2f): %.4f against %.4f",
                   dir == 0 ? "on" : "off", tame, at, before);
        }
}

} // namespace
