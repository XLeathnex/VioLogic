// ViolinMIDI - tests for the 2.3 open-string bleed suppression (core/BleedGuard.h,
// Settings::bleedSuppression, "Leersaiten-Dämpfung").
//
// Included by test_main.cpp inside its anonymous namespace (check, info, baseSettings).
#pragma once

//==============================================================================
/** An open string bowed for `bowSec`, then ringing on (decaying) while `next` is bowed
    from `bowSec` on for `nextSec`. Optionally the open string is bowed again at `rebowSec`
    (the stopped note then ends and rings away quickly). */
struct Bleed23Scene
{
    double open = 69.0, next = 78.0;
    double bowSec = 0.6, nextSec = 0.6;
    double ringDb = -23.0, ringDecayDbPerSec = 12.0;   // the open string after the bow has left it
    double nextDb = -20.0;
    double rebowSec = -1.0;                            // < 0: no new stroke on the open string
    double sampleRate = 44100.0;
    unsigned seed = 7;
};

inline vmtest::Signal bleed23Render (const Bleed23Scene& sc, double exposedSec = 0)
{
    using namespace vmtest;
    Timbre ringTimbre;
    ringTimbre.bowNoiseDb = -60.0;   // no bow on the ringing string

    // the open string: bowed, then ringing (and optionally bowed again)
    std::vector<Segment> openPart { tone (sc.open, sc.bowSec, -20.0, 0.02) };
    Segment ring = tone (sc.open, sc.rebowSec > 0.0 ? sc.rebowSec - sc.bowSec : sc.nextSec + exposedSec + 0.2, sc.ringDb, 0.0);
    ring.decayDbPerSec = sc.ringDecayDbPerSec;
    openPart.push_back (ring);
    if (sc.rebowSec > 0.0)
        openPart.push_back (tone (sc.open, 0.6, -18.0, 0.02));

    // the next note on another string
    std::vector<Segment> nextPart { rest (sc.bowSec), tone (sc.next, sc.nextSec, sc.nextDb, 0.02) };
    if (sc.rebowSec > 0.0)
    {
        Segment fade = tone (sc.next, std::max (0.0, sc.rebowSec - sc.bowSec - sc.nextSec) + 0.6, sc.nextDb - 4.0, 0.0);
        fade.decayDbPerSec = 40.0;   // a stopped string rings away fast
        nextPart.push_back (fade);
    }

    if (exposedSec > 0)
        nextPart.push_back (rest (exposedSec));
    Synth a (sc.sampleRate, sc.seed), b (sc.sampleRate, sc.seed + 101);
    Signal x = a.render (openPart, ringTimbre);
    const Signal y = b.render (nextPart, Timbre());
    const size_t n = std::min (x.samples.size(), y.samples.size());
    x.samples.resize (n);
    for (size_t i = 0; i < n; ++i)
        x.samples[i] += y.samples[i];
    return x;
}

struct Bleed23Outcome
{
    double latencyMs = -1.0;     ///< first note-on of `next` after its start
    int    wrongNotes = 0;       ///< note-ons after the start that are neither `next` nor (rebow) the open note
    double openAfterMs = 0.0;    ///< how long the open note sounds after `next` started (until the re-stroke)
    double rebowLatencyMs = -1.0;   ///< first note-on of the open note after the re-stroke
    long long replaced = 0, masked = 0;
    long long decay = 0;         ///< 2.4: hops with the open string a known interferer (decay window)
    RunResult run;
};

inline Bleed23Outcome bleed23Run (const Bleed23Scene& sc, bool bleedOn, int lowestNote = 55)
{
    vm::Settings s = baseSettings();
    s.lowestNote = lowestNote;
    s.bleedSuppression = bleedOn;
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

//==============================================================================
// Open A (440) ringing with exponential decay, then F#5 on the E string; open D ringing, then G4.
void bleedOpenStringRinging()
{
    struct Case { const char* name; double open, next; int lowest; double ringDb; };
    const Case cases[] = {
        { "open A, then F#5", 69.0, 78.0, 55, -23.0 },
        { "open A loud, then F#5", 69.0, 78.0, 55, -20.0 },
        { "open D, then G4", 62.0, 67.0, 55, -23.0 },
        { "open D loud, then G4", 62.0, 67.0, 55, -20.0 },
        { "open A, then F#5 (7 strings)", 69.0, 78.0, 34, -21.0 },
        { "open G, then E4 (7 strings)", 55.0, 64.0, 34, -21.0 },
    };

    for (const Case& c : cases)
    {
        for (unsigned seed = 1; seed <= 3; ++seed)
        {
            Bleed23Scene sc;
            sc.open = c.open;
            sc.next = c.next;
            sc.ringDb = c.ringDb;
            sc.seed = seed;
            const auto off = bleed23Run (sc, false, c.lowest);
            const auto on = bleed23Run (sc, true, c.lowest);
            if (gVerbose)
                info ("%s (seed %u): off: latency %.1f ms, wrong %d, open after %.0f ms | on: latency %.1f ms, wrong %d, open after %.0f ms, masked %lld, replaced %lld",
                      c.name, seed, off.latencyMs, off.wrongNotes, off.openAfterMs,
                      on.latencyMs, on.wrongNotes, on.openAfterMs, on.masked, on.replaced);
            if (gVerbose && seed == 1)
            {
                std::string a, b;
                for (const Note& n : off.run.notes) a += std::to_string (n.note) + "@" + std::to_string ((int) std::lround (n.on * 1000.0)) + " ";
                for (const Note& n : on.run.notes) b += std::to_string (n.note) + "@" + std::to_string ((int) std::lround (n.on * 1000.0)) + " ";
                info ("  off: %s", a.c_str());
                info ("  on:  %s", b.c_str());
            }
            checkProtocol (on.run, c.name);
            check (on.latencyMs >= 0.0, "%s (seed %u): the new note is played", c.name, seed);
            check (on.wrongNotes <= off.wrongNotes, "%s (seed %u): no more wrong notes than without (%d, %d)",
                   c.name, seed, on.wrongNotes, off.wrongNotes);
            check (on.openAfterMs <= 40.0, "%s (seed %u): the ringing open string is left within 40 ms (%.0f ms; off %.0f ms)",
                   c.name, seed, on.openAfterMs, off.openAfterMs);
            check (off.latencyMs < 0.0 || on.latencyMs <= off.latencyMs + 1.0,
                   "%s (seed %u): not later than without (%.1f, %.1f ms)", c.name, seed, on.latencyMs, off.latencyMs);
        }
    }
}

// The open string itself bowed again right after a stopped note: never held back.
void bleedOpenStringRebowed()
{
    struct Case { const char* name; double open, next; int lowest; };
    const Case cases[] = {
        { "open A, F#5, open A again", 69.0, 78.0, 55 },
        { "open D, G4, open D again", 62.0, 67.0, 55 },
        { "open A, F#5, open A again (7 strings)", 69.0, 78.0, 34 },
    };
    for (const Case& c : cases)
    {
        for (unsigned seed = 1; seed <= 3; ++seed)
        {
            Bleed23Scene sc;
            sc.open = c.open;
            sc.next = c.next;
            sc.nextSec = 0.4;
            sc.rebowSec = sc.bowSec + 0.4;
            sc.seed = seed;
            const auto off = bleed23Run (sc, false, c.lowest);
            const auto on = bleed23Run (sc, true, c.lowest);
            if (gVerbose)
                info ("%s (seed %u): re-stroke found after off %.1f ms, on %.1f ms (masked %lld, replaced %lld)",
                      c.name, seed, off.rebowLatencyMs, on.rebowLatencyMs, on.masked, on.replaced);
            checkProtocol (on.run, c.name);
            check (on.rebowLatencyMs >= 0.0, "%s (seed %u): the open string bowed again is played", c.name, seed);
            check (off.rebowLatencyMs < 0.0 || on.rebowLatencyMs <= off.rebowLatencyMs + 3.0,
                   "%s (seed %u): not later than without (%.1f, %.1f ms)", c.name, seed, on.rebowLatencyMs, off.rebowLatencyMs);
        }
    }
}

// Off: nothing of it runs (the same MIDI as without the module); on with no open string: the same MIDI.
void bleedOffIdentical()
{
    Bleed23Scene sc;
    const auto a = bleed23Run (sc, false);
    check (a.masked == 0 && a.replaced == 0, "off: the guard never runs");

    // A melody without open strings (on a 4-string, open G D A E): the guard never arms, the MIDI is the same.
    using namespace vmtest;
    Synth synth (44100.0, 3);
    const Signal x = synth.render ({ tone (64, 0.4), tone (66, 0.4), tone (71, 0.4), tone (73, 0.4), rest (0.2) }, Timbre());
    vm::Settings s = baseSettings();
    s.lowestNote = 55;
    const RunResult off = run (x, s);
    s.bleedSuppression = true;
    const RunResult on = run (x, s);
    bool same = off.events.size() == on.events.size();
    for (size_t i = 0; same && i < off.events.size(); ++i)
        same = off.events[i].sample == on.events[i].sample
            && std::memcmp (off.events[i].event.bytes, on.events[i].event.bytes, 3) == 0;
    check (same, "no open string played: the same MIDI with the guard on");

    // The setting is a Geigen-Preset value; a profile without it loads off.
    vm::Settings e;
    e.bleedSuppression = true;
    const vm::ProfileValues v = vm::ProfileValues::of (e, 0.06f);
    vm::Settings back;
    v.applyTo (back);
    check (v.bleedSuppression && back.bleedSuppression, "the profile carries the bleed suppression");
    check (vm::ProfileValues().bleedSuppression == false && vm::Settings().bleedSuppression == false, "default off");
    const auto* f = vm::settingsfile::find ("bleedSuppression");
    check (f != nullptr && f->scope == vm::settingsfile::Field::Scope::profile, "bleedSuppression is a profile row of the settings table");
}

// The audio harmonizer shares the detection: its voices follow the new note, not the ringing open string.
void bleedAudioHarmonizer()
{
    Bleed23Scene sc;   // open A, then F#5
    const vmtest::Signal x = bleed23Render (sc);
    for (int on = 0; on < 2; ++on)
    {
        vm::Settings s = baseSettings();
        s.lowestNote = 55;
        s.audioHarmony = true;
        s.triad = true;
        s.bleedSuppression = on == 1;
        vm::Engine engine;
        engine.prepare (sc.sampleRate);
        vm::MidiEventList ev;
        ev.reserve ((size_t) engine.maxEventsFor (64));
        std::vector<float> l (64), r (64);
        int hopsOnNew = 0, hopsAudio = 0;
        for (size_t pos = 0; pos + 64 <= x.samples.size(); pos += 64)
        {
            ev.clear();
            engine.process (x.samples.data() + pos, 64, s, ev, l.data(), r.data());
            const double t = (double) pos / sc.sampleRate;
            if (t > sc.bowSec + 0.1 && t < sc.bowSec + sc.nextSec - 0.05)
            {
                ++hopsAudio;
                const auto& f = engine.harmonizerFrame();
                const float pitch = f.periodSamples > 0.0f ? (float) vmtest::hzToNote (sc.sampleRate / (double) f.periodSamples) : 0.0f;
                hopsOnNew += f.sounding && std::abs (pitch - 78.0f) < 0.5f ? 1 : 0;
            }
        }
        if (gVerbose)
            info ("bleed %s: the harmonizer plays on F#5 in %d of %d blocks", on ? "on" : "off", hopsOnNew, hopsAudio);
        if (on == 1)
            check (hopsOnNew > hopsAudio * 9 / 10, "bleed on: the audio voices follow F#5 (%d of %d blocks)", hopsOnNew, hopsAudio);
        else
            check (hopsOnNew < hopsAudio / 2, "bleed off: the ringing A pulls the detection away (%d of %d blocks)", hopsOnNew, hopsAudio);
    }
}

// Real time: the guard's cost per hop while it masks.
void bleedCost()
{
    Bleed23Scene sc;
    sc.nextSec = 2.0;
    sc.ringDb = -20.0;
    sc.ringDecayDbPerSec = 3.0;
    const vmtest::Signal x = bleed23Render (sc);
    double seconds[2] = {};
    long long masked = 0;
    for (int on = 0; on < 2; ++on)
    {
        vm::Settings s = baseSettings();
        s.lowestNote = 34;
        s.bleedSuppression = on == 1;
        double best = 1.0e9;
        for (int rep = 0; rep < 3; ++rep)
        {
            vm::Engine engine;
            engine.prepare (44100.0);
            vm::MidiEventList ev;
            ev.reserve ((size_t) engine.maxEventsFor (64));
            const auto t0 = std::chrono::steady_clock::now();
            for (size_t pos = 0; pos + 64 <= x.samples.size(); pos += 64)
            {
                ev.clear();
                engine.process (x.samples.data() + pos, 64, s, ev);
            }
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
            if (on == 1)
                masked = engine.bleedGuard().maskedHops();
        }
        seconds[on] = best;
    }
    const double hops = (double) x.samples.size() / 59.0;
    info ("engine per hop: off %.2f us, on %.2f us (%lld of %.0f hops masked); audio %.1f s processed in %.1f / %.1f ms",
          seconds[0] / hops * 1.0e6, seconds[1] / hops * 1.0e6, masked, hops,
          (double) x.samples.size() / 44100.0, seconds[0] * 1000.0, seconds[1] * 1000.0);
    check (masked > 0, "the scene is masked");
    check (seconds[1] < seconds[0] * 2.5 + 0.01, "masking costs at most one more analysis per hop");
}
