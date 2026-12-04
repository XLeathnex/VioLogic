// Tests for the double-string harmony freeze (OctaveShifter, 2.2 review fixes): the
// freeze follows the stage (armed before the note, mode switch, panic), a re-freeze
// does not splice, level and trim act on the loop, the loop's spacing fits every
// voice and a second note, the clip LED sees the output, and the glissando lock is off.
//
// Included by test_main.cpp after test_integration22.h (int22Run, dsTone, dsSettings).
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

inline void octaveFreezeFollowsStage()
{
    const double fs = 48000.0;
    Synth synth (fs, 11);
    const Signal sig = synth.render ({ rest (0.3), tone (57.0, 1.4, -20, 0.02), rest (1.0) }, Timbre());
    vm::Settings s = int22Settings();
    s.doubleString = true;
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (12);

    std::vector<float> ref, armed, rootArmed, sw, swRef;
    int22Run (sig, s, nullptr, &ref);
    const double live = ofRms (ref, fs, 0.5, 1.6);

    // Armed before the note (R7a): the note's octave sounds live, then is held after the violin
    // stops; a panic (shutdown) ends the held loop (2.2.0: silent for the whole note).
    vm::MidiEventList panic;
    panic.reserve (256);
    bool panicked = false;
    int22Run (sig, s, [&] (vm::Engine& e, double t, vm::Settings& cur) {
        cur.freezeHarmony = t >= 0.1;
        if (t >= 2.3 && ! panicked)
            e.shutdown (panic);
        panicked = t >= 2.3;
    }, &armed);
    const auto during = ofSwing (armed, fs, 0.5, 1.6, 100.0);
    const double held = ofRms (armed, fs, 1.9, 2.2), after = ofRms (armed, fs, 2.45, 2.6);
    info ("freeze armed before the note: live %.4f, during %.4f..%.4f, held %.4f, after panic %.4f",
          live, during.first, during.second, held, after);
    check (during.first > 0.5 * live, "armed freeze: the octave is silent during the note (%.4f of %.4f)", during.first, live);
    check (held > 0.3 * live, "armed freeze: the octave is not held after the note (%.4f of %.4f)", held, live);
    check (after < 0.02 * live, "the held loop plays on after a panic (%.4f)", after);

    // The same with the violin as a voice of its own (rootInHarmony, dryKill): the output does not go silent.
    vm::Settings r = s;
    r.rootInHarmony = true;
    r.freeVoicing = vm::scale::maskBit (0) | vm::scale::maskBit (12);
    int22Run (sig, r, [] (vm::Engine&, double t, vm::Settings& cur) { cur.freezeHarmony = t >= 0.1; }, &rootArmed);
    const double rootDuring = ofSwing (rootArmed, fs, 0.5, 1.6, 100.0).first;
    info ("freeze armed with the root voice: lowest 100 ms level during the note %.4f", rootDuring);
    check (rootDuring > 0.5 * live, "armed freeze with the root voice: the output goes silent (%.4f)", rootDuring);

    // Frozen in normal mode, then double-string mode on mid-note: no silent loop of an empty history.
    vm::Settings n = s;
    n.doubleString = false;
    const auto toggle = [] (bool freeze) {
        return [freeze] (vm::Engine&, double t, vm::Settings& cur) { cur.freezeHarmony = freeze && t >= 0.8; cur.doubleString = t >= 1.2; };
    };
    int22Run (sig, n, toggle (true), &sw);
    int22Run (sig, n, toggle (false), &swRef);
    const double swLive = ofRms (swRef, fs, 1.45, 1.65), swAfter = ofSwing (sw, fs, 1.45, 1.65, 50.0).first;
    const double swHeld = ofRms (sw, fs, 1.9, 2.2);
    info ("frozen, then double-string mode on: %.4f (live %.4f), held after the note %.4f", swAfter, swLive, swHeld);
    check (swAfter > 0.5 * swLive, "frozen mode switch: the octave goes silent (%.4f of %.4f)", swAfter, swLive);
    check (swHeld > 0.3 * swLive, "frozen mode switch: nothing held after the note (%.4f)", swHeld);
}

inline void octaveFreezeLoop()
{
    const double fs = 48000.0;
    const auto run = [fs] (const std::vector<float>& in, unsigned mask, float key, float second, vm::Settings s,
                           const std::function<void (double, vm::OctaveShifter&, vm::Settings&)>& hook,
                           std::vector<float>& left, bool* clipped = nullptr) {
        vm::OctaveShifter shifter;
        shifter.prepare (fs);
        shifter.setState (mask, false, true, key, second);
        left.assign (in.size(), 0.0f);
        std::vector<float> right (in.size());
        for (size_t pos = 0; pos + 64 <= in.size(); pos += 64)
        {
            hook ((double) pos / fs, shifter, s);
            shifter.process (in.data() + pos, left.data() + pos, right.data() + pos, 64, s);
            if (clipped != nullptr)
                *clipped = *clipped || shifter.clipping();
        }
    };
    const auto tone = [fs] (std::initializer_list<double> hz, double seconds, double level) {
        std::vector<float> x ((size_t) (seconds * fs));
        for (size_t i = 0; i < x.size(); ++i)
            for (double f : hz)
                for (int k = 1; k <= 4 && level > 0.0; ++k)
                    x[i] += (float) (level / k * std::sin (2.0 * kPi * k * f * (double) i / fs + 0.3 * k));
        return x;
    };
    const auto sine = [fs] (double hz, double seconds, double level) {
        std::vector<float> x ((size_t) (seconds * fs));
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = (float) (level * std::sin (2.0 * kPi * hz * (double) i / fs));
        return x;
    };
    const auto step = [] (const std::vector<float>& x, double fs, double from, double to) {
        double m = 0.0;
        for (size_t i = (size_t) (from * fs); i < (size_t) (to * fs); ++i)
            m = std::max (m, (double) std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2]));
        return m;
    };
    vm::Settings s;
    s.dryKill = true;
    s.stereoSpread = 0.0f;
    s.harmonyGainDb = -6.0f;
    std::vector<float> out;

    // Re-frozen 80 ms after a release: no splice of old and new history (2.2.0: a click every 100 ms).
    {
        const std::vector<float> a4 = tone ({ 440.0 }, 2.0, 0.2);
        run (a4, 4u, 69.0f, 0.0f, s, [] (double t, vm::OctaveShifter& o, vm::Settings&) {
            o.setFrozen ((t >= 0.6 && t < 1.31) || t >= 1.39); }, out);   // not a whole number of periods apart
        const double steady = step (out, fs, 0.3, 0.6), refrozen = step (out, fs, 1.5, 1.95);
        info ("re-freeze after 80 ms: largest 2nd difference %.4f (live %.4f)", refrozen, steady);
        check (refrozen < 2.0 * steady, "a re-freeze splices the loop (step %.4f, live %.4f)", refrozen, steady);
    }

    // Level and trim act on the held loop (2.2.0: no effect while frozen).
    {
        const std::vector<float> a4 = sine (440.0, 1.6, 0.4);
        for (int which = 0; which < 2; ++which)
        {
            run (a4, 4u, 69.0f, 0.0f, s, [which] (double t, vm::OctaveShifter& o, vm::Settings& cur) {
                o.setFrozen (t >= 0.5);
                if (t >= 0.8)
                    o.setState (4u, false, false, 69.0f);
                (which == 0 ? cur.harmonyGainDb : cur.harmonyTrimDb) = t >= 1.0 ? (which == 0 ? -80.0f : -24.0f) : (which == 0 ? -6.0f : 0.0f);
            }, out);
            const double before = ofRms (out, fs, 0.85, 1.0), later = ofRms (out, fs, 1.1, 1.5);
            info ("frozen, %s changed: %.4f -> %.4f", which == 0 ? "harmonyGainDb -80" : "harmonyTrimDb -24", before, later);
            if (which == 0)
                check (later < 0.001 * before + 1.0e-6, "the harmony level does not mute the held loop (%.4f -> %.4f)", before, later);
            else
                check (std::abs (later / before - 0.0631) < 0.01, "the trim does not act on the held loop (%.4f -> %.4f)", before, later);
        }
    }

    // The loop's heads meet in phase for every voice: G4 an octave down (an odd number of its
    // periods in 0.1 s), and a second note's octave (2.2.0: -35 dB and -20 dB dips every 100 ms).
    {
        const std::vector<float> g4 = sine (392.0, 1.4, 0.4), cs5 = sine (554.37, 1.4, 0.4);
        const auto frozenAt = [] (double t, vm::OctaveShifter& o, vm::Settings&) { o.setFrozen (t >= 0.5); };
        run (g4, 2u, 67.0f, 0.0f, s, frozenAt, out);
        const auto down = ofSwing (out, fs, 0.7, 1.3, 10.0);
        run (cs5, 4u, 69.0f, 73.0f, s, frozenAt, out);
        const auto second = ofSwing (out, fs, 0.7, 1.3, 10.0);
        info ("frozen loop swing: G4 -12 %.1f dB, second note's octave %.1f dB",
              20.0 * std::log10 (down.first / down.second), 20.0 * std::log10 (second.first / second.second));
        check (down.first > 0.5 * down.second, "G4's octave below pulses in the loop (%.4f..%.4f)", down.first, down.second);
        check (second.first > 0.5 * second.second, "the second note's octave pulses in the loop (%.4f..%.4f)", second.first, second.second);
    }

    // The clip LED sees the output (violin and voices, dryKill off), not only the voices.
    {
        vm::Settings d = s;
        d.dryKill = false;
        d.harmonyGainDb = 0.0f;
        bool hot = false, quiet = false;
        run (sine (440.0, 1.0, 0.5), 6u, 69.0f, 0.0f, d, [] (double, vm::OctaveShifter&, vm::Settings&) {}, out, &hot);
        double peak = 0.0;
        for (float v : out)
            peak = std::max (peak, (double) std::abs (v));
        run (sine (440.0, 1.0, 0.1), 6u, 69.0f, 0.0f, d, [] (double, vm::OctaveShifter&, vm::Settings&) {}, out, &quiet);
        info ("dry + octaves: output peak %.3f, clip LED %d (quiet input %d)", peak, (int) hot, (int) quiet);
        check (peak > 1.0 && hot, "the clip LED stays dark at an output peak of %.3f", peak);
        check (! quiet, "the clip LED lights with a quiet input");
    }
}

inline void doubleStringNoGlissLock()
{
    vm::Settings s;
    s.glissLock = true;
    check (! vm::DoubleString::restrict (s).glissLock, "double-string mode leaves the glissando lock on");

    // A slide A4 -> C5 with the lock on: in double-string mode the MIDI octaves follow, as the audio does.
    const double fs = 48000.0;
    Synth synth (fs, 7);
    const Signal sig = synth.render ({ rest (0.2), tone (69, 0.5, -20.0), slide (69, 72, 0.25), tone (72, 1.0, -20.0, 0.0), rest (0.3) }, Timbre());
    vm::Settings d = dsSettings();
    d.triad = true;
    d.voicing = vm::scale::kFreeVoicing;
    d.freeVoicing = vm::scale::maskBit (12) | vm::scale::maskBit (-12);
    d.audioHarmony = true;
    d.dryKill = true;
    d.rootInHarmony = false;
    d.glissLock = true;
    bool heldEver = false;
    std::set<int> late;
    int22Run (sig, d, [&] (vm::Engine& e, double t, vm::Settings&) {
        heldEver = heldEver || e.meter().glissHeld;
        if (t >= 1.5 && late.empty())
            late.insert (e.meter().triad, e.meter().triad + e.meter().triadCount);
    });
    info ("double string, glissando lock set: held %d, harmony at 1.5 s %s", (int) heldEver,
          toString (std::vector<int> (late.begin(), late.end())).c_str());
    check (! heldEver, "the glissando lock holds in double-string mode");
    check (late == std::set<int> { 60, 84 }, "the MIDI octaves do not follow C5 (%s)", toString (std::vector<int> (late.begin(), late.end())).c_str());
}

} // namespace
