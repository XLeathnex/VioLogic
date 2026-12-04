// ViolinMIDI - tests for external chords in the output stage and the engine
// (2.1, OutputStage rule R9): the filter and the voices follow the chord, a
// chord change re-voices only what changed, Hybrid A and B, the harmony that
// waits for a chord being struck, freeze, and a random stress with chords.
// Also the 2.1 filter changes with a fixed key (pentaFilter, "Ton halten" for
// every filter) and the bow-change shapes the camera adds (B3/B4: note-off and
// note-on in one hop), which rely on R1e and R8d.
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// OutputStage.h and Engine.h are included at its top; test_stage.h and
// test_chord.h come first (StageRig, ctChordContext).
#pragma once

//==============================================================================
// A stage with external chords: the context is set before every hop, as the Engine does.
struct ChordStageRig
{
    StageRig rig;
    vm::chord::Context ctx;
    uint32_t serial = 1000;

    explicit ChordStageRig (const char* name, int startRoot = 0, int startMode = 0) : rig (name)
    {
        rig.s.harmonySource = vm::HarmonySource::ExternalChords;
        rig.s.keyRoot = startRoot;
        rig.s.scaleMode = startMode;
        ctx = vm::chord::startKey (startRoot, startMode);
        push();
    }

    void push()
    {
        ctx.serial = ++serial;
        rig.stage.setChord (ctx);
    }

    /** A chord committed by the tracker (not gathering any more). */
    void chord (std::initializer_list<int> notes, int keyTonic = 0)
    {
        ctx = ctChordContext (notes, keyTonic);
        ctx.gathering = false;
        push();
    }

    void gathering (bool on)
    {
        ctx.gathering = on;
        push();
    }

    const Events& hop (Events in = {}) { return rig.hop (in); }
    void hops (int n) { for (int i = 0; i < n; ++i) rig.hop(); }

    /** The notes sounding on one channel (1..16), ascending, as "60 64 67". */
    std::string on (int channel) const
    {
        std::string t;
        for (int k = 0; k < 128; ++k)
            if (rig.sounding[channel - 1][k])
                t += (t.empty() ? "" : " ") + std::to_string (k);
        return t;
    }

    /** Note events on one channel in the last hop, in order. */
    std::string events (int channel) const
    {
        std::string t;
        for (const vm::MidiEvent& e : rig.last)
            if (stIsNote (e) && stChannel (e) == channel)
                t += (t.empty() ? "" : " ") + stKey (e);
        return t;
    }

    bool mirrors() const { return rig.s.triad && (rig.s.mpe || rig.s.triadChannel != rig.s.midiChannel); }

    /** What chord::voices gives for this note and the stage's settings (the oracle for R9b). */
    std::string expected (int note, bool targets) const
    {
        const vm::scale::Voices v = vm::chord::voices (note, ctx, vm::voicingMask (rig.s), rig.s.chordMode, targets, ! mirrors());
        std::vector<int> n (v.notes, v.notes + v.count);
        if (! mirrors())
            n.push_back (note);   // R4f: the played note is the main note on the same channel
        std::sort (n.begin(), n.end());
        std::string t;
        for (int x : n)
            t += (t.empty() ? "" : " ") + std::to_string (x);
        return t;
    }

    bool chordTone (int note) const { return ((ctx.chordMask >> (note % 12)) & 1) != 0; }
    bool hybrid() const { return rig.s.chordMode == vm::ChordMode::HybridA || rig.s.chordMode == vm::ChordMode::HybridB; }
};

inline std::string csList (std::initializer_list<int> notes)
{
    std::string t;
    for (int x : notes)
        t += (t.empty() ? "" : " ") + std::to_string (x);
    return t;
}

//==============================================================================
void chordStage()
{
    {
        vm::OutputStage stage;
        check (stage.revoiceCount() == 0, "no re-voicing before the first chord");
        check (vm::OutputStage::maxEventsFor (0) == 400 && vm::OutputStage::maxEventsFor (10) == 800, "maxEventsFor is 40 n + 400");
    }

    // --- fixed key: "Nur Pentatonik-Toene" (C major: C D E G A), and it wins over keyFilter
    for (int n = 60; n < 72; ++n)
    {
        StageRig rig ("pentaFilter in fixed key");
        rig.s.pentaFilter = true;
        rig.hop ({ noteOn (1, n, 100) });
        const bool allowed = stageExpectAllowed (n, 0, 0, true);
        rig.notes ("C major pentatonic", allowed ? "+1:" + std::to_string (n) : "");
    }
    for (int n = 60; n < 72; ++n)
    {
        StageRig rig ("pentaFilter with keyFilter, D Dorian");
        rig.key (2, 1, false);
        rig.s.pentaFilter = true;
        rig.hop ({ noteOn (1, n, 100) });
        rig.notes ("the minor pentatonic of D wins", stageExpectAllowed (n, 2, 1, true) ? "+1:" + std::to_string (n) : "");
    }
    {   // the design's list: 61, 63, 65 blocked, 64 allowed (and 62, D, is in the pentatonic)
        for (int n : { 61, 63, 65 })
        {
            StageRig rig ("pentaFilter blocks");
            rig.s.pentaFilter = true;
            rig.hop ({ noteOn (1, n, 100) });
            rig.notes ("blocked", "");
        }
    }
    {
        StageRig rig ("pentaFilter + Ton halten");
        rig.s.pentaFilter = true;
        rig.s.pentaSustain = true;
        rig.hop ({ noteOn (1, 60, 100) });
        rig.hop ({ noteOn (1, 65, 100), noteOff (1, 60) });
        rig.notes ("60 -> 65 (F, not pentatonic): held", "");
        check (rig.stage.isHeld(), "%s: expected a hold", rig.where().c_str());
        rig.hop ({ noteOn (1, 66, 100), noteOff (1, 65) });
        rig.soundingNow ("still held", "1:60");
        rig.hop ({ noteOn (1, 62, 100), noteOff (1, 66) });
        rig.notes ("62 ends the hold", "-1:60 +1:62");
    }
    {
        StageRig rig ("pentaFilter without Ton halten");
        rig.s.pentaFilter = true;
        rig.hop ({ noteOn (1, 60, 100) });
        rig.hop ({ noteOn (1, 65, 100), noteOff (1, 60) });
        rig.notes ("60 -> 65 ends the note", "-1:60");
    }
    {   // R5a: switching pentaFilter mid-note ends a note it no longer allows
        StageRig rig ("pentaFilter switched on mid-note");
        rig.hop ({ noteOn (1, 65, 100) });
        rig.s.pentaFilter = true;
        rig.hop();
        rig.notes ("F is not pentatonic", "-1:65");
    }

    // --- R9a: the filter follows the chord scale, or the chord's pentatonic
    {
        struct F { std::initializer_list<int> chord; bool penta; std::initializer_list<int> allowed; std::initializer_list<int> blocked; };
        const F cases[] = {
            { { cA, cC, cE }, false, { 60, 62, 64, 65, 67, 69, 71 }, { 61, 63, 66, 68, 70 } },       // A Aeolian
            { { cD, cGb, cA, cC }, false, { 60, 62, 64, 66, 67, 69, 71 }, { 61, 63, 65, 68, 70 } },  // D Mixolydian
            { { cA, cDb, cE }, false, { 61, 62, 64, 65, 67, 69, 71 }, { 60, 63, 66, 68, 70 } },      // A Mixolydian b13
            { { cC, cE, cG }, true, { 60, 62, 64, 67, 69 }, { 61, 63, 65, 66, 68, 70, 71 } },        // C D E G A
            { { cG, cB, cD, cF }, true, { 62, 64, 67, 69, 71 }, { 60, 61, 63, 65, 66, 68, 70 } },     // G A B D E
        };
        for (const F& f : cases)
        {
            for (int pass = 0; pass < 2; ++pass)
                for (int n : (pass == 0 ? f.allowed : f.blocked))
                {
                    ChordStageRig c ("R9a filter");
                    (f.penta ? c.rig.s.pentaFilter : c.rig.s.keyFilter) = true;
                    c.chord (f.chord);
                    c.hop ({ noteOn (1, n, 100) });
                    c.rig.notes (ctScale (c.ctx).c_str(), pass == 0 ? "+1:" + std::to_string (n) : "");
                }
        }
        for (int n : { 60, 61, 62, 65, 66 })
        {   // before the first chord: the start key (D major)
            ChordStageRig c ("R9a start key", cD, 0);
            c.rig.s.keyFilter = true;
            c.hop ({ noteOn (1, n, 100) });
            c.rig.notes ("D major before any chord", n == 61 || n == 62 || n == 66 ? "+1:" + std::to_string (n) : "");
        }
    }

    // --- R9c: a chord change does not cut a bowed note; the filter decides at note starts only
    {
        ChordStageRig c ("chord change under a bowed note");
        c.rig.s.keyFilter = true;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 60, 100) });
        c.chord ({ cA, cDb, cE });   // A Mixolydian b13: no C
        c.hop();
        c.rig.notes ("C carries on under A", "");
        c.rig.soundingNow ("C carries on", "1:60");
        c.hop ({ noteOn (1, 60, 90), noteOff (1, 60) });
        c.rig.notes ("a new C under A is not allowed", "-1:60");
    }
    {   // a held note the new chord does not allow ends; the tracker's note slides in after 30 ms (R3)
        ChordStageRig c ("held note and a chord change");
        c.rig.s.keyFilter = true;
        c.rig.s.pentaSustain = true;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 60, 100) });
        c.hop ({ noteOn (1, 61, 100), noteOff (1, 60) });
        check (c.rig.stage.isHeld(), "%s: held", c.rig.where().c_str());
        c.chord ({ cA, cDb, cE });   // C is not in A Mixolydian b13, C# is
        c.hop();
        c.rig.notes ("the held C ends at the chord change", "-1:60");
        int startedAfter = -1;
        for (int h = 1; h < 40 && startedAfter < 0; ++h)
        {
            c.hop();
            if (c.events (1) == "+1:61")
                startedAfter = h;
        }
        // R3 counts the change hop as the first of its 30 ms (lround (0.030 * 750) = 23 hops)
        const int settle = (int) std::lround (0.030 * 750.0);
        check (startedAfter == settle - 1, "%s: the blocked C# started %d hops after the chord change, expected %d (30 ms, R3)",
               c.rig.where().c_str(), startedAfter, settle - 1);
    }
    {   // a held note the new chord allows stays held
        ChordStageRig c ("held note stays");
        c.rig.s.keyFilter = true;
        c.rig.s.pentaSustain = true;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 64, 100) });
        c.hop ({ noteOn (1, 61, 100), noteOff (1, 64) });
        c.chord ({ cA, cC, cE });
        c.hop();
        c.rig.notes ("E is in A Aeolian", "");
        check (c.rig.stage.isHeld() && c.rig.stage.note() == 64, "%s: E still held", c.rig.where().c_str());
    }

    // --- R9b: the voices of every chord mode, own channel, shared channel and MPE
    for (int mode = 0; mode < 4; ++mode)
    {
        for (int config = 0; config < 3; ++config)
        {
            for (int n : { 60, 62, 64, 65, 67, 71 })
            {
                ChordStageRig c ("R9b voices");
                c.rig.s.triad = true;
                c.rig.s.voicing = 1;   // seventh chord: four voices
                c.rig.s.chordMode = (vm::ChordMode) mode;
                c.rig.s.triadChannel = config == 1 ? 1 : 2;
                c.rig.s.mpe = config == 2;
                c.chord ({ cG, cB, cD, cF });
                c.hop ({ noteOn (1, n, 100) });
                const std::string want = c.expected (n, c.hybrid() && c.chordTone (n));
                const std::string found = c.on (c.rig.s.triadChannel);
                check (found == want, "R9b: mode %d, %s, G7, note %d: harmony %s, expected %s (output %s)", mode,
                       config == 0 ? "own channel" : (config == 1 ? "shared channel" : "mpe"), n, found.c_str(), want.c_str(),
                       stList (c.rig.last).c_str());
                if (config == 2)
                    check (c.rig.countOn (1) == 0 && c.rig.stage.note() == n, "R9b mpe: the main note is on a member channel");
            }
        }
    }

    // --- R9c/d: C -> F under a sustained C: only the changed voices, offs before ons; ringing harmony ends
    {
        ChordStageRig c ("re-voicing C -> F");
        c.rig.s.triad = true;
        c.rig.s.chordMode = vm::ChordMode::HybridA;
        c.rig.s.overlapMs = 200.0f;
        c.chord ({ cC, cE, cG });
        TrackerSim t;
        Events in;
        t.start (in, 62, 100, 8192);
        c.hop (in);
        check (c.on (2) == "62 65 69", "%s: D over C (not a chord tone): D F A, found %s", c.rig.where().c_str(), c.on (2).c_str());
        c.hops (40);   // 2.2: longer than 50 ms, so it rings on (R8g)
        in.clear();
        t.change (in, 60, 100, 8192);
        c.hop (in);
        check (c.on (2) == "60 62 64 65 67 69", "%s: legato to C: the old voices ring on (overlap), found %s", c.rig.where().c_str(), c.on (2).c_str());
        c.hops (5);
        const uint32_t before = c.rig.stage.revoiceCount();
        c.chord ({ cF, cA, cC });
        c.hop();
        const std::string ev = c.events (2);
        check (c.on (2) == "60 65 69", "%s: after the change to F: C F A, found %s", c.rig.where().c_str(), c.on (2).c_str());
        check (c.events (1).empty(), "%s: nothing on the main channel, found %s", c.rig.where().c_str(), c.events (1).c_str());
        check (ev.find ("2:60") == std::string::npos, "%s: the common voice C was touched: %s", c.rig.where().c_str(), ev.c_str());
        check (ev.find ("-2:62") != std::string::npos, "%s: the ringing D of the old harmony did not end at the chord change: %s",
               c.rig.where().c_str(), ev.c_str());
        const size_t lastOff = ev.rfind ('-'), firstOn = ev.find ('+');
        check (firstOn != std::string::npos && lastOff < firstOn, "%s: note-offs before note-ons: %s", c.rig.where().c_str(), ev.c_str());
        check (stCount (c.rig.last, "+2:65") == 1 && stCount (c.rig.last, "+2:69") == 1 && stCount (c.rig.last, "-2:64") == 1
                   && stCount (c.rig.last, "-2:67") == 1,
               "%s: E G off, F A on: %s", c.rig.where().c_str(), stList (c.rig.last).c_str());
        check (c.rig.stage.revoiceCount() == before + 1, "%s: revoiceCount +1, found +%u", c.rig.where().c_str(), c.rig.stage.revoiceCount() - before);
        for (const vm::MidiEvent& e : c.rig.last)
            check (! stIsBend (e) && ! stIsCc (e), "%s: no bend or controller is resent: %s", c.rig.where().c_str(), stList (c.rig.last).c_str());
        c.chord ({ cC, cF, cA });   // F over C: the same chord tones and scale, a new serial
        c.hop();
        check (c.rig.last.empty() && c.rig.stage.revoiceCount() == before + 1, "%s: F -> F/C is no chord change: %s",
               c.rig.where().c_str(), stList (c.rig.last).c_str());
    }
    {   // only `gathering` changing is no chord change: the ringing harmony and the count stay
        ChordStageRig c ("keys being struck are no chord change");
        c.rig.s.triad = true;
        c.rig.s.overlapMs = 300.0f;
        c.chord ({ cC, cE, cG });
        TrackerSim t;
        Events in;
        t.start (in, 62, 100, 8192);
        c.hop (in);
        in.clear();
        t.change (in, 60, 100, 8192);
        c.hop (in);
        c.gathering (true);
        c.hop();
        check (c.events (2).empty(), "%s: gathering began, the ringing voices were cut: %s", c.rig.where().c_str(), c.events (2).c_str());
    }
    {   // a shared channel (R4f): ringing notes there ring out, the voices still change
        ChordStageRig c ("re-voicing on a shared channel");
        c.rig.s.triad = true;
        c.rig.s.triadChannel = 1;
        c.rig.s.chordMode = vm::ChordMode::HybridA;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 60, 100) });
        check (c.on (1) == "60 64 67", "%s: C E G on channel 1, found %s", c.rig.where().c_str(), c.on (1).c_str());
        c.chord ({ cF, cA, cC });
        c.hop();
        check (c.on (1) == "60 65 69", "%s: C F A on channel 1, found %s", c.rig.where().c_str(), c.on (1).c_str());
        check (c.rig.stage.note() == 60 && c.rig.sounding[0][60], "%s: the main note carries on", c.rig.where().c_str());
    }

    // --- Hybrid A: decided at the note start, no change while the root stays
    {
        ChordStageRig c ("Hybrid A");
        c.rig.s.triad = true;
        c.rig.s.chordMode = vm::ChordMode::HybridA;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 64, 100) });
        check (c.on (2) == "64 67 72", "%s: E (chord tone): E G C, found %s", c.rig.where().c_str(), c.on (2).c_str());
        bool quiet = true;
        for (int h = 0; h < 1500; ++h)
        {
            c.hop();
            quiet = quiet && c.events (2).empty();
        }
        check (quiet, "%s: harmony events while E stayed for 2 s", c.rig.where().c_str());
        c.hop ({ noteOn (1, 62, 100), noteOff (1, 64) });
        check (c.on (2) == "62 65 69", "%s: D (not a chord tone): D F A, found %s", c.rig.where().c_str(), c.on (2).c_str());
        quiet = true;
        for (int h = 0; h < 1500; ++h)
        {
            c.hop();
            quiet = quiet && c.events (2).empty();
        }
        check (quiet, "%s: Hybrid A never snaps a held non-chord tone", c.rig.where().c_str());
    }

    // --- Hybrid B: a non-chord tone that stays snaps once, after hybridLockMs
    for (const float lockMs : { 330.0f, 150.0f, 1000.0f })
    {
        const int lockHops = (int) std::lround (lockMs * 0.001 * 750.0);
        ChordStageRig c ("Hybrid B");
        c.rig.s.triad = true;
        c.rig.s.chordMode = vm::ChordMode::HybridB;
        c.rig.s.hybridLockMs = lockMs;
        c.chord ({ cC, cE, cG });
        const uint32_t before = c.rig.stage.revoiceCount();
        c.hop ({ noteOn (1, 62, 100) });
        check (c.on (2) == "62 65 69", "%s: D over C starts in the scale: D F A, found %s", c.rig.where().c_str(), c.on (2).c_str());
        int snapped = -1, events = 0;
        for (int h = 1; h <= 1500; ++h)
        {
            c.hop();
            if (! c.events (2).empty())
            {
                ++events;
                if (snapped < 0)
                    snapped = h;
            }
        }
        check (snapped == lockHops && events == 1, "Hybrid B %.0f ms: snapped %d hops after the start (expected %d), %d hops with harmony events",
               (double) lockMs, snapped, lockHops, events);
        check (c.on (2) == "62 64 67" && c.rig.stage.revoiceCount() == before + 1, "Hybrid B %.0f ms: D E G after the lock, found %s",
               (double) lockMs, c.on (2).c_str());
    }
    {
        ChordStageRig c ("Hybrid B on a chord tone");
        c.rig.s.triad = true;
        c.rig.s.chordMode = vm::ChordMode::HybridB;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 64, 100) });
        bool quiet = true;
        for (int h = 0; h < 1500; ++h)
        {
            c.hop();
            quiet = quiet && c.events (2).empty();
        }
        check (quiet && c.on (2) == "64 67 72", "%s: a chord tone never snaps again: %s", c.rig.where().c_str(), c.on (2).c_str());
    }
    {   // R4c: the harmony moves to a new root - the count starts again there
        ChordStageRig c ("Hybrid B and R4c");
        c.rig.s.triad = true;
        c.rig.s.chordMode = vm::ChordMode::HybridB;
        c.rig.s.bendRangeSemis = 12.0f;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 62, 100) });
        c.hops (100);
        c.hop ({ bend (1, bendValue (3.0, 12.0)) });   // D bent up to F, not a chord tone either
        int exchange = -1, snapped = -1;
        for (int h = 1; h <= 600; ++h)
        {
            c.hop();
            const std::string ev = c.events (2);
            if (exchange < 0 && ev.find ("+2:65") != std::string::npos)
                exchange = h;
            else if (exchange >= 0 && snapped < 0 && ! ev.empty())
                snapped = h;
        }
        check (exchange > 0 && snapped - exchange == 248, "%s: exchange %d, snap %d hops after it (expected 248)", c.rig.where().c_str(),
               exchange, snapped - exchange);
    }
    {   // a new chord decides again and starts the count again
        ChordStageRig c ("Hybrid B and a chord change");
        c.rig.s.triad = true;
        c.rig.s.chordMode = vm::ChordMode::HybridB;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 62, 100) });
        c.hops (100);
        c.chord ({ cA, cC, cE });   // D in A Aeolian: still D F A
        c.hop();
        check (c.events (2).empty(), "%s: Am gives the same voices: %s", c.rig.where().c_str(), c.events (2).c_str());
        int snapped = -1;
        for (int h = 1; h <= 400 && snapped < 0; ++h)
        {
            c.hop();
            if (! c.events (2).empty())
                snapped = h;
        }
        check (snapped == 248, "%s: snapped %d hops after the chord change, expected 248", c.rig.where().c_str(), snapped);
        check (c.on (2) == "62 64 69", "%s: D onto the chord tones of Am: D E A, found %s", c.rig.where().c_str(), c.on (2).c_str());
    }

    // --- R9e: a harmony that starts while keys are being struck waits for the chord
    {
        ChordStageRig c ("harmony waits for the chord");
        c.rig.s.triad = true;
        c.rig.s.chordMode = vm::ChordMode::HybridA;
        c.chord ({ cC, cE, cG });
        c.gathering (true);
        c.hop ({ noteOn (1, 69, 100) });
        c.rig.notes ("the main note at once, no harmony", "+1:69");
        check (c.rig.stage.harmonyRoot() == -1 && c.rig.stage.triadCount() == 0, "%s: harmony while waiting", c.rig.where().c_str());
        for (int h = 0; h < 10; ++h)
        {
            c.hop();
            check (c.events (2).empty(), "%s: harmony before the chord", c.rig.where().c_str());
        }
        c.chord ({ cF, cA, cC });
        c.hop();
        check (c.on (2) == "69 72 77", "%s: the harmony starts with the new chord F (A C F), found %s (output %s)", c.rig.where().c_str(),
               c.on (2).c_str(), stList (c.rig.last).c_str());
    }
    {
        ChordStageRig c ("note ends while waiting");
        c.rig.s.triad = true;
        c.gathering (true);
        c.hop ({ noteOn (1, 69, 100) });
        c.hop ({ noteOff (1, 69) });
        c.chord ({ cF, cA, cC });
        c.hop();
        c.hops (5);
        check (c.on (2).empty() && c.rig.countAll() == 0, "%s: nothing starts: %s", c.rig.where().c_str(), c.rig.soundingText().c_str());
    }
    {   // the chord comes in the very hop the note ends: no harmony at all, not even for one hop
        ChordStageRig c ("chord and note end in one hop");
        c.rig.s.triad = true;
        c.gathering (true);
        c.hop ({ noteOn (1, 69, 100) });
        c.chord ({ cF, cA, cC });
        c.hop ({ noteOff (1, 69) });
        check (c.events (2).empty() && c.rig.countAll() == 0, "%s: a harmony blip: %s", c.rig.where().c_str(), stList (c.rig.last).c_str());
    }
    {
        ChordStageRig c ("harmony switched off while waiting");
        c.rig.s.triad = true;
        c.gathering (true);
        c.hop ({ noteOn (1, 69, 100) });
        c.rig.s.triad = false;
        c.hop();
        c.chord ({ cF, cA, cC });
        c.hop();
        c.hops (5);
        check (c.on (2).empty() && c.rig.countAll() == 1, "%s: no harmony after the chord: %s", c.rig.where().c_str(), c.rig.soundingText().c_str());
    }
    {
        ChordStageRig c ("harmony channel changed while waiting");
        c.rig.s.triad = true;
        c.gathering (true);
        c.hop ({ noteOn (1, 69, 100) });
        c.rig.s.triadChannel = 3;
        c.hop();
        check (c.rig.countOn (3) == 0, "%s: still waiting on the new channel", c.rig.where().c_str());
        c.chord ({ cF, cA, cC });
        c.hop();
        check (c.on (2).empty() && ! c.on (3).empty(), "%s: the harmony starts on channel 3 after the chord: %s", c.rig.where().c_str(),
               c.rig.soundingText().c_str());
    }
    {
        ChordStageRig c ("source switched to Feste Tonart while waiting");
        c.rig.s.triad = true;
        c.gathering (true);
        c.hop ({ noteOn (1, 69, 100) });
        c.rig.s.harmonySource = vm::HarmonySource::FixedKey;
        c.hop();
        check (c.on (2) == "69 72 76", "%s: fixed key C: A C E at once, found %s", c.rig.where().c_str(), c.on (2).c_str());
    }
    {
        ChordStageRig c ("main channel changed while waiting");
        c.rig.s.triad = true;
        TrackerSim t;
        Events in;
        c.gathering (true);
        t.start (in, 69, 100, 8192);
        c.hop (in);
        in.clear();
        t.moveChannel (in, 3);
        c.rig.s.midiChannel = 3;
        c.hop (in);
        c.chord ({ cF, cA, cC });
        c.hop();
        c.hops (3);
        check (c.rig.countAll() == 0, "%s: nothing sounds: %s", c.rig.where().c_str(), c.rig.soundingText().c_str());
    }
    {   // fixed key: the context is ignored, nothing waits
        StageRig rig ("fixed key does not wait");
        rig.s.triad = true;
        vm::chord::Context g = vm::chord::startKey (0, 0);
        g.gathering = true;
        g.serial = 7;
        rig.stage.setChord (g);
        rig.hop ({ noteOn (1, 69, 100) });
        check (rig.countOn (2) == 3, "%s: the harmony starts at once with Feste Tonart", rig.where().c_str());
    }

    // --- R7: a frozen harmony stays through chord changes; unfrozen it plays the chord of now
    {
        ChordStageRig c ("freeze and a chord change");
        c.rig.s.triad = true;
        c.rig.s.chordMode = vm::ChordMode::HybridA;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 64, 100) });
        c.rig.s.freezeHarmony = true;
        c.hop();
        c.chord ({ cF, cA, cC });
        c.hop();
        check (c.rig.last.empty() && c.on (2) == "64 67 72", "%s: nothing sent while frozen: %s", c.rig.where().c_str(), stList (c.rig.last).c_str());
        c.rig.s.freezeSolo = true;
        c.hop();
        c.chord ({ cG, cB, cD });
        c.hop ({ noteOn (1, 67, 100), noteOff (1, 64) });
        check (c.rig.last.empty(), "%s: both tracks frozen, a new note and chord send nothing: %s", c.rig.where().c_str(), stList (c.rig.last).c_str());
        c.rig.s.freezeSolo = false;
        c.rig.s.freezeHarmony = false;
        c.hop();
        const std::string want = c.expected (67, true);   // G is a chord tone of G
        check (c.on (2) == want && c.on (1) == "67", "%s: unfrozen: G with the voices of G (%s), found %s / %s", c.rig.where().c_str(),
               want.c_str(), c.on (1).c_str(), c.on (2).c_str());
    }

    // --- R5: switching the source or the chord mode mid-note exchanges the voices only if they differ
    {
        StageRig rig ("source switched mid-note");
        rig.s.triad = true;
        vm::chord::Context x = ctChordContext ({ cC, cE, cG });
        x.serial = 5;
        rig.stage.setChord (x);
        rig.hop ({ noteOn (1, 64, 100) });
        check (rig.countOn (2) == 3, "fixed key: E G B");
        rig.s.harmonySource = vm::HarmonySource::ExternalChords;
        rig.s.chordMode = vm::ChordMode::Diatonic;
        rig.hop();
        check (stNoteKeys (rig.last).empty(), "%s: C Ionian gives the same E G B: nothing sent, found %s", rig.where().c_str(), stList (rig.last).c_str());
        rig.s.chordMode = vm::ChordMode::HybridA;
        rig.hop();
        check (rig.sounding[1][72] && ! rig.sounding[1][71] && rig.countOn (2) == 3, "%s: Hybrid A: E G C, found %s", rig.where().c_str(),
               rig.soundingText().c_str());
        rig.s.chordMode = vm::ChordMode::HybridB;
        rig.hop();
        check (stNoteKeys (rig.last).empty(), "%s: Hybrid B on a chord tone: the same voices, found %s", rig.where().c_str(), stList (rig.last).c_str());
        rig.s.harmonySource = vm::HarmonySource::FixedKey;
        rig.hop();
        check (rig.sounding[1][71] && ! rig.sounding[1][72], "%s: back to the fixed key: E G B, found %s", rig.where().c_str(), rig.soundingText().c_str());
        check (rig.stage.note() == 64 && rig.sounding[0][64], "%s: the main note carried on", rig.where().c_str());
    }

    // --- the bow changes the camera adds (NoteTracker B3/B4): note-off and note-on in one hop
    for (int variant = 0; variant < 4; ++variant)
    {
        const char* names[] = { "plain", "release and overlap", "mpe", "release, overlap and mpe" };
        StageRig rig ("bow change in one hop");
        rig.s.triad = true;
        rig.s.releaseMs = variant == 1 || variant == 3 ? 200.0f : 0.0f;
        rig.s.overlapMs = variant == 1 || variant == 3 ? 150.0f : 0.0f;
        rig.s.mpe = variant >= 2;
        rig.hop ({ bend (1, 8192), cc (1, 11, 90), noteOn (1, 60, 100) });
        // B3: the same note again
        rig.hop ({ noteOff (1, 60), bend (1, 8300), cc (1, 11, 100), noteOn (1, 60, 110) });
        check (rig.stage.note() == 60 && rig.countAll() >= 1, "%s, %s: B3: the note sounds again", rig.where().c_str(), names[variant]);
        if (! rig.s.mpe)
        {
            const int off = stFind (rig.last, "-1:60"), on = stFind (rig.last, "+1:60");
            check (off >= 0 && on > off, "%s, %s: B3: note-off before the new note-on (R1e, R8d): %s", rig.where().c_str(), names[variant],
                   stList (rig.last).c_str());
        }
        // B4: a new note
        rig.hop ({ noteOff (1, 60), bend (1, 8192), noteOn (1, 62, 100) });
        check (rig.stage.note() == 62, "%s, %s: B4: the new note sounds", rig.where().c_str(), names[variant]);
        for (int h = 0; h < 400; ++h)
            rig.hop();
        rig.hop ({ noteOff (1, 62) });
        for (int h = 0; h < 400; ++h)
            rig.hop();
        rig.soundingNow (names[variant], "");
    }
    {   // B3/B4 with a held note (R1c)
        StageRig rig ("bow change and a held note");
        rig.key (0, 0, false, true);
        rig.hop ({ noteOn (1, 60, 100) });
        rig.hop ({ noteOn (1, 61, 100), noteOff (1, 60) });
        rig.hop ({ noteOff (1, 61), noteOn (1, 61, 100) });
        rig.soundingNow ("B3 on a foreign note: the held C stays", "1:60");
        rig.hop ({ noteOff (1, 61), noteOn (1, 62, 100) });
        rig.notes ("B4 to D ends the hold first", "-1:60 +1:62");
    }
    {   // B3 while a chord is being struck: the harmony starts again after the chord
        ChordStageRig c ("B3 while gathering");
        c.rig.s.triad = true;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 64, 100) });
        c.gathering (true);
        c.hop ({ noteOff (1, 64), noteOn (1, 64, 110) });
        check (c.on (2).empty() && c.on (1) == "64", "%s: re-struck, the harmony waits: %s", c.rig.where().c_str(), c.rig.soundingText().c_str());
        c.chord ({ cA, cC, cE });
        c.hop();
        check (c.on (2) == c.expected (64, c.chordTone (64)), "%s: after the chord: %s, expected %s", c.rig.where().c_str(), c.on (2).c_str(),
               c.expected (64, c.chordTone (64)).c_str());
    }
    {   // B4 and a chord change in the same hop
        ChordStageRig c ("B4 and a chord change");
        c.rig.s.triad = true;
        c.rig.s.chordMode = vm::ChordMode::HybridA;
        c.chord ({ cC, cE, cG });
        c.hop ({ noteOn (1, 64, 100) });
        c.chord ({ cF, cA, cC });
        c.hop ({ noteOff (1, 64), noteOn (1, 65, 100) });
        check (c.on (1) == "65" && c.on (2) == c.expected (65, true), "%s: F with F's voices %s, found %s / %s", c.rig.where().c_str(),
               c.expected (65, true).c_str(), c.on (1).c_str(), c.on (2).c_str());
    }
}

//==============================================================================
// Random stress with chords (like stage random 3): random contexts, settings and tracker events,
// and a chord being struck at many note starts.
void chordStageRandom()
{
    std::mt19937 rng (2111);
    auto pick = [&rng] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };

    std::vector<vm::chord::Context> pool = { vm::chord::startKey (0, 0), vm::chord::startKey (9, 5), vm::chord::keyOnly (7) };
    while (pool.size() < 80)
    {
        uint16_t pcs = 0;
        const int notes = pick (2, 5);
        while (vm::chord::count (pcs) < notes)
            pcs = (uint16_t) (pcs | vm::chord::pcBit (pick (0, 11)));
        int bass = 0;
        while (((pcs >> bass) & 1) == 0)
            ++bass;
        const int key = pick (0, 11);
        const vm::chord::Chord c = vm::chord::recognise (pcs, bass, vm::chord::collection (key), vm::chord::Chord());
        if (! c.valid())
            continue;
        vm::chord::Context x = vm::chord::scaleFor (c, key);
        x.active = x.hasChord = true;
        pool.push_back (x);
    }

    int waits = 0, revoices = 0, worst = 0;
    const int startFailures = gFailuresInTest;
    for (int run = 0; run < 6 && gFailuresInTest - startFailures < 20; ++run)
    {
        ChordStageRig c ("chord random");
        c.rig.s.triad = true;
        c.rig.s.chordMode = (vm::ChordMode) pick (0, 3);
        TrackerSim t;
        double semis = 0.0;
        int gatherLeft = 0;

        for (int h = 0; h < 40000 && gFailuresInTest - startFailures < 20; ++h)
        {
            vm::Settings& s = c.rig.s;
            Events in;

            if (pick (0, 300) == 0)
            {
                switch (pick (0, 13))
                {
                    case 0:  s.harmonySource = pick (0, 3) == 0 ? vm::HarmonySource::FixedKey : vm::HarmonySource::ExternalChords; break;
                    case 1:  s.chordMode = (vm::ChordMode) pick (0, 3); break;
                    case 2:  s.keyFilter = pick (0, 2) == 0; break;
                    case 3:  s.pentaFilter = pick (0, 3) == 0; break;
                    case 4:  s.pentaSustain = pick (0, 1) == 0; break;
                    case 5:  s.triad = pick (0, 4) != 0; break;
                    case 6:  s.triadChannel = pick (0, 3) == 0 ? s.midiChannel : pick (1, 6); break;
                    case 7:  s.voicing = pick (0, 12); break;
                    case 8:  s.overlapMs = (float) (pick (0, 2) * 100); s.releaseMs = (float) (pick (0, 2) * 150); break;
                    case 9:  s.freezeHarmony = pick (0, 5) == 0; s.freezeSolo = pick (0, 8) == 0; break;
                    case 10: s.hybridLockMs = (float) pick (150, 1000); break;
                    case 11: s.mpe = pick (0, 6) == 0; break;
                    case 12:
                    {
                        const int ch = pick (1, 3);
                        if (ch != s.midiChannel && ! s.mpe)
                        {
                            t.moveChannel (in, ch);
                            s.midiChannel = ch;
                            semis = 0.0;
                        }
                        break;
                    }
                    default: s.keyRoot = pick (0, 11); s.scaleMode = pick (0, 12); break;
                }
            }

            // the chord keyboard: a strike (gathering for up to 26 hops) then the chord, or a new chord at once
            const bool noteStartComing = t.note < 0 && pick (0, 30) == 0;
            if (gatherLeft > 0)
            {
                if (--gatherLeft == 0)
                {
                    c.ctx = pool[(size_t) pick (0, (int) pool.size() - 1)];
                    c.ctx.gathering = false;
                    c.push();
                }
            }
            else if (noteStartComing || pick (0, 120) == 0)
            {
                c.gathering (true);
                gatherLeft = pick (1, 26);
            }

            const bool chordsOn = s.harmonySource == vm::HarmonySource::ExternalChords;
            const int prevNote = c.rig.stage.note();
            const double range = s.bendRangeSemis;
            const int a = pick (0, 999);
            if (t.note < 0 && (noteStartComing || a < 30))
            {
                semis = (pick (0, 200) - 100) * 0.004;
                t.start (in, pick (55, 80), pick (1, 127), bendValue (semis, range), pick (0, 1) == 0 ? pick (0, 127) : -1);
            }
            else if (t.note >= 0 && a < 25)
            {
                int n = pick (55, 80);
                if (n == t.note)
                    ++n;
                t.change (in, n, pick (1, 127), bendValue (semis, range), pick (0, 1) == 0 ? pick (0, 127) : -1);
            }
            else if (t.note >= 0 && a < 35)
            {   // the camera's bow changes: off and on in one hop, the same note (B3) or a new one (B4)
                const int n = a < 30 ? t.note : pick (55, 80);
                in.push_back (noteOff (t.channel, t.note));
                t.moveBend (in, bendValue (semis, range));
                in.push_back (cc (t.channel, 11, pick (40, 127)));
                in.push_back (cc (t.channel, 1, pick (0, 127)));
                in.push_back (noteOn (t.channel, n, pick (60, 127)));
                t.note = n;
            }
            else if (t.note >= 0 && a < 55)
                t.stop (in);
            else if (a < 400)
            {
                semis = std::max (-range, std::min (range, semis + (pick (0, 200) - 100) * 0.003));
                t.moveBend (in, bendValue (semis, range));
            }
            else if (a < 450)
                in.push_back (cc (t.channel, 11, pick (0, 127)));

            check ((int) in.size() <= vm::Engine::kMaxEventsPerHop, "the tracker shapes stay within kMaxEventsPerHop (%d)", (int) in.size());
            c.rig.level = pick (0, 40) == 0 ? -60.0f : -20.0f - (float) pick (0, 20);
            c.hop (in);
            worst = std::max (worst, (int) c.rig.last.size());

            const vm::OutputStage& st = c.rig.stage;
            const bool newMainNote = st.note() >= 0 && st.note() != prevNote;
            const bool mirror = s.triad && (s.mpe || s.triadChannel != s.midiChannel);

            // R9e: a harmony never starts with a new note while keys are being struck
            if (chordsOn && c.ctx.gathering && newMainNote && s.triad && ! s.freezeHarmony)
            {
                ++waits;
                if (st.harmonyRoot() != -1 || st.triadCount() != 0)
                    check (false, "%s: R9e: harmony started (root %d, %d voices) while keys are struck%s", c.rig.where().c_str(),
                           st.harmonyRoot(), st.triadCount(), ("\n          out: " + stList (c.rig.last)).c_str());
            }
            // ... and once the chord is there (or with the fixed key), a sounding note has its harmony
            if ((! chordsOn || ! c.ctx.gathering) && s.triad && ! s.freezeHarmony && ! s.freezeSolo && st.isSounding() && st.harmonyRoot() < 0)
                check (false, "%s: a note sounds without its harmony (waiting stuck?), source %d, out: %s", c.rig.where().c_str(),
                       (int) s.harmonySource, stList (c.rig.last).c_str());
            // the voices are what chord::voices says for the root and the context (R9b), or a frozen state
            if (chordsOn && mirror && st.harmonyRoot() >= 0 && ! s.freezeHarmony && ! s.freezeSolo && s.chordMode != vm::ChordMode::HybridB)
            {
                const int root = st.harmonyRoot();
                const vm::scale::Voices wantA = vm::chord::voices (root, c.ctx, vm::voicingMask (s), s.chordMode, false, false);
                const vm::scale::Voices wantB = vm::chord::voices (root, c.ctx, vm::voicingMask (s), s.chordMode, true, false);
                std::string found;
                for (int i = 0; i < st.triadCount(); ++i)
                    found += (found.empty() ? "" : " ") + std::to_string (st.triadNote (i));
                if (found != ctVoices (wantA) && found != ctVoices (wantB))
                    check (false, "%s: R9b: voices %s on root %d, expected %s or %s (%s, mode %d)", c.rig.where().c_str(), found.c_str(), root,
                           ctVoices (wantA).c_str(), ctVoices (wantB).c_str(), ctScale (c.ctx).c_str(), (int) s.chordMode);
            }
        }
        revoices += (int) c.rig.stage.revoiceCount();
        c.rig.releaseAll();
        c.rig.soundingNow ("releaseAll at the end", "");
    }
    check (waits > 100 && revoices > 100, "the random run did not reach the rules: %d waits, %d re-voicings", waits, revoices);
    info ("%d harmony starts waited for a chord, %d re-voicings, at most %d events in one hop", waits, revoices, worst);
}

//==============================================================================
// The engine follows the keyboard: the violin plays A4 for 2 s, the keyboard strikes C at 0.2 s and F at 1.0 s.
// Until the engine advances the chord tracker per hop (WP2), the same order is driven here by hand.
void chordEngine()
{
    vm::Settings s = baseSettings();
    s.harmonySource = vm::HarmonySource::ExternalChords;
    s.chordMode = vm::ChordMode::HybridA;
    s.triad = true;
    s.triadChannel = 2;

    const auto keyEvent = [] (int status, int note, int velocity) {
        vm::MidiEvent e;
        e.size = 3;
        e.bytes[0] = (uint8_t) status;
        e.bytes[1] = (uint8_t) note;
        e.bytes[2] = (uint8_t) velocity;
        return e;
    };

    // --- the stage and the tracker driven hop by hop in the engine's order (chords.md 2, critique 2.5)
    {
        vm::ChordTracker tracker;
        tracker.prepare (750.0);
        StageRig rig ("engine order, by hand");
        rig.s = s;
        std::vector<std::pair<int, vm::MidiEvent>> keys;   // hop, message
        const int cKeys[3] = { 48, 52, 55 }, fKeys[3] = { 41, 45, 48 };   // C3 E3 G3, then F2 A2 C3
        for (int k = 0; k < 3; ++k)
        {
            keys.push_back ({ 150 + 3 * k, keyEvent (0x90, cKeys[k], 90) });
            keys.push_back ({ 740, keyEvent (0x80, cKeys[k], 0) });
            keys.push_back ({ 750 + 3 * k, keyEvent (0x90, fKeys[k], 90) });
        }
        std::string harmony;
        int revoiceHops = 0, firstVoices = -1;
        uint32_t lastRevoices = 0;
        for (int h = 0; h < 1700; ++h)
        {
            for (const auto& k : keys)
                if (k.first == h)
                    tracker.midi (k.second);
            if (h == 1580)
                for (int k : fKeys)
                    tracker.midi (keyEvent (0x80, k, 0));
            if (h == 1590 || h == 1597 || h == 1605 || h == 1612)   // G B D F, 10 ms apart: never quiet
                tracker.midi (keyEvent (0x90, h == 1590 ? 43 : (h == 1597 ? 47 : (h == 1605 ? 50 : 53)), 90));
            tracker.advance (vm::ChordTracker::configFor (rig.s));
            rig.stage.setChord (tracker.context());

            Events in;
            if (h == 75 || h == 1591)
                in.push_back (noteOn (1, 69, 100));
            if (h == 1500)
                in.push_back (noteOff (1, 69));
            rig.hop (in);
            if (rig.stage.revoiceCount() != lastRevoices)
                ++revoiceHops;
            lastRevoices = rig.stage.revoiceCount();

            for (const vm::MidiEvent& e : rig.last)
                if (stIsNote (e) && stChannel (e) == 2)
                    harmony += std::to_string (h) + stKey (e) + " ";
            if (h == 1591)
                check (rig.countOn (2) == 0 && rig.stage.harmonyRoot() == -1, "by hand: A4 starts while G7 is struck: its harmony waits");
            if (firstVoices < 0 && h >= 1591 && rig.countOn (2) > 0)
                firstVoices = h;
        }
        const std::string expected = "75+2:69 75+2:72 75+2:76 765-2:76 765+2:77 1500-2:69 1500-2:72 1500-2:77 1616+2:69 1616+2:72 1616+2:76 ";
        check (harmony == expected, "by hand: harmony\n          found    %s\n          expected %s", harmony.c_str(), expected.c_str());
        check (revoiceHops == 1, "by hand: re-voiced in %d hops, expected 1 (C -> F)", revoiceHops);
        check (firstVoices == 1616 && firstVoices - 1590 <= 26, "by hand: the waiting harmony started at hop %d, expected 1616 (35 ms after the first key)",
               firstVoices);
        rig.releaseAll();
        rig.soundingNow ("by hand: releaseAll", "");
    }

    // --- the real engine, once it advances the chord tracker
    Synth synth (48000.0, 2101);
    const Signal sig = synth.render ({ rest (0.1), tone (69.0, 2.0, -20.0, 0.02), rest (0.2) }, Timbre());
    vm::Engine engine;
    engine.prepare (sig.sampleRate);
    vm::Settings es = s;
    es.audioHarmony = true;
    vm::MidiEventList out;
    out.reserve (4096);
    std::vector<float> left (64), right (64);
    std::vector<std::pair<long long, vm::MidiEvent>> events;
    int revoiceHops = 0;
    bool hooked = false;
    bool sentC = false, sentF = false;
    const long long total = (long long) sig.samples.size();
    for (long long pos = 0; pos + 64 <= total; pos += 64)
    {
        const double t = (double) pos / sig.sampleRate;
        if (! sentC && t >= 0.2)
        {
            const vm::MidiEvent c[] = { keyEvent (0x90, 48, 90), keyEvent (0x90, 52, 90), keyEvent (0x90, 55, 90) };
            engine.chordInput (c, 3);
            sentC = true;
        }
        if (! sentF && t >= 1.0)
        {
            const vm::MidiEvent f[] = { keyEvent (0x80, 48, 0), keyEvent (0x80, 52, 0), keyEvent (0x80, 55, 0),
                                        keyEvent (0x90, 41, 90), keyEvent (0x90, 45, 90), keyEvent (0x90, 48, 90) };
            engine.chordInput (f, 6);
            sentF = true;
        }
        out.clear();
        engine.process (sig.samples.data() + pos, 64, es, out, left.data(), right.data());
        for (const vm::MidiEvent& e : out)
            events.push_back ({ pos + e.sampleOffset, e });
        revoiceHops += engine.harmonizerFrame().revoice ? 1 : 0;
        if (t > 0.3 && engine.chordTracker().context().active)
            hooked = true;
    }

    if (! hooked)
    {
        info ("the engine does not advance the chord tracker yet (WP2's hook): only the stage and tracker were checked");
        return;
    }

    std::string first, second;
    for (const auto& e : events)
    {
        if (! stIsNote (e.second) || stChannel (e.second) != 2)
            continue;
        const double t = (double) e.first / sig.sampleRate;
        (t < 1.0 ? first : second) += stKey (e.second) + " ";
    }
    check (first == "+2:69 +2:72 +2:76 ", "engine: A4 before F: A C E on channel 2, found %s", first.c_str());
    check (second.rfind ("-2:76 +2:77 ", 0) == 0, "engine: at F only E -> F changes, found %s", second.c_str());
    check (revoiceHops == 1, "engine: harmonizerFrame().revoice in %d hops, expected exactly 1", revoiceHops);
    const vm::chord::Context& x = engine.chordTracker().context();
    check (x.hasChord && x.chord.root == 5 && x.chord.quality == vm::chord::Quality::Major, "engine: the chord at the end is F, found %s",
           ctName (x.chord).c_str());
}
