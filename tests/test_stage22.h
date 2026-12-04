// ViolinMIDI - tests for the output stage of 2.2: the harmony channel is never
// bent (R4e), the root switch and the double-string voicing filter (R4h), the
// glissando lock (R4g with the GlissDetector), no ringing on for short notes
// (R8g) and the second note of the double-string beta (R10). Rule numbers refer
// to core/OutputStage.h and core/GlissDetector.h.
//
// Included by test_main.cpp after test_stage3.h, inside the same anonymous
// namespace; uses StageRig and the helpers of test_stage.h and test_stage2.h.
#pragma once

//==============================================================================
// Helpers.

/** The violinist's set-up: the main voice on channel 15, the harmony on 16, triad, C major diatonic. */
inline StageRig s22Rig (const char* name)
{
    StageRig rig (name);
    rig.s.midiChannel = 15;
    rig.s.triad = true;
    rig.s.triadChannel = 16;
    rig.s.bendRangeSemis = 2.0f;
    return rig;
}

/** The notes sounding on `channel` (1..16), ascending: "60 64 67". */
inline std::string s22On (const StageRig& rig, int channel)
{
    std::string t;
    for (int k = 0; k < 128; ++k)
        if (rig.sounding[channel - 1][k])
            t += (t.empty() ? "" : " ") + std::to_string (k);
    return t;
}

inline void s22Expect (const StageRig& rig, const char* what, int channel, const std::string& expected)
{
    const std::string found = s22On (rig, channel);
    check (found == expected, "%s: %s: expected channel %d to sound \"%s\", found \"%s\" (last output: %s)",
           rig.where().c_str(), what, channel, expected.c_str(), found.c_str(), stList (rig.last).c_str());
}

/** Plays the tracker's part from a pitch per hop, as NoteTracker does: Continuous bends
    within the bend range and changes the note (legato) beyond it or at a finger step;
    Quantized changes the note 0.65 semitones away and sends no bend. Also hands the
    stage what the tracker plays (setGlide). */
struct S22Player
{
    StageRig& rig;
    bool quantized = false;
    int note = -1;
    int bend14 = 8192;
    Events lastIn;             // what the tracker sent in the last hop

    explicit S22Player (StageRig& r) : rig (r) {}

    void moveBend (Events& in, double semis)
    {
        if (quantized)
            return;
        const int b = bendValue (semis, rig.s.bendRangeSemis);
        if (b != bend14)
            in.push_back (bend (rig.s.midiChannel, b));
        bend14 = b;
    }

    /** One hop at `pitch`, < 0: the note ends. `step`: a finger change (the pitch jumped).
        `stroke`: a new bow stroke (note-off, then note-on). */
    const Events& hop (double pitch, bool step = false, bool stroke = false)
    {
        const int ch = rig.s.midiChannel;
        Events in;
        if (pitch < 0.0)
        {
            if (note >= 0)
                in.push_back (noteOff (ch, note));
            note = -1;
            rig.stage.setGlide (-1, 0.0f);
            lastIn = in;
            return rig.hop (in);
        }

        const int nearest = (int) std::lround (pitch);
        if (stroke && note >= 0)
        {
            in.push_back (noteOff (ch, note));
            note = -1;
        }

        if (note < 0)
        {
            note = nearest;
            moveBend (in, pitch - note);
            in.push_back (noteOn (ch, note, 100));
        }
        else
        {
            const double away = std::abs (pitch - note);
            const bool change = nearest != note && (quantized ? away > 0.65 : (away > rig.s.bendRangeSemis || step));
            if (change)
            {
                const int oldNote = note;
                note = nearest;
                moveBend (in, pitch - note);
                in.push_back (noteOn (ch, note, 60));
                in.push_back (noteOff (ch, oldNote));
            }
            else
            {
                moveBend (in, pitch - note);
            }
        }
        rig.stage.setGlide (note, (float) pitch);
        lastIn = in;
        return rig.hop (in);
    }
};

//==============================================================================
// 1. R4e: no bend on the harmony channel, also with BendMode::Continuous.
inline void stageNoHarmonyBend()
{
    for (const bool mpe : { false, true })
    {
        StageRig rig = s22Rig (mpe ? "R4e: harmony never bent, mpe" : "R4e: harmony never bent");
        rig.s.mpe = mpe;
        if (mpe)
            rig.s.bendRangeSemis = 48.0f;
        S22Player p (rig);
        int mainBends = 0;
        auto count = [&] {
            for (const vm::MidiEvent& e : rig.last)
            {
                if (stIsBend (e) && stChannel (e) == 16)
                    check (false, "%s: a bend on the harmony channel: %s", rig.where().c_str(), stList (rig.last).c_str());
                else if (stIsBend (e))
                    ++mainBends;
            }
        };

        p.hop (60.3); count();                                      // starts bent: the harmony is not
        for (int i = 0; i < 300; ++i)                              // vibrato
        {
            p.hop (60.0 + 0.3 * std::sin (i * 2.0 * 3.14159265 * 6.0 / 750.0));
            count();
        }
        for (int i = 1; i <= 150; ++i)                              // slide 60 -> 61.8
        {
            p.hop (60.0 + 1.8 * i / 150.0);
            count();
        }
        for (int i = 0; i < 100; ++i)
        {
            p.hop (61.8);
            count();
        }
        check (mainBends > 100, "%s: the main voice is still bent (%d bends)", rig.where().c_str(), mainBends);
        s22Expect (rig, "the harmony moved to D by whole semitones (R4c)", 16, "62 65 69");
        rig.unbent ("harmony channel", 16);
        check (rig.lastBend[15] == -1, "%s: no bend at all on channel 16, found %d", rig.where().c_str(), rig.lastBend[15]);
        p.hop (-1.0);
        rig.releaseAll();
        check (rig.countAll() == 0, "%s: all ended, found %s", rig.where().c_str(), rig.soundingText().c_str());
    }
}

//==============================================================================
// 2. R4h: rootInHarmony, the double-string filter, and no doubled harmony voice.
inline void stageRootInHarmony()
{
    namespace sc = vm::scale;

    {   // the mask the stage uses
        vm::Settings s;
        check (s.rootInHarmony && ! s.doubleString && ! s.glissLock, "defaults: rootInHarmony on, doubleString and glissLock off (2.1 behaviour)");
        check (vm::OutputStage::harmonyMask (s) == vm::voicingMask (s), "defaults: the voicing as it is");
        s.rootInHarmony = false;
        check (vm::OutputStage::harmonyMask (s) == (sc::maskBit (4) | sc::maskBit (7)), "triad without the root: 3 and 5 only");
        s.voicing = sc::kFreeVoicing;
        s.freeVoicing = s2Free ({ -24, -12, 0, 4, 7, 12, 24 });
        s.rootInHarmony = true;
        s.doubleString = true;
        check (vm::OutputStage::harmonyMask (s) == s2Free ({ -24, -12, 0, 12, 24 }), "double-string: octaves and the root");
        s.rootInHarmony = false;
        check (vm::OutputStage::harmonyMask (s) == s2Free ({ -24, -12, 12, 24 }), "double-string without the root: octaves only");
    }

    for (const bool root : { true, false })
    {
        StageRig rig = s22Rig (root ? "R4h: root in harmony on" : "R4h: root in harmony off");
        rig.s.rootInHarmony = root;
        rig.hop ({ noteOn (15, 60, 90) });
        s22Expect (rig, "main voice", 15, "60");
        s22Expect (rig, "harmony: the root also sounds on 16 beside the main voice on 15 (no suppression)", 16, root ? "60 64 67" : "64 67");

        // switched mid-note: the harmony starts again with or without the root (R5b)
        rig.s.rootInHarmony = ! root;
        rig.hop();
        s22Expect (rig, "switched mid-note", 16, root ? "64 67" : "60 64 67");
        s22Expect (rig, "main voice untouched", 15, "60");
        s2Silent (rig, "nothing on the main channel", 15);

        // a legato change and an exchange keep the rule
        rig.hop ({ noteOn (15, 62, 90), noteOff (15, 60) });
        s22Expect (rig, "legato to D", 16, root ? "65 69" : "62 65 69");
        rig.hop ({ noteOff (15, 62) });
        check (rig.countAll() == 0, "%s: all ended, found %s", rig.where().c_str(), rig.soundingText().c_str());
    }

    {   // the voices never repeat a note: both thirds read diatonically are one E (scale::voices dedup)
        StageRig rig = s22Rig ("R4h: no doubled harmony voice");
        rig.s.voicing = sc::kFreeVoicing;
        rig.s.freeVoicing = s2Free ({ -12, 0, 3, 4, 7, 12 });
        rig.hop ({ noteOn (15, 60, 90) });   // R1e in the rig: a second note-on of E would fail
        s22Expect (rig, "C: 48 60 64 67 72, E once", 16, "48 60 64 67 72");
        check (stCount (rig.last, "+16:64") == 1, "%s: E started once, found %s", rig.where().c_str(), stList (rig.last).c_str());
        s22Expect (rig, "the main voice keeps its C", 15, "60");
        const sc::Voices v = sc::voices (60, 0, 0, s2Free ({ 0, 3, 4, 12, 12 }), true);
        check (s2VoicesText (v) == "60 64 72", "scale::voices: duplicates are left out, found %s", s2VoicesText (v).c_str());
    }

    {   // double-string: only octave voices come out, also from a chord voicing
        StageRig rig = s22Rig ("R4h: double-string octaves");
        rig.s.voicing = sc::kFreeVoicing;
        rig.s.freeVoicing = s2Free ({ -12, 0, 4, 7, 12 });
        rig.s.doubleString = true;
        rig.hop ({ noteOn (15, 62, 90) });
        s22Expect (rig, "D: octaves and the root", 16, "50 62 74");
        rig.s.rootInHarmony = false;
        rig.hop();
        s22Expect (rig, "without the root", 16, "50 74");
        rig.s.doubleString = false;
        rig.hop();
        s22Expect (rig, "beta off: the whole voicing again", 16, "50 65 69 74");
        rig.hop ({ noteOff (15, 62) });
        check (rig.countAll() == 0, "%s: all ended, found %s", rig.where().c_str(), rig.soundingText().c_str());
    }
}

//==============================================================================
// 3. The slide detector on its own (GlissDetector G1 - G4).
inline void glissDetector()
{
    const double rate = 750.0;
    auto sine = [] (int i, double depth, double hz) { return depth * std::sin (i * 2.0 * 3.14159265 * hz / 750.0); };

    {   // vibrato, also wide, is never a slide
        for (const double depth : { 0.15, 0.3, 0.45 })
        {
            vm::GlissDetector d;
            d.prepare (rate);
            d.update (60, 60.0f, true);
            bool any = false;
            for (int i = 0; i < 1500; ++i)
            {
                d.update (60, (float) (60.0 + sine (i, depth, 5.5)), false);
                any = any || d.sliding() || d.held();
            }
            check (! any, "vibrato +-%.2f: taken for a slide", depth);
        }
    }

    {   // a slide 60 -> 62 in 200 ms: held from the half-way point on, also once it rests on 62
        vm::GlissDetector d;
        d.prepare (rate);
        d.update (60, 60.0f, true);
        for (int i = 0; i < 100; ++i)
            d.update (60, 60.0f, false);
        int firstHeld = -1;
        for (int i = 1; i <= 150; ++i)
        {
            const float pitch = (float) (60.0 + 2.0 * i / 150.0);
            d.update (pitch < 61.0f ? 60 : 62, pitch, false);
            if (d.held() && firstHeld < 0)
                firstHeld = i;
            check (! d.stepped(), "slide: no hop of it is a step (hop %d)", i);
        }
        const double at = 60.0 + 2.0 * firstHeld / 150.0;
        check (firstHeld > 0 && at > 60.5 && at < 60.56, "slide: held right after the half-way point, found at %.3f", at);
        for (int i = 0; i < 400; ++i)
            d.update (62, (float) (62.0 + sine (i, 0.2, 6.0)), false);
        check (d.held() && ! d.sliding(), "slide: still held while resting on 62 with vibrato (until an attack or a step)");

        // a finger step ends it at once
        d.update (64, 64.0f, false);
        check (d.stepped() && ! d.held() && d.restingNote() == 64, "step: ends the hold, rests on 64 (held %d, rests %d)",
               (int) d.held(), d.restingNote());
        for (int i = 0; i < 100; ++i)
            d.update (64, 64.0f, false);
        check (! d.held(), "step: nothing held afterwards");

        // a slide again, then a new stroke
        for (int i = 1; i <= 60; ++i)
            d.update (64, (float) (64.0 + 1.2 * i / 60.0), false);
        check (d.held(), "second slide: held");
        d.update (65, 65.2f, true);
        check (! d.held() && d.restingNote() == 65, "attack: nothing held, rests on 65");

        // the note ends
        for (int i = 1; i <= 60; ++i)
            d.update (65, (float) (65.0 + 1.2 * i / 60.0), false);
        d.update (-1, 0.0f, false);
        check (! d.held() && ! d.sliding(), "note end: nothing held");
    }

    {   // slow drift (0.6 semitone in a second): no slide
        vm::GlissDetector d;
        d.prepare (rate);
        d.update (60, 60.0f, true);
        bool any = false;
        for (int i = 1; i <= 750; ++i)
        {
            d.update (60, (float) (60.0 + 0.6 * i / 750.0), false);
            any = any || d.held();
        }
        check (! any, "slow drift: taken for a slide");
    }

    {   // a slide back and forth across the boundary without resting: held throughout
        vm::GlissDetector d;
        d.prepare (rate);
        d.update (60, 60.0f, true);
        for (int i = 1; i <= 100; ++i)
            d.update (60, (float) (60.0 + 0.9 * i / 100.0), false);
        check (d.held(), "slide up 0.9 in 133 ms: held");
        for (int i = 1; i <= 100; ++i)
            d.update (60, (float) (60.9 - 0.9 * i / 100.0), false);
        check (d.held(), "back down without an attack or a step: still held");
    }
}

//==============================================================================
// 4. R4g: the glissando lock in the stage.
inline void stageGlissLock()
{
    for (const bool quantized : { false, true })
    {
        for (const bool lock : { true, false })
        {
            char name[96];
            std::snprintf (name, sizeof (name), "R4g: %s, %s", quantized ? "quantized" : "continuous", lock ? "lock on" : "lock off");
            StageRig rig = s22Rig (name);
            rig.s.glissLock = lock;
            rig.s.bendMode = quantized ? vm::BendMode::Quantized : vm::BendMode::Continuous;
            S22Player p (rig);
            p.quantized = quantized;

            p.hop (62.0);
            for (int i = 0; i < 100; ++i)
                p.hop (62.0 + 0.2 * std::sin (i * 2.0 * 3.14159265 * 6.0 / 750.0));
            s22Expect (rig, "D attacked", 16, "62 65 69");
            check (! rig.stage.harmonyHeld(), "%s: vibrato does not hold the harmony", rig.where().c_str());

            // slide 62 -> 65 in 400 ms (7.5 semitones per second), then rest on F with vibrato
            bool heldSeen = false;
            for (int i = 1; i <= 300; ++i)
            {
                p.hop (62.0 + 3.0 * i / 300.0);
                heldSeen = heldSeen || rig.stage.harmonyHeld();
                if (lock)
                    check (s22On (rig, 16) == "62 65 69", "%s: the harmony stays on D during the slide, found %s",
                           rig.where().c_str(), s22On (rig, 16).c_str());
                if (gFailuresInTest > 5) break;
            }
            for (int i = 0; i < 300; ++i)
                p.hop (65.0 + 0.2 * std::sin (i * 2.0 * 3.14159265 * 6.0 / 750.0));
            s22Expect (rig, "main voice on F", 15, quantized ? "65" : (rig.stage.note() == 64 ? "64" : "65"));
            check (heldSeen == lock && rig.stage.harmonyHeld() == lock, "%s: harmonyHeld() %d during and %d after the slide, expected %d",
                   rig.where().c_str(), (int) heldSeen, (int) rig.stage.harmonyHeld(), (int) lock);
            s22Expect (rig, lock ? "resting on F: still D's harmony" : "lock off: F's harmony", 16, lock ? "62 65 69" : "65 69 72");
            rig.unbent ("harmony", 16);

            // a clean finger step to A takes the harmony along in that very hop
            p.hop (69.0, true);
            s22Expect (rig, "finger step to A: at once", 16, "69 72 76");
            check (! rig.stage.harmonyHeld(), "%s: the step ended the hold", rig.where().c_str());
            for (int i = 0; i < 100; ++i)
                p.hop (69.0);

            // a slide up, then a new stroke on the note it reached
            for (int i = 1; i <= 150; ++i)
                p.hop (69.0 + 2.0 * i / 150.0);
            for (int i = 0; i < 30; ++i)
                p.hop (71.0);
            s22Expect (rig, lock ? "slide to B: A's harmony held" : "slide to B: B's harmony", 16, lock ? "69 72 76" : "71 74 77");
            p.hop (71.0, false, true);
            s22Expect (rig, "new stroke on B: B's harmony", 16, "71 74 77");
            check (! rig.stage.harmonyHeld(), "%s: the stroke ended the hold", rig.where().c_str());

            p.hop (-1.0);
            check (rig.countAll() == 0, "%s: all ended, found %s", rig.where().c_str(), rig.soundingText().c_str());
        }
    }

    {   // R0 holds with the 2.2 switches on but nothing that changes the output
        StageRig rig ("R0 with glissLock, doubleString, rootInHarmony off");
        rig.s.glissLock = true;
        rig.s.doubleString = true;
        rig.s.rootInHarmony = false;
        S22Player p (rig);
        for (int i = 0; i < 900 && gFailuresInTest < 10; ++i)
        {
            // slides, vibrato, finger steps, strokes and rests
            const double pitch = i % 300 > 280 ? -1.0 : 60.0 + 4.0 * std::sin (i * 0.01) + 0.2 * std::sin (i * 0.05) + (i % 97 < 50 ? 0.0 : 1.0);
            p.hop (pitch, i % 97 == 50, i % 150 == 0);
            bool same = rig.last.size() == p.lastIn.size();
            for (size_t k = 0; same && k < p.lastIn.size(); ++k)
                same = std::memcmp (rig.last[k].bytes, p.lastIn[k].bytes, 3) == 0;
            check (same, "%s: R0: expected the input %s, found %s", rig.where().c_str(), stList (p.lastIn).c_str(), stList (rig.last).c_str());
        }
    }
}

//==============================================================================
// 5. R8g: notes shorter than 50 ms do not ring on.
inline void stageShortNotes()
{
    for (const int lived : { 37, 38 })   // 50 ms are 37.5 hops: 37 is short, 38 is not
    {
        char name[64];
        std::snprintf (name, sizeof (name), "R8g: release after %d hops", lived);
        StageRig rig = s22Rig (name);
        rig.s.releaseMs = 240.0f;
        rig.s.overlapMs = 110.0f;
        rig.hop ({ noteOn (15, 60, 90) });
        for (int i = 1; i < lived; ++i)
            rig.hop();
        rig.hop ({ noteOff (15, 60) });
        if (lived < 38)
        {
            rig.noteSet ("short: ends at once with its harmony", "-15:60 -16:60 -16:64 -16:67");
            check (rig.countAll() == 0, "%s: nothing rings, found %s", rig.where().c_str(), rig.soundingText().c_str());
        }
        else
        {
            rig.notes ("long enough: rings on", "");
            check (rig.countOn (15) == 1 && rig.countOn (16) == 3, "%s: the note and its harmony ring, found %s", rig.where().c_str(),
                   rig.soundingText().c_str());
            for (int i = 0; i < 200; ++i)
                rig.hop();
            check (rig.countAll() == 0, "%s: rung out, found %s", rig.where().c_str(), rig.soundingText().c_str());
        }
    }

    {   // a passing blip in a legato line: the long note before it overlaps, the blip itself does not
        StageRig rig = s22Rig ("R8g: legato blip");
        rig.s.overlapMs = 110.0f;
        rig.hop ({ noteOn (15, 60, 90) });
        for (int i = 0; i < 100; ++i)
            rig.hop();
        rig.hop ({ noteOn (15, 61, 60), noteOff (15, 60) });
        check (rig.sounding[14][60] && rig.sounding[14][61], "%s: C rings on beside C#", rig.where().c_str());
        for (int i = 0; i < 10; ++i)
            rig.hop();
        rig.hop ({ noteOn (15, 62, 60), noteOff (15, 61) });
        check (stFind (rig.last, "-15:61") >= 0, "%s: the 13 ms C# ends at once: %s", rig.where().c_str(), stList (rig.last).c_str());
        for (const int n : { 61, 65, 68 })   // C#'s harmony (C# is outside C major: chromatic sizes)
            check (! rig.sounding[15][n] || n == 65, "%s: C#'s harmony note %d does not ring on", rig.where().c_str(), n);
        s22Expect (rig, "D's harmony", 16, "60 62 64 65 67 69");   // C major still rings (its overlap), D minor on
        for (int i = 0; i < 100; ++i)
            rig.hop();
        s22Expect (rig, "afterwards", 16, "62 65 69");
        s22Expect (rig, "main", 15, "62");
        rig.hop ({ noteOff (15, 62) });
    }
}

//==============================================================================
// 6. R10: the second note of the double-string beta.
inline void stageSecondNote()
{
    namespace sc = vm::scale;
    {
        StageRig rig = s22Rig ("R10: second note");
        rig.s.voicing = sc::kFreeVoicing;
        rig.s.freeVoicing = s2Free ({ -12, 0, 4, 7, 12 });
        rig.s.doubleString = true;
        rig.hop ({ noteOn (15, 60, 90) });
        s22Expect (rig, "C", 16, "48 60 72");

        rig.stage.setSecondNote (67, 80);
        rig.hop();
        s22Expect (rig, "G beside C on the main channel", 15, "60 67");
        s22Expect (rig, "and its octaves", 16, "48 55 60 67 72 79");
        check (rig.stage.secondNote() == 67 && rig.stage.secondTriadCount() == 3, "%s: secondNote() 67 with 3 voices, found %d / %d",
               rig.where().c_str(), rig.stage.secondNote(), rig.stage.secondTriadCount());
        rig.hop();
        s2Nothing (rig, "unchanged: nothing sent");

        rig.s.rootInHarmony = false;
        rig.hop();
        s22Expect (rig, "without the roots", 16, "48 55 72 79");

        rig.stage.setSecondNote (72, 80);
        rig.hop();
        s22Expect (rig, "C an octave up instead", 15, "60 72");
        s22Expect (rig, "its octaves without those C already has", 16, "48 60 72 84");
        check (rig.stage.secondTriadCount() == 2, "%s: the second note's own voices: 60 and 84, found %d", rig.where().c_str(),
               rig.stage.secondTriadCount());

        // the main voice moves onto the second note: it takes over its note and voices (off first, then on)
        rig.hop ({ noteOn (15, 72, 70), noteOff (15, 60) });
        s22Expect (rig, "main on 72, no second note left", 15, "72");
        s22Expect (rig, "72's octaves", 16, "60 84");
        s2Before (rig, "second note's 72 off before the main note's on", "-15:72", "+15:72");
        check (rig.stage.secondNote() == -1, "%s: the second note equals the main one: gone", rig.where().c_str());

        rig.stage.setSecondNote (-1, 0);
        rig.hop();
        s2Nothing (rig, "nothing more");
        rig.stage.setSecondNote (64, 80);
        rig.hop();
        s22Expect (rig, "E again", 15, "64 72");

        // Harmony freeze: the second note's voices stay with the frozen chord, also when it ends.
        s22Expect (rig, "E's octaves with 72's", 16, "52 60 76 84");
        rig.s.freezeHarmony = true;
        rig.hop();
        rig.stage.setSecondNote (-1, 0);
        rig.hop();
        s22Expect (rig, "frozen: the second note ends", 15, "72");
        s22Expect (rig, "frozen: its voices stay", 16, "52 60 76 84");
        rig.s.freezeHarmony = false;
        rig.hop();
        s22Expect (rig, "released: its voices end", 16, "60 84");
        rig.stage.setSecondNote (64, 0);
        rig.hop();
        s22Expect (rig, "velocity 0: the main note's", 15, "64 72");
        rig.releaseAll();
        check (rig.countAll() == 0, "%s: releaseAll ends the second note too, found %s", rig.where().c_str(), rig.soundingText().c_str());
    }

    {   // off without doubleString, with mpe, without a main note, and when the key filter does not allow it
        StageRig rig = s22Rig ("R10: when not");
        rig.stage.setSecondNote (67, 80);
        rig.hop ({ noteOn (15, 60, 90) });
        s22Expect (rig, "beta off", 15, "60");
        rig.s.doubleString = true;
        rig.key (0, 0, false);
        rig.stage.setSecondNote (66, 80);
        rig.hop();
        s22Expect (rig, "F# not in C major", 15, "60");
        rig.hop ({ noteOff (15, 60) });
        rig.stage.setSecondNote (67, 80);
        rig.hop();
        check (rig.countAll() == 0, "%s: no main note, no second note: %s", rig.where().c_str(), rig.soundingText().c_str());
        rig.s.mpe = true;
        rig.hop ({ noteOn (15, 60, 90) });
        check (rig.stage.secondNote() == -1, "%s: not with mpe", rig.where().c_str());
        rig.releaseAll();
        check (rig.countAll() == 0, "%s: all ended, found %s", rig.where().c_str(), rig.soundingText().c_str());
    }
}

//==============================================================================
// 7. The engine: meter.glissHeld and the harmony channel during a synthesized slide.
inline void engineGlissLock()
{
    const std::vector<Segment> segs = { rest (0.1), tone (62, 0.4, -20.0, 0.03), slide (62, 65, 0.35), tone (65, 0.4, -20.0, 0.0),
                                        tone (69, 0.4, -20.0, 0.0), rest (0.2) };
    Synth synth (48000.0, 2201);
    const Signal sig = synth.render (segs, Timbre());

    for (const bool lock : { true, false })
    {
        vm::Settings s = baseSettings();
        s.midiChannel = 15;
        s.triad = true;
        s.triadChannel = 16;
        s.glissLock = lock;

        vm::Engine engine;
        engine.prepare (48000.0);
        vm::MidiEventList out;
        out.reserve (4096);
        bool sounding[128] = {};
        bool heldSeen = false, harmonyBent = false;
        std::string onF, onA;
        const long long total = (long long) sig.samples.size();
        for (long long pos = 0; pos < total; pos += 64)
        {
            out.clear();
            const int n = (int) std::min<long long> (64, total - pos);
            engine.process (sig.samples.data() + pos, n, s, out);
            for (const vm::MidiEvent& e : out)
            {
                if (stChannel (e) != 16)
                    continue;
                if (stIsOn (e)) sounding[e.bytes[1]] = true;
                if (stIsOff (e)) sounding[e.bytes[1]] = false;
                if (stIsBend (e) && stBend14 (e) != 8192) harmonyBent = true;
            }
            heldSeen = heldSeen || engine.meter().glissHeld;
            const double t = (double) (pos + n) / 48000.0;
            std::string now;
            for (int k = 0; k < 128; ++k)
                if (sounding[k])
                    now += (now.empty() ? "" : " ") + std::to_string (k);
            if (onF.empty() && t >= 1.15) onF = now;      // resting on F
            if (onA.empty() && t >= 1.45) onA = now;      // 100 ms after the step to A
        }
        const char* name = lock ? "engine, lock on" : "engine, lock off";
        check (! harmonyBent, "%s: the harmony channel was bent", name);
        check (heldSeen == lock, "%s: meter.glissHeld %s", name, heldSeen ? "seen" : "never seen");
        check (onF == (lock ? "62 65 69" : "65 69 72"), "%s: on F the harmony is \"%s\"", name, onF.c_str());
        check (onA == "69 72 76", "%s: after the step to A the harmony is \"%s\"", name, onA.c_str());
        info ("%s: harmony on F \"%s\", 200 ms after the step to A \"%s\", glissHeld %s", name, onF.c_str(), onA.c_str(),
              heldSeen ? "seen" : "never");
    }
}
