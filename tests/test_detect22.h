// ViolinMIDI - tests for the 2.2 detection fixes in NoteTracker (D1 - D5 in
// NoteTracker.h) and its display accessors jumpHeld() and sliding().
//
// Included by test_main.cpp after test_tracker3.h, inside that file's anonymous
// namespace; uses T2Rig and the t2* / t3* helpers. The tracker is driven
// directly at 750 hops/s, and the sample offset of every event is the hop index.
#pragma once

//==============================================================================
inline vm::NoteTracker::Input d22Voiced (float pitch, float levelDb, float clarity)
{
    vm::NoteTracker::Input i = t2Voiced (pitch, levelDb);
    i.clarity = clarity;
    return i;
}

/** Hop of the first note-on of `note` at or after `fromHop`, or -1. */
inline int d22OnAt (const Events& ev, int note, int fromHop = 0)
{
    for (const T2On& on : t2NoteOns (ev))
        if (on.note == note && on.hop >= fromHop)
            return on.hop;
    return -1;
}

//==============================================================================
// D1: a scratchy stretch inside a sounding low note is not taken at the timeout;
// a clear change still is, and an unclear one is taken in the end.
void detectTransitionTimeout()
{
    // Bb1 (34) sounds; then `scratch` hops of estimates jumping around 57..61
    // at clarity `clarity`; then `after` (clear) for 150 hops.
    auto scenario = [] (int scratch, float clarity, float after)
    {
        T2Rig r;
        r.s = baseSettings();
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        for (int i = 0; i < 300; ++i) r.feed (t2Voiced (34.0f, -20.0f));
        const int from = r.hop;
        for (int i = 0; i < scratch; ++i)
            r.feed (d22Voiced (57.0f + (float) ((i * 7) % 5), -21.0f, clarity));
        for (int i = 0; i < 150; ++i) r.feed (t2Voiced (after, -20.0f));
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        r.shutdown();
        return std::make_pair (r.all, from);
    };

    {   // 40 ms of scratch at clarity 0.70: the low note simply carries on
        const auto run = scenario (30, 0.70f, 34.0f);
        const auto ons = t2NoteOns (run.first);
        check (ons.size() == 1 && ons[0].note == 34, "scratch over Bb1: %d note-on(s), expected only 34 (%s)",
               (int) ons.size(), stNoteKeys (run.first).c_str());
    }
    {   // the same scratch at onset clarity is a change of note (after the longer timeout)
        const auto run = scenario (60, 0.90f, 34.0f);
        int other = 0;
        for (const T2On& on : t2NoteOns (run.first))
            other += on.note != 34 ? 1 : 0;
        check (other >= 1, "clear estimates for 80 ms over Bb1 were never taken");
    }
    {   // an unclear stretch that does not end is taken after four timeouts (about 245 ms)
        const auto run = scenario (260, 0.70f, 34.0f);
        int first = -1;
        for (const T2On& on : t2NoteOns (run.first))
            if (on.note != 34 && first < 0)
                first = on.hop - run.second;
        check (first >= 150 && first <= 200, "an endless unclear stretch was taken after %d hops, expected 150 .. 200", first);
    }
    {   // a clear change of note from Bb1 to F2 is as quick as before (about one period of F2)
        const auto run = scenario (0, 0.95f, 41.0f);
        const int on = d22OnAt (run.first, 41, run.second);
        check (on >= 0 && on - run.second <= 14, "Bb1 -> F2 took %d hops", on < 0 ? -1 : on - run.second);
    }
    {   // a fast glissando at low clarity (0.70, 0.35 semitone per hop) still lands where it stops
        T2Rig r;
        r.s = baseSettings();
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        for (int i = 0; i < 150; ++i) r.feed (t2Voiced (60.0f, -20.0f));
        for (float p = 60.35f; p < 72.0f; p += 0.35f) r.feed (d22Voiced (p, -20.0f, 0.70f));
        const int landed = r.hop;
        for (int i = 0; i < 100; ++i) r.feed (d22Voiced (72.0f, -20.0f, 0.70f));
        const float held = r.trk.trackedPitch();
        r.shutdown();
        const int on = d22OnAt (r.all, 72, 150);
        check (std::abs (held - 72.0f) < 0.1f, "low-clarity glissando to 72 ended at %.2f", held);
        check (on >= 0 && on - landed <= 12, "low-clarity glissando: note 72 came %d hops after the landing",
               on < 0 ? -1 : on - landed);
    }
}

//==============================================================================
// D2: in quantized mode a change of semitone waits for a clear hop (at most 40 ms).
void detectQuantizedClarity()
{
    // 62 sounds; then 63 for `hops` at `clarity`, then 62 again
    auto scenario = [] (float clarity, int hops)
    {
        T2Rig r;
        r.s = baseSettings();
        r.s.bendMode = vm::BendMode::Quantized;
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        for (int i = 0; i < 200; ++i) r.feed (t2Voiced (62.0f, -20.0f));
        const int from = r.hop;
        for (int i = 0; i < hops; ++i) r.feed (d22Voiced (63.0f, -20.0f, clarity));
        for (int i = 0; i < 100; ++i) r.feed (t2Voiced (62.0f, -20.0f));
        r.shutdown();
        return std::make_pair (r.all, from);
    };
    const auto clear = scenario (0.95f, 100);
    const auto unclear = scenario (0.70f, 100);
    const int onClear = d22OnAt (clear.first, 63, clear.second);
    const int onUnclear = d22OnAt (unclear.first, 63, unclear.second);
    check (onClear >= 0 && onClear - clear.second <= 8, "clear semitone step: 63 after %d hops", onClear < 0 ? -1 : onClear - clear.second);
    check (onUnclear >= 0 && onUnclear - onClear >= 28 && onUnclear - onClear <= 34,
           "unclear semitone step: 63 %d hops after the clear one, expected 28 .. 34 (40 ms)", onUnclear < 0 ? -1 : onUnclear - onClear);
    info ("quantized semitone step: %.1f ms at clarity 0.95, %.1f ms at 0.70",
          (onClear - clear.second) / 0.75, (onUnclear - unclear.second) / 0.75);

    // a passing semitone of 20 ms at clarity 0.70 is no note at all; at 0.95 it is one
    const auto blip = scenario (0.70f, 15);
    check (t2NoteOns (blip.first).size() == 1, "a 20 ms unclear passing semitone gave %d note-ons (%s)",
           (int) t2NoteOns (blip.first).size(), stNoteKeys (blip.first).c_str());
    const auto clearBlip = scenario (0.95f, 15);
    check (d22OnAt (clearBlip.first, 63) >= 0, "a 20 ms clear semitone was not played");
}

//==============================================================================
// D3: a new bow stroke out of a slow fall (a ringing string, a stroke getting softer).
void detectReBowRise()
{
    // 69 at -20 dB, then the level falls by `fallDb` over `fallHops`, then rises by
    // `riseDb` over `riseHops`, then holds; the same pitch throughout.
    auto scenario = [] (float fallDb, int fallHops, float riseDb, int riseHops, bool cueAssist = false)
    {
        T2Rig r;
        r.s = baseSettings();
        r.s.bowAssist = cueAssist;
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        for (int i = 0; i < 100; ++i) r.feed (t2Voiced (69.0f, -20.0f));
        float level = -20.0f;
        for (int i = 0; i < fallHops; ++i) { level -= fallDb / (float) fallHops; r.feed (t2Voiced (69.0f, level)); }
        const int riseHop = r.hop;
        for (int i = 0; i < riseHops; ++i) { level += riseDb / (float) riseHops; r.feed (t2Voiced (69.0f, level)); }
        for (int i = 0; i < 150; ++i) r.feed (t2Voiced (69.0f, level));
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        r.shutdown();
        return std::make_pair (r.all, riseHop);
    };

    {   // 12 dB down over 600 ms (20 dB/s, slower than the 60 dB/s of the dip memory), then 10 dB up in 10 ms
        const auto run = scenario (12.0f, 450, 10.0f, 8);
        const int second = d22OnAt (run.first, 69, run.second);
        check (second >= 0 && second - run.second <= 30, "re-bow out of a slow fall: second note-on %d hops after the rise",
               second < 0 ? -1 : second - run.second);
        check (t3CountOff (run.first, 69) == 2, "re-bow out of a slow fall: %d note-offs, expected 2", t3CountOff (run.first, 69));
        // the camera's assist without a cue changes nothing (B1)
        const auto assisted = scenario (12.0f, 450, 10.0f, 8, true);
        check (t2Same (run.first, assisted.first), "bowAssist without a cue changed the re-bow");
    }
    {   // the same fall and a slow crescendo back (10 dB over 400 ms): no new stroke
        const auto run = scenario (12.0f, 450, 10.0f, 300);
        check (t2NoteOns (run.first).size() == 1, "a slow crescendo gave %d note-ons", (int) t2NoteOns (run.first).size());
    }
    {   // a shallow fall (6 dB) and a quick rise: not armed, no new stroke
        const auto run = scenario (6.0f, 450, 6.0f, 8);
        check (t2NoteOns (run.first).size() == 1, "a 6 dB dip gave %d note-ons", (int) t2NoteOns (run.first).size());
    }
    {   // a level tremor of +-3 dB at 6 Hz on a sustained note: nothing
        T2Rig r;
        r.s = baseSettings();
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        for (int i = 0; i < 1500; ++i)
            r.feed (t2Voiced (69.0f, -20.0f + 3.0f * (float) std::sin (2.0 * 3.14159265 * 6.0 * i / 750.0)));
        r.shutdown();
        check (t2NoteOns (r.all).size() == 1, "a level tremor gave %d note-ons", (int) t2NoteOns (r.all).size());
    }
}

//==============================================================================
// D4: an attack that began an octave too high is corrected at once, past the guards.
void detectOnsetOctave()
{
    auto guards = [] ()
    {
        vm::Settings s = baseSettings();
        s.octaveSustainGuard = true;
        s.octaveSustainMs = 100.0f;
        s.jumpGuard = true;
        s.jumpWindowMs = 165.0f;
        s.jumpLockMs = 150.0f;
        return s;
    };
    // `from` starts fresh at clarity `startClarity`; `before` hops into the note the
    // estimate goes to `to` at clarity `toClarity`
    auto scenario = [] (const vm::Settings& s, float from, float startClarity, int before, float to, float toClarity)
    {
        T2Rig r;
        r.s = s;
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        while (! r.trk.isActive() && r.hop < 200) r.feed (d22Voiced (from, -20.0f, startClarity));
        for (int i = 0; i < before; ++i) r.feed (d22Voiced (from, -20.0f, startClarity));
        const int change = r.hop;
        for (int i = 0; i < 200; ++i) r.feed (d22Voiced (to, -20.0f, toClarity));
        r.shutdown();
        const int on = d22OnAt (r.all, (int) to, change);
        return on < 0 ? -1 : on - change;
    };
    const vm::Settings s = guards();

    const int fixed = scenario (s, 88.0f, 0.95f, 5, 76.0f, 0.99f);
    check (fixed >= 0 && fixed <= 6, "88 -> 76 at clarity 0.99, 7 ms into the note: corrected after %d hops, expected <= 6", fixed);
    const int unclear = scenario (s, 88.0f, 0.95f, 5, 76.0f, 0.96f);
    check (unclear >= 75, "88 -> 76 at clarity 0.96 (not clearly clearer): taken after %d hops, the guards should hold it", unclear);
    const int late = scenario (s, 88.0f, 0.95f, 40, 76.0f, 0.99f);
    check (late >= 75, "88 -> 76, 53 ms into the note: taken after %d hops, the guards should hold it", late);
    const int up = scenario (s, 76.0f, 0.95f, 5, 88.0f, 0.99f);
    check (up >= 75, "76 -> 88 (upwards) early in the note: taken after %d hops, the guards should hold it", up);
    info ("octave correction at the start: %.1f ms (guards: 100 ms octave, 150 ms jump lock)", fixed / 0.75);
}

//==============================================================================
// jumpHeld() and D5: the double-string detection turns the jump guard off.
void detectJumpHeldDoubleString()
{
    auto run = [] (const vm::Settings& s, int* heldHops)
    {
        T2Rig r;
        r.s = s;
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        for (int i = 0; i < 20; ++i) r.feed (t2Voiced (62.0f, -20.0f));
        int held = 0;
        for (int i = 0; i < 150; ++i)
        {
            r.feed (t2Voiced (71.0f, -20.0f));   // a leap of 9 semitones, early in the note
            held += r.trk.jumpHeld() ? 1 : 0;
        }
        const bool heldAtEnd = r.trk.jumpHeld();
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        r.shutdown();
        *heldHops = heldAtEnd ? -1 : held;
        return r.all;
    };
    vm::Settings guarded = baseSettings();
    guarded.jumpGuard = true;
    guarded.jumpWindowMs = 80.0f;
    guarded.jumpLockMs = 50.0f;

    int held = 0;
    const Events g = run (guarded, &held);
    check (held >= 30 && held <= 40, "jumpHeld() was true for %d hops of a 38-hop lock", held);

    vm::Settings plain = guarded;
    plain.jumpGuard = false;
    int heldPlain = 0;
    const Events p = run (plain, &heldPlain);
    check (heldPlain == 0, "jumpHeld() true %d hops without the jump guard", heldPlain);

    vm::Settings dbl = guarded;
    dbl.doubleString = true;
    int heldDbl = 0;
    const Events d = run (dbl, &heldDbl);
    check (heldDbl == 0, "jumpHeld() true %d hops with the double-string detection", heldDbl);
    check (t2Same (d, p), "double-string detection: the jump guard still acted");
    check (! t2Same (g, p), "the jump guard did nothing in this scenario");

    // doubleString off: exactly the guarded behaviour
    vm::Settings dblOff = guarded;
    dblOff.doubleString = false;
    int heldOff = 0;
    check (t2Same (run (dblOff, &heldOff), g), "doubleString = false changed the jump guard");
}

//==============================================================================
// sliding(): a glide without a new attack, not vibrato, not a clean step.
void detectSliding()
{
    for (vm::BendMode mode : { vm::BendMode::Continuous, vm::BendMode::Quantized })
    {
        const char* name = mode == vm::BendMode::Quantized ? "quantized" : "continuous";
        T2Rig r;
        r.s = baseSettings();
        r.s.bendMode = mode;
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        for (int i = 0; i < 100; ++i) r.feed (t2Voiced (62.0f, -20.0f));
        check (r.trk.isActive() && ! r.trk.sliding(), "%s: sliding before any glide", name);

        // vibrato, +-40 cents at 6 Hz, for 1 s
        bool vibratoSlid = false;
        for (int i = 0; i < 750; ++i)
        {
            r.feed (t2Voiced (62.0f + 0.4f * (float) std::sin (2.0 * 3.14159265 * 6.0 * i / 750.0), -20.0f));
            vibratoSlid = vibratoSlid || r.trk.sliding();
        }
        check (! vibratoSlid, "%s: vibrato counted as a slide", name);

        // a glide 62 -> 64 in 133 ms (0.02 semitone per hop), then held
        int slidAt = -1;
        for (int i = 1; i <= 100; ++i)
        {
            r.feed (t2Voiced (62.0f + 0.02f * (float) i, -20.0f));
            if (slidAt < 0 && r.trk.sliding())
                slidAt = i;
        }
        check (slidAt > 0 && slidAt <= 60, "%s: slide seen after %d hops (%.2f semitones)", name, slidAt, 0.02f * (float) slidAt);
        for (int i = 0; i < 300; ++i) r.feed (t2Voiced (64.0f, -20.0f));
        check (r.trk.sliding(), "%s: sliding cleared while holding the note the slide reached", name);

        // a clean finger step clears it
        for (int i = 0; i < 40; ++i) r.feed (t2Voiced (66.0f, -20.0f));
        check (r.trk.note() == 66 && ! r.trk.sliding(), "%s: still sliding after a clean step (note %d)", name, r.trk.note());

        // slide again, then a new attack clears it
        for (int i = 1; i <= 100; ++i) r.feed (t2Voiced (66.0f - 0.02f * (float) i, -20.0f));
        check (r.trk.sliding(), "%s: second slide not seen", name);
        for (int i = 0; i < 30; ++i) r.feed (t2Silent());
        check (! r.trk.sliding(), "%s: sliding without a note", name);
        for (int i = 0; i < 60; ++i) r.feed (t2Voiced (64.0f, -20.0f));
        check (r.trk.isActive() && ! r.trk.sliding(), "%s: sliding after a new attack", name);
        r.shutdown();
    }
}
