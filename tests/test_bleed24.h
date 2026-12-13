// ViolinMIDI - tests for the 2.4 open-string suppression (core/BleedGuard.h: calibrated open
// strings, strength, decay window, re-trigger sensitivity, sum frequency, diagnosis values).
//
// Included by test_main.cpp inside its anonymous namespace (after test_bleed23.h).
#pragma once

//==============================================================================
/** bleed23Run with the 2.4 options of `tweak` applied to the settings. */
template <typename Tweak>
inline Bleed23Outcome bleed24Run (const Bleed23Scene& sc, int lowestNote, Tweak&& tweak)
{
    vm::Settings s = baseSettings();
    s.lowestNote = lowestNote;
    s.bleedSuppression = true;
    tweak (s);
    const vmtest::Signal x = bleed23Render (sc);

    Bleed23Outcome o;
    vm::Engine engine;
    engine.prepare (sc.sampleRate);
    vm::MidiEventList events;
    events.reserve ((size_t) engine.maxEventsFor (64));
    o.run.sampleRate = sc.sampleRate;
    for (size_t pos = 0; pos < x.samples.size(); pos += 64)
    {
        const int n = (int) std::min<size_t> (64, x.samples.size() - pos);
        events.clear();
        engine.process (x.samples.data() + pos, n, s, events);
        for (const auto& e : events)
            o.run.events.push_back ({ (long long) pos + e.sampleOffset, e });
    }
    events.clear();
    engine.shutdown (events);
    for (const auto& e : events)
        o.run.events.push_back ({ (long long) x.samples.size(), e });
    vmtest::decode (o.run);
    o.replaced = engine.bleedGuard().replacedHops();
    o.masked = engine.bleedGuard().maskedHops();
    o.decay = engine.bleedGuard().decayHops();

    const double start = sc.bowSec;
    const double until = sc.rebowSec > 0.0 ? sc.rebowSec : 1.0e9;
    for (const Note& n : o.run.notes)
    {
        if (n.on >= start - 0.005 && n.on < until && n.note == (int) sc.next && o.latencyMs < 0.0)
            o.latencyMs = (n.on - start) * 1000.0;
        if (n.on >= start + 0.005 && n.on < until && n.note != (int) sc.next)
            ++o.wrongNotes;
        if (n.note == (int) sc.open)
        {
            const double off = n.off < 0.0 ? 1.0e9 : n.off;
            const double from = std::max (n.on, start), to = std::min (off, until);
            if (to > from)
                o.openAfterMs += (to - from) * 1000.0;
        }
        if (sc.rebowSec > 0.0 && n.note == (int) sc.open && n.on >= sc.rebowSec - 0.005 && o.rebowLatencyMs < 0.0)
            o.rebowLatencyMs = (n.on - sc.rebowSec) * 1000.0;
    }
    return o;
}

inline double bleed24Hz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

//==============================================================================
// The defaults (strength 75 %, window 900 ms, re-trigger Medium, no calibration) behave as 2.3;
// with the open strings calibrated at their nominal pitch the same; strength 0 masks nothing.
void bleed24Defaults()
{
    for (unsigned seed = 1; seed <= 3; ++seed)
    {
        Bleed23Scene sc;
        sc.seed = seed;
        const auto base = bleed23Run (sc, true, 55);
        const auto cal = bleed24Run (sc, 55, [] (vm::Settings& s) {
            const double open[4] = { 55.0, 62.0, 69.0, 76.0 };
            for (int i = 0; i < 4; ++i)
                s.stringCal[3 + i] = { (float) bleed24Hz (open[i]), 2000.0f };
        });
        const auto none = bleed24Run (sc, 55, [] (vm::Settings& s) { s.bleedStrength = 0.0f; });
        const auto off = bleed23Run (sc, false, 55);
        if (gVerbose)
            info ("seed %u: default masked %lld replaced %lld open after %.0f ms | calibrated %lld %lld %.0f ms | strength 0: %lld %lld %.0f ms",
                  seed, base.masked, base.replaced, base.openAfterMs, cal.masked, cal.replaced, cal.openAfterMs,
                  none.masked, none.replaced, none.openAfterMs);
        check (base.openAfterMs <= 40.0, "seed %u: the defaults leave the ringing A within 40 ms (%.0f)", seed, base.openAfterMs);
        check (cal.openAfterMs <= 40.0 && cal.latencyMs >= 0.0, "seed %u: calibrated strings: the same (%.0f ms)", seed, cal.openAfterMs);
        check (none.masked == 0 && none.replaced == 0, "seed %u: strength 0 masks nothing (%lld, %lld)", seed, none.masked, none.replaced);
        check (none.run.notes.size() == off.run.notes.size(), "seed %u: strength 0 plays as the switch off (%d, %d notes)",
               seed, (int) none.run.notes.size(), (int) off.run.notes.size());
    }
}

// A calibrated open string arms only within +-15 cents of its measured pitch: the A string tuned
// 25 cents sharp and calibrated there is masked; calibrated at the nominal pitch it is not armed.
void bleed24CalibratedTolerance()
{
    for (unsigned seed = 1; seed <= 2; ++seed)
    {
        Bleed23Scene sc;
        sc.open = 69.25;   // the A string 25 cents sharp
        sc.seed = seed;
        const auto tuned = bleed24Run (sc, 55, [] (vm::Settings& s) {
            const double open[4] = { 55.0, 62.0, 69.25, 76.0 };
            for (int i = 0; i < 4; ++i)
                s.stringCal[3 + i] = { (float) bleed24Hz (open[i]), 0.0f };
        });
        const auto nominal = bleed24Run (sc, 55, [] (vm::Settings& s) {
            const double open[4] = { 55.0, 62.0, 69.0, 76.0 };
            for (int i = 0; i < 4; ++i)
                s.stringCal[3 + i] = { (float) bleed24Hz (open[i]), 0.0f };
        });
        if (gVerbose)
            info ("seed %u: calibrated where it is: masked %lld, open after %.0f ms | calibrated 25 cents off: masked %lld",
                  seed, tuned.masked, tuned.openAfterMs, nominal.masked);
        check (tuned.masked > 0, "seed %u: the string calibrated where it is tuned is armed and masked", seed);
        check (nominal.masked == 0, "seed %u: 25 cents off its calibrated pitch: not an open string (%lld)", seed, nominal.masked);
    }
}

// The decay window ends the suppression after the tracker left the open string: 100 ms masks less
// than 2500 ms, and a string calibrated with a longer ring time gets a longer window.
void bleed24DecayWindow()
{
    Bleed23Scene sc;
    sc.ringDb = -21.0;
    sc.ringDecayDbPerSec = 4.0;   // rings long
    sc.nextSec = 1.6;
    sc.nextDb = -24.0;
    const auto shortWindow = bleed24Run (sc, 55, [] (vm::Settings& s) { s.bleedWindowMs = 100.0f; });
    const auto longWindow = bleed24Run (sc, 55, [] (vm::Settings& s) { s.bleedWindowMs = 2500.0f; });
    const auto scaled = bleed24Run (sc, 55, [] (vm::Settings& s) {
        s.bleedWindowMs = 100.0f;
        const float decay[4] = { 1000.0f, 1000.0f, 4000.0f, 1000.0f };   // the A string rings longest: x2 (capped)
        const double open[4] = { 55.0, 62.0, 69.0, 76.0 };
        for (int i = 0; i < 4; ++i)
            s.stringCal[3 + i] = { (float) bleed24Hz (open[i]), decay[i] };
    });
    if (gVerbose)
        info ("2.4 hops (masked hops): window 100 ms %lld (%lld), 2500 ms %lld (%lld), 100 ms on a long-ringing string %lld (%lld)",
              shortWindow.decay, shortWindow.masked, longWindow.decay, longWindow.masked, scaled.decay, scaled.masked);
    // The window bounds the 2.4 part and counts from the moment the tracker leaves the open string
    // (within 40 ms of the onset). The 2.3 masking goes on until the string has died away.
    const long long hops100 = (long long) std::ceil (0.100 * sc.sampleRate / 64.0);
    const long long lead = (long long) std::ceil (0.040 * sc.sampleRate / 64.0);
    check (shortWindow.decay > 0 && shortWindow.decay <= hops100 + lead,
           "window 100 ms: the open string a known interferer for at most about 100 ms (%lld hops)", shortWindow.decay);
    check (longWindow.decay > 3 * shortWindow.decay, "window 2500 ms: much longer (%lld vs %lld)",
           longWindow.decay, shortWindow.decay);
    check (scaled.decay > shortWindow.decay + hops100 / 2 && scaled.decay <= 2 * hops100 + lead,
           "a string with a long calibrated ring time gets a longer window, at most twice (%lld)", scaled.decay);
    check (shortWindow.masked >= longWindow.masked - lead && shortWindow.masked > shortWindow.decay,
           "the 2.3 masking does not end with a short window (%lld vs %lld masked hops)", shortWindow.masked, longWindow.masked);
    check (shortWindow.wrongNotes == 0 && longWindow.wrongNotes == 0 && scaled.wrongNotes == 0,
           "no wrong notes with any window (%d, %d, %d)", shortWindow.wrongNotes, longWindow.wrongNotes, scaled.wrongNotes);
}

// A note held long after a slowly decaying open string stays where it is with every window,
// as in 2.3.1 (the window must not end the 2.3 masking while the string still rings).
void bleed24LongRing()
{
    for (unsigned seed = 1; seed <= 3; ++seed)
        for (double ringDb : { -23.0, -20.0 })
            for (double decay : { 3.0, 6.0 })
            {
                Bleed23Scene sc;
                sc.nextSec = 2.5;
                sc.ringDecayDbPerSec = decay;
                sc.ringDb = ringDb;
                sc.seed = seed;
                const auto old = bleed23Run (sc, true);
                for (float windowMs : { 100.0f, 900.0f, 2500.0f })
                {
                    const auto o = bleed24Run (sc, 55, [windowMs] (vm::Settings& s) {
                        s.bleedWindowMs = windowMs;
                        const double open[4] = { 55.0, 62.0, 69.0, 76.0 };
                        const float ms[4] = { 1500.0f, 3600.0f, 2000.0f, 1900.0f };   // the violinist's ring times
                        for (int i = 0; i < 4; ++i)
                            s.stringCal[3 + i] = { (float) bleed24Hz (open[i]), ms[i] };
                    });
                    checkProtocol (o.run, "long ring");
                    if (gVerbose)
                        info ("seed %u ring %.0f dB %.0f dB/s window %.0f ms: wrong %d (2.3: %d), latency %.1f ms",
                              seed, ringDb, decay, (double) windowMs, o.wrongNotes, old.wrongNotes, o.latencyMs);
                    check (o.latencyMs >= 0.0 && o.wrongNotes <= old.wrongNotes,
                           "seed %u ring %.0f dB %.0f dB/s window %.0f ms: the held note stays (wrong notes %d, 2.3: %d)",
                           seed, ringDb, decay, (double) windowMs, o.wrongNotes, old.wrongNotes);
                }
                if (ringDb == -20.0 && decay == 3.0)
                {
                    const auto def = bleed24Run (sc, 55, [] (vm::Settings&) {});
                    check (def.wrongNotes == 0, "seed %u: defaults, -20 dB at 3 dB/s: no octave drop (%d)", seed, def.wrongNotes);
                }
            }
}

// Re-trigger sensitivity: the open string bowed again is played in every setting; High is never later than Medium.
void bleed24Retrigger()
{
    for (unsigned seed = 1; seed <= 3; ++seed)
    {
        Bleed23Scene sc;
        sc.nextSec = 0.4;
        sc.rebowSec = sc.bowSec + 0.4;
        sc.seed = seed;
        double latency[3] = {};
        for (int r = 0; r < 3; ++r)
        {
            const auto o = bleed24Run (sc, 55, [r] (vm::Settings& s) { s.bleedRetrigger = r; });
            latency[r] = o.rebowLatencyMs;
            checkProtocol (o.run, "re-trigger");
            check (o.rebowLatencyMs >= 0.0, "seed %u, re-trigger %d: the open string bowed again is played", seed, r);
        }
        if (gVerbose)
            info ("seed %u: re-stroke found after Low %.1f, Medium %.1f, High %.1f ms", seed, latency[0], latency[1], latency[2]);
        check (latency[2] <= latency[1] + 1.0, "seed %u: High is not later than Medium (%.1f, %.1f)", seed, latency[2], latency[1]);
    }
}

//==============================================================================
/** BleedGuard alone: open A bowed for 0.4 s (the tracker on it), then ringing (12 dB/s) while
    `extra` is added from 0.4 s on. Returns what decide() made of a main estimate that stays on A. */
struct Bleed24Sum
{
    int   hops = 0, confirmed = 0, sumReplaced = 0, decayHops = 0, sumWithoutOpen = 0, masked = 0, replaced = 0;
    float lastTarget = 0.0f, lastSum = 0.0f, lastOpen = 0.0f;
    float replacedNote = 0.0f;   ///< the note of the last replacement
};

template <typename Extra>
inline Bleed24Sum bleed24SumRun (Extra&& extra, bool withNoise)
{
    const double fs = 44100.0;
    const int hop = 64;
    vm::Settings s = baseSettings();
    s.lowestNote = 55;
    s.bleedSuppression = true;

    vm::PitchDetector main;
    main.prepare (fs, 40.0f, 4200.0f, hop);
    main.setRange ((float) bleed24Hz (54.0), (float) bleed24Hz (101.0));
    main.setWindow (1.0f, 3.0f);
    vm::BleedGuard guard;
    guard.prepare (fs, hop, 40.0f, 4200.0f);
    guard.configure (main, 55, 440.0f, 100);
    guard.setOptions (s);

    unsigned noiseState = 12345u;
    const auto noise = [&noiseState]() {
        noiseState = noiseState * 1664525u + 1013904223u;
        return (float) ((double) (noiseState >> 8) / 8388608.0 - 1.0);
    };
    Bleed24Sum o;
    std::vector<float> buffer ((size_t) hop);
    const int total = (int) (1.0 * fs) / hop;
    for (int h = 0; h < total; ++h)
    {
        for (int i = 0; i < hop; ++i)
        {
            const double t = (double) (h * hop + i) / fs;
            const double ringAmp = t < 0.4 ? 0.3 : 0.3 * std::pow (10.0, -12.0 * (t - 0.4) / 20.0);
            double a = 0.0;
            for (int k = 1; k <= 6; ++k)
                a += ringAmp / (double) k * std::sin (2.0 * 3.14159265358979323846 * 440.0 * k * t);
            double x = a;
            if (t >= 0.4)
                x += extra (t) + (withNoise ? 0.35 * noise() : 0.0);
            buffer[(size_t) i] = (float) x;
        }
        main.push (buffer.data(), hop);
        guard.push (h, buffer.data(), hop, true, 69.0f, -51.0f);
        vm::PitchDetector::Result r;
        r.valid = true;
        r.period = (float) (fs / 440.0);
        r.clarity = 0.9f;
        const bool replaced = guard.decide (r, (float) (fs / 440.0), true);
        ++o.hops;
        if (guard.targetConfirmed())
            ++o.confirmed;
        if (guard.decayActive())
            ++o.decayHops;
        if (guard.detectedSumHz() > 0.0f && ! (guard.detectedOpenHz() > 0.0f))
            ++o.sumWithoutOpen;
        if (guard.detectedSumHz() > 0.0f)
        {
            o.lastSum = guard.detectedSumHz();
            o.lastTarget = guard.calculatedTargetHz();
            o.lastOpen = (float) bleed24Hz (69.0);
        }
        if (replaced)
            o.replacedNote = (float) (69.0 + 12.0 * std::log2 (fs / (double) r.period / 440.0));
    }
    o.sumReplaced = (int) guard.sumReplacedHops();
    o.masked = (int) guard.maskedHops();
    o.replaced = (int) guard.replacedHops();
    return o;
}

// A dominant sum frequency f_open + f_target in noise, with the target's fundamental and second
// partial in the rest: f_sum and f_target = f_sum - f_open are found and pass the cross-check (logged),
// but in this much noise the signal without the open string is not periodic enough at the target:
// nothing is replaced (on the real recordings a sum peak alone was wrong in 98 % of the cases).
// Without the target's partials the cross-check rejects it.
void bleed24SumFrequency()
{
    const double target = bleed24Hz (65.0);   // F4 (D4 would be an open string that may ring along)
    const double sum = 440.0 + target;
    const double w = 2.0 * 3.14159265358979323846;
    const auto noisy = bleed24SumRun ([&] (double t) {
        return 0.5 * std::sin (w * sum * t) + 0.12 * std::sin (w * target * t) + 0.12 * std::sin (w * 2.0 * target * t + 0.3);
    }, true);
    const auto sumOnly = bleed24SumRun ([&] (double t) {
        return 0.5 * std::sin (w * sum * t);
    }, true);
    if (gVerbose)
        info ("noisy: confirmed %d, sum-replaced %d, last fsum %.1f, ftarget %.1f | sum only: confirmed %d, sum-replaced %d",
              noisy.confirmed, noisy.sumReplaced, noisy.lastSum, noisy.lastTarget, sumOnly.confirmed, sumOnly.sumReplaced);
    check (noisy.confirmed > 0, "the sum frequency is found and passes the cross-check (%d)", noisy.confirmed);
    check (std::abs (noisy.lastSum - (float) sum) < 4.0f, "f_sum is found (%.1f Hz, expected %.1f)", noisy.lastSum, sum);
    check (std::abs (noisy.lastTarget - (float) target) < 4.0f, "f_target = f_sum - f_open (%.1f Hz, expected %.1f)",
           noisy.lastTarget, target);
    check (noisy.sumReplaced == 0, "not periodic enough at the target: no replacement (%d)", noisy.sumReplaced);
    check (sumOnly.confirmed == 0 && sumOnly.sumReplaced == 0, "no target in the rest spectrum: rejected (%d, %d)",
           sumOnly.confirmed, sumOnly.sumReplaced);
    // The tracker stays on the open string here, but while the new note masks it the open string is a known
    // interferer: every search logs its f_open, so tracking.csv can give f_target = f_sum - f_open.
    check (noisy.decayHops > 0 && noisy.sumWithoutOpen == 0, "f_open is logged with every sum search (%d hops active, %d without)",
           noisy.decayHops, noisy.sumWithoutOpen);
}

// The diagnosis ring carries the four values (HopRow::bleedOpen / bleedSum) and tracking.csv
// exports them in Hz.
void bleed24DiagValues()
{
    vm::Engine::Meter m;
    m.bleedDecay = true;
    m.bleedOpenHz = 440.0f;
    m.bleedSumHz = 733.66f;
    m.bleedTargetHz = 293.66f;
    m.bleedTargetOk = true;
    const vm::diag::HopRow r = vm::diag::makeRow (0, m, 1);
    check (std::abs (vm::diag::hzOfCenti (r.bleedOpen) - 440.0) < 0.3, "fopen survives the row (%.2f)", vm::diag::hzOfCenti (r.bleedOpen));
    check (r.bleedSum > 0 && std::abs (vm::diag::hzOfCenti (r.bleedSum) - 733.66) < 0.5, "fsum survives the row, confirmed (%.2f)",
           vm::diag::hzOfCenti (r.bleedSum));
    m.bleedTargetOk = false;
    m.bleedDecay = false;
    const vm::diag::HopRow q = vm::diag::makeRow (0, m, 1);
    check (q.bleedSum < 0 && q.bleedOpen == 0, "a rejected target is marked, no decay: no fopen");
}
