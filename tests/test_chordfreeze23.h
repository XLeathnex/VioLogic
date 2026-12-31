// Tests for the 2.3 Chord Freeze step mode (spec point 7): Settings::freezeHarmonyStep makes the
// output stage replace the frozen harmony with the one played now (R7f: note-offs of the old
// frozen chord, note-ons of the new), and the audio voices (Harmonizer, OctaveShifter) follow it
// without a click; the button logic (core/ChordFreeze.h) turns rising edges into those settings.
//
// Included by test_main.cpp after test_octavefreeze22.h (StageRig helpers, int22Run, ofRms, hz* helpers);
// core/ChordFreeze.h is included at the top of test_main.cpp.
#pragma once

namespace
{

//==============================================================================
// R7f in the output stage: the MIDI events.
inline void stageStepFreeze()
{
    const auto step = [] (StageRig& rig) { ++rig.s.freezeHarmonyStep; };
    {
        StageRig rig = s2HarmonyRig ("R7g: physical CC25 presses with simultaneous note changes");
        vm::ChordFreeze pedal;
        rig.s.freezeStepMode = true;
        rig.s.freezeGraceMs = 0;
        rig.hop();
        pedal.controller (127, rig.s);
        rig.hop ({ noteOn (1, 60, 90) });
        check (rig.stage.harmonyFrozen() && rig.stage.frozenHarmonyRoot() == 60, "first press takes C");
        pedal.controller (127, rig.s);
        rig.hop ({ noteOn (1, 62, 90), noteOff (1, 60) });
        rig.soundingNow ("a repeated 127 does not take D", "1:62 2:60 2:64 2:67");
        pedal.controller (0, rig.s);
        rig.hop();
        s2Nothing (rig, "pedal up does not affect the frozen chord");
        pedal.controller (127, rig.s);
        rig.hop ({ noteOn (1, 65, 90), noteOff (1, 62) });
        rig.soundingNow ("step takes F, not the preceding D", "1:65 2:65 2:69 2:72");
        check (rig.stage.freezeTakes() == 2, "one capture per press");
        pedal.controller (0, rig.s);
        pedal.controller (127, rig.s);
        rig.hop ({ noteOff (1, 65) });
        rig.soundingNow ("step at note-off ends the drone", "");
        check (! rig.stage.harmonyFrozen(), "the silent step does not stay active");
    }
    {
        StageRig rig = s2HarmonyRig ("R7g: switching from an armed Hold to Step");
        rig.s.freezeHarmony = true;
        rig.hop();
        rig.s.freezeStepMode = true;
        rig.s.freezeGraceMs = 0;
        rig.hop ({ noteOn (1, 60, 90) });
        check (! rig.stage.harmonyFrozen(), "switching to Step cancels deferred capture");
        rig.hop ({ noteOff (1, 60) });
        rig.soundingNow ("no drone", "");
    }
    {
        StageRig rig = s2HarmonyRig ("step freeze: the chord played now replaces the frozen one");
        rig.hop ({ noteOn (1, 60, 90) });
        rig.soundingNow ("C", "1:60 2:60 2:64 2:67");
        rig.s.freezeHarmony = true;
        rig.hop();
        s2Nothing (rig, "frozen in place");
        const unsigned takes = rig.stage.freezeTakes();
        rig.hop ({ noteOn (1, 62, 90), noteOff (1, 60) });
        s2Silent (rig, "frozen: D's harmony is not sent", 2);
        rig.hop();
        step (rig);
        rig.hop();
        rig.noteSet ("step during D", "-2:60 -2:64 -2:67 +2:62 +2:65 +2:69");
        s2Before (rig, "the old chord ends before the new one starts", "-2:60", "+2:62");
        check (rig.stage.harmonyFrozen() && rig.stage.triadCount() == 3 && rig.stage.triadNote (0) == 62,
               "%s: frozen on D's chord afterwards (frozen %d, count %d, first %d)", rig.where().c_str(),
               (int) rig.stage.harmonyFrozen(), rig.stage.triadCount(), rig.stage.triadNote (0));
        check (rig.stage.freezeTakes() == takes + 1, "%s: freezeTakes counts the new take (%u -> %u)", rig.where().c_str(),
               takes, rig.stage.freezeTakes());
        rig.hop ({ noteOn (1, 64, 90), noteOff (1, 62) });
        s2Silent (rig, "frozen again: E's harmony is not sent", 2);
        rig.soundingNow ("D's chord stays", "1:64 2:62 2:65 2:69");

        // The same chord again: nothing to send, still frozen.
        rig.hop ({ noteOn (1, 62, 90), noteOff (1, 64) });
        step (rig);
        rig.hop();
        check (stNoteKeys (rig.last).empty(), "%s: a step on the frozen chord sends no note events, found %s", rig.where().c_str(),
               stList (rig.last).c_str());
        rig.soundingNow ("D's chord carries on", "1:62 2:62 2:65 2:69");

        // Freeze off: released as in R7c.
        rig.hop ({ noteOn (1, 67, 90), noteOff (1, 62) });
        rig.s.freezeHarmony = false;
        rig.hop();
        rig.soundingNow ("released during G", "1:67 2:67 2:71 2:74");
        rig.hop ({ noteOff (1, 67) });
        rig.soundingNow ("after", "");
    }
    {
        StageRig rig = s2HarmonyRig ("R7g: step in silence releases without arming");
        rig.s.freezeStepMode = true;
        rig.s.freezeGraceMs = 0;
        rig.hop ({ noteOn (1, 60, 90) });
        rig.s.freezeHarmony = true;
        step (rig);
        rig.hop();
        rig.hop ({ noteOff (1, 60) });
        rig.soundingNow ("the frozen chord rings", "2:60 2:64 2:67");
        step (rig);
        rig.hop();
        rig.noteSet ("silence releases immediately", "-2:60 -2:64 -2:67");
        check (! rig.stage.harmonyFrozen(), "R7g: released");
        step (rig);
        rig.hop();
        s2Nothing (rig, "still quiet");
        rig.hop ({ noteOn (1, 65, 90) });
        rig.noteSet ("next chord plays normally", "+1:65 +2:65 +2:69 +2:72");
        rig.hop ({ noteOff (1, 65) });
        rig.soundingNow ("the next chord was never frozen", "");
    }
}

//==============================================================================
// The audio voices: a step takes the tone played now and crossfades without a click.
inline void harmonizerStepFreeze()
{
    const double fs = 48000.0;
    Synth synth (fs, 23);
    // C4 0.3 .. 1.8 s, E4 1.8 .. 3.4 s, then silence: the frozen chord is all that sounds.
    const Signal sig = synth.render ({ rest (0.3), tone (60.0, 1.5), tone (64.0, 1.6), rest (1.2) }, Timbre());
    vm::Settings s = int22Settings();
    s.voicing = 10;   // "Hohe Oktave": one voice an octave up, easy to measure
    s.voicingVoices = vm::scale::presetMask (10);
    const double c5 = noteToHz (72.0), e5 = noteToHz (76.0);
    const long long tailA = (long long) (3.7 * fs), tailB = (long long) (4.4 * fs);

    struct Look { double t; int midi; bool frozen; float audio; unsigned refreeze; };
    const auto run = [&] (double stepAt, std::vector<float>& out, std::vector<Look>& looks)
    {
        vm::Engine engine;
        looks.clear();
        int22Run (sig, s, [&] (vm::Engine& e, double t, vm::Settings& cur) {
            cur.freezeHarmony = t >= 0.9;
            cur.freezeHarmonyStep = stepAt > 0.0 && t >= stepAt ? 1u : 0u;
            if (t > 0.0)
            {
                const auto& f = e.harmonizerFrame();
                const auto& m = e.meter();
                Look l;
                l.t = t;
                l.midi = m.triadCount > 0 ? m.triad[0] : -1;
                l.frozen = f.frozen;
                l.audio = f.sounding && f.voiceCount > 0 && f.periodSamples > 0.0f
                        ? (float) hzToNote (fs / f.periodSamples) + f.semitones[0] : 0.0f;
                l.refreeze = f.refreeze;
                looks.push_back (l);
            }
        }, &out, &engine);
    };
    const auto at = [] (const std::vector<Look>& looks, double t) {
        for (const Look& l : looks)
            if (l.t >= t)
                return l;
        return looks.back();
    };

    std::vector<float> ref, stepped, young;
    std::vector<Look> lRef, lStep, lYoung;
    run (0.0, ref, lRef);
    run (2.6, stepped, lStep);
    run (1.87, young, lYoung);

    // Without a step the C chord stays frozen (2.2 behaviour, the reference).
    const double refC = hzAmplitude (ref, tailA, tailB, fs, c5), refE = hzAmplitude (ref, tailA, tailB, fs, e5);
    info ("no step: tail C5 %.4f, E5 %.4f", refC, refE);
    check (refC > 4.0 * refE && refC > 1.0e-3, "without a step the frozen C chord sounds on (C5 %.4f, E5 %.4f)", refC, refE);
    {
        // review 2.3: the first freeze is one take, no second one right after it, never thawed in between
        unsigned most = 0;
        bool thawed = false, seen = false;
        for (const Look& l : lRef)
        {
            most = std::max (most, l.refreeze);
            thawed = thawed || (seen && ! l.frozen && l.t < 3.3);
            seen = seen || l.frozen;
        }
        check (most == 0 && ! thawed, "an ordinary freeze took again (refreeze %u) or thawed (%d)", most, (int) thawed);
    }

    // Step during a tone that has sounded 0.8 s: MIDI and audio take E's chord at once, still frozen.
    {
        const Look before = at (lStep, 2.55), after = at (lStep, 2.62);
        info ("step at 2.6 s: MIDI %d -> %d, audio %.2f -> %.2f, frozen %d %d, refreeze %u -> %u", before.midi, after.midi,
              before.audio, after.audio, (int) before.frozen, (int) after.frozen, before.refreeze, after.refreeze);
        check (before.midi == 72 && after.midi == 76, "MIDI: the frozen C5 becomes E5 (%d -> %d)", before.midi, after.midi);
        check (before.frozen && after.frozen && after.refreeze == before.refreeze + 1,
               "audio: frozen throughout, one new take (frozen %d %d, refreeze %u -> %u)", (int) before.frozen,
               (int) after.frozen, before.refreeze, after.refreeze);
        check (std::abs (after.audio - 76.0f) < 0.3f, "audio: the frozen voice is E5 right after the step (%.2f)", after.audio);
        bool steady = true;
        for (const Look& l : lStep)
            if (l.t > 2.62 && l.t < 4.5)
                steady = steady && l.frozen && l.midi == 76 && l.refreeze == after.refreeze;
        check (steady, "E's chord stays frozen until the end");

        const double tailC = hzAmplitude (stepped, tailA, tailB, fs, c5), tailE = hzAmplitude (stepped, tailA, tailB, fs, e5);
        const double f0 = hzMeasureF0 (stepped, tailA, tailB, fs, e5);
        info ("step: tail C5 %.4f, E5 %.4f, f0 %.1f Hz (%.1f cents from E5)", tailC, tailE, f0, hzCents (f0, e5));
        check (tailE > 4.0 * tailC && std::abs (hzCents (f0, e5)) < 15.0, "after the step the loop is E5 (C5 %.4f, E5 %.4f, f0 %.1f)",
               tailC, tailE, f0);

        // No click and no hole at the crossfade.
        const double clickSteady = hzJumpRatio (stepped, (long long) (2.1 * fs), (long long) (2.55 * fs), fs, 1.0e-4);
        const double click = hzJumpRatio (stepped, (long long) (2.58 * fs), (long long) (2.75 * fs), fs, 1.0e-4);
        const auto swing = ofSwing (stepped, fs, 2.59, 2.75, 10.0);
        // (E5 is quieter than C5 here, live as well as frozen: the crossfade goes from one level to the other)
        const double level = ofRms (stepped, fs, 2.3, 2.58), levelAfter = ofRms (stepped, fs, 2.8, 3.3);
        info ("step crossfade: click %.2f (steady %.2f), 10 ms level %.4f .. %.4f (before %.4f, after %.4f)", click, clickSteady,
              swing.first, swing.second, level, levelAfter);
        check (click < 1.5 * clickSteady + 0.2, "a click at the step (%.2f, steady %.2f)", click, clickSteady);
        check (swing.first > 0.6 * std::min (level, levelAfter) && swing.second < 1.5 * std::max (level, levelAfter),
               "a level jump at the step (%.4f .. %.4f, before %.4f, after %.4f)", swing.first, swing.second, level, levelAfter);
    }

    // Step 70 ms into E4: MIDI at once, the audio voice live first and frozen after the lead-in.
    {
        const Look after = at (lYoung, 1.89);
        bool wentLive = false, frozenAgain = false;
        for (const Look& l : lYoung)
        {
            if (l.t > 1.87 && l.t < 2.0 && ! l.frozen && l.midi == 76 && std::abs (l.audio - 76.0f) < 0.6f)
                wentLive = true;
            if (l.t > 2.3 && l.t < 2.4)
                frozenAgain = l.frozen;
        }
        info ("step 70 ms into E4: MIDI %d at once, live voice %d, frozen after the lead-in %d", after.midi, (int) wentLive,
              (int) frozenAgain);
        check (after.midi == 76, "MIDI takes E's chord at once (%d)", after.midi);
        check (wentLive && frozenAgain, "the young tone is played live, then frozen (live %d, frozen %d)", (int) wentLive,
               (int) frozenAgain);
        const double tailC = hzAmplitude (young, tailA, tailB, fs, c5), tailE = hzAmplitude (young, tailA, tailB, fs, e5);
        check (tailE > 4.0 * tailC, "the loop is E5 (C5 %.4f, E5 %.4f)", tailC, tailE);
        const double clickSteady = hzJumpRatio (young, (long long) (1.2 * fs), (long long) (1.7 * fs), fs, 1.0e-4);
        const double click = hzJumpRatio (young, (long long) (1.86 * fs), (long long) (2.4 * fs), fs, 1.0e-4);
        info ("young step: click %.2f (steady %.2f); level live E5 %.4f, frozen E5 %.4f (C5 live %.4f, frozen %.4f)",
              click, clickSteady, ofRms (young, fs, 1.95, 2.1), ofRms (young, fs, 3.7, 4.4), ofRms (ref, fs, 0.5, 0.85),
              ofRms (ref, fs, 3.7, 4.4));
        check (click < 1.5 * clickSteady + 0.2, "a click around the young step (%.2f, steady %.2f)", click, clickSteady);
    }
}

// R7g: no UI acknowledgement is needed for either audio path to stop.
inline void silentStep26()
{
    const double fs = 48000.0;
    Synth synth (fs, 26);
    const auto sig = synth.render ({ rest (0.3), tone (60.0, 1.2), rest (1.3), tone (65.0, 0.9), rest (0.6) }, Timbre());
    for (bool octaves : { false, true })
    {
        vm::Settings s = int22Settings();
        s.voicing = 10;
        s.voicingVoices = vm::scale::presetMask (10);
        s.doubleString = octaves;
        s.freezeStepMode = true;
        vm::ChordFreeze pedal;
        std::vector<float> audio;
        vm::Engine engine;
        int22Run (sig, s, [&] (vm::Engine&, double t, vm::Settings& live) {
            pedal.controller ((t >= 0.9 && t < 1.0) || (t >= 2.0 && t < 2.1) ? 127 : 0, live);
        }, &audio, &engine);
        const auto& m = engine.meter();
        check (m.harmonyStep == 2 && ! m.harmonyFrozen && m.triadCount == 0,
               "R7g: the second press reports a released harmony (octaves %d)", (int) octaves);
        const double held = ofRms (audio, fs, 1.7, 1.95), off = ofRms (audio, fs, 2.2, 2.7);
        const double next = ofRms (audio, fs, 3.1, 3.5), tail = ofRms (audio, fs, 4.0, 4.25);
        info ("R7g octaves %d: held %.5f, after release %.5f, next %.5f, tail %.5f", (int) octaves, held, off, next, tail);
        check (held > 1.0e-3 && off < 1.0e-4 && next > 1.0e-3 && tail < 1.0e-4,
               "R7g: silence stops the loop and the next note releases normally (octaves %d)", (int) octaves);
    }
}

// review 2.3: a second step during the lead-in of the first, on a new tone: the lead-in starts again
// on that tone, so the loop is never taken from a tone the harmonizer has barely heard.
inline void harmonizerStepInLeadIn()
{
    const double fs = 48000.0;
    Synth synth (fs, 29);
    // C4 0.3 .. 1.8 s, E4 1.8 .. 1.95 s, G4 1.95 .. 3.4 s legato (the tracker holds a note throughout), then silence
    const Signal sig = synth.render ({ rest (0.3), tone (60.0, 1.5), tone (64.0, 0.15, -20.0, 0.0), tone (67.0, 1.45, -20.0, 0.0),
                                       rest (1.2) },
                                     Timbre());
    vm::Settings s = int22Settings();
    s.voicing = 10;
    s.voicingVoices = vm::scale::presetMask (10);
    struct Look { double t; bool frozen; int midi; };
    std::vector<Look> looks;
    const double kStep1 = 1.86, kStep2 = 1.99;
    std::vector<float> out;
    vm::Engine engine;
    int22Run (sig, s, [&] (vm::Engine& e, double t, vm::Settings& cur) {
        cur.freezeHarmony = t >= 0.9;
        cur.freezeHarmonyStep = (t >= kStep1 ? 1u : 0u) + (t >= kStep2 ? 1u : 0u);
        if (t > 0.0)
            looks.push_back ({ t, e.harmonizerFrame().frozen, e.meter().triadCount > 0 ? e.meter().triad[0] : -1 });
    }, &out, &engine);

    double firstFrozen = -1.0;
    int midiAfter = -1;
    for (const Look& l : looks)
    {
        if (l.t >= kStep2 + 0.01 && l.frozen && firstFrozen < 0.0)
            firstFrozen = l.t;
        if (l.t >= kStep2 + 0.02 && midiAfter < 0)
            midiAfter = l.midi;
    }
    const double g5 = noteToHz (79.0), e5 = noteToHz (76.0);
    const long long tailA = (long long) (3.7 * fs), tailB = (long long) (4.4 * fs);
    const double tailG = hzAmplitude (out, tailA, tailB, fs, g5), tailE = hzAmplitude (out, tailA, tailB, fs, e5);
    info ("second step in the lead-in: MIDI %d, frozen again at %.3f s, tail G5 %.4f, E5 %.4f", midiAfter, firstFrozen,
          tailG, tailE);
    check (midiAfter == 79, "MIDI takes G's chord at the second step (%d)", midiAfter);
    check (firstFrozen >= 1.95 + 0.9 * vm::Engine::kFreezeLeadInSec,
           "the loop is taken before G4 has sounded a lead-in (frozen at %.3f s)", firstFrozen);
    check (tailG > 4.0 * tailE, "the loop is G5 (G5 %.4f, E5 %.4f)", tailG, tailE);
}

// Double-string mode: the octave shifter takes its loop anew at a step.
inline void octaveStepFreeze()
{
    const double fs = 48000.0;
    Synth synth (fs, 29);
    const Signal sig = synth.render ({ rest (0.3), tone (57.0, 1.3, -20, 0.02), tone (62.0, 1.3, -20, 0.02), rest (1.2) }, Timbre());
    vm::Settings s = int22Settings();
    s.doubleString = true;
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (12);
    const double a4 = noteToHz (69.0), d5 = noteToHz (74.0);
    const long long tailA = (long long) (3.3 * fs), tailB = (long long) (3.9 * fs);

    std::vector<float> ref, stepped;
    const auto run = [&] (bool doStep, std::vector<float>& out) {
        int22Run (sig, s, [doStep] (vm::Engine&, double t, vm::Settings& cur) {
            cur.freezeHarmony = t >= 0.9;
            cur.freezeHarmonyStep = doStep && t >= 2.3 ? 1u : 0u;
        }, &out);
    };
    run (false, ref);
    run (true, stepped);
    const double refA = hzAmplitude (ref, tailA, tailB, fs, a4), refD = hzAmplitude (ref, tailA, tailB, fs, d5);
    const double stA = hzAmplitude (stepped, tailA, tailB, fs, a4), stD = hzAmplitude (stepped, tailA, tailB, fs, d5);
    info ("octave shifter: tail A4 %.4f / D5 %.4f without a step, %.4f / %.4f with", refA, refD, stA, stD);
    check (refA > 4.0 * refD, "without a step the A4 loop stays (A4 %.4f, D5 %.4f)", refA, refD);
    check (stD > 4.0 * stA, "after the step the loop is D5 (A4 %.4f, D5 %.4f)", stA, stD);

    const double clickSteady = hzJumpRatio (stepped, (long long) (1.9 * fs), (long long) (2.25 * fs), fs, 1.0e-4);
    const double click = hzJumpRatio (stepped, (long long) (2.28 * fs), (long long) (2.5 * fs), fs, 1.0e-4);
    const auto swing = ofSwing (stepped, fs, 2.3, 2.5, 10.0);
    const double level = ofRms (stepped, fs, 2.0, 2.28);
    info ("octave step: click %.2f (steady %.2f), 10 ms level %.4f .. %.4f (before %.4f)", click, clickSteady, swing.first,
          swing.second, level);
    check (click < 1.5 * clickSteady + 0.2, "a click at the octave step (%.2f, steady %.2f)", click, clickSteady);
    check (swing.first > 0.4 * level, "a hole at the octave step (%.4f, before %.4f)", swing.first, level);
}

//==============================================================================
// Momentary hardware, including duplicate controller values and long presses.
inline void chordFreezeButton()
{
    vm::Settings s;
    vm::ChordFreeze b;
    check (! b.controller (0, s) && ! b.controller (126, s) && ! s.freezeHarmony, "no partial press");
    check (b.controller (127, s) && s.freezeHarmony, "Hold takes");
    for (int i = 0; i < 5000; ++i)
        check (! b.controller (127, s) && s.freezeHarmony && ! s.freezeStepMode, "no long press or repeats");
    check (! b.controller (0, s) && s.freezeHarmony && ! b.held(), "release only rearms");
    check (b.controller (127, s) && ! s.freezeHarmony, "Hold releases on next press");
    b.release();
    s.freezeStepMode = true;
    check (b.controller (127, s) && s.freezeHarmonyStep == 1, "first Step");
    check (! b.controller (42, s) && ! b.controller (127, s) && s.freezeHarmonyStep == 1, "no duplicate");
    b.controller (0, s);
    check (b.controller (127, s) && s.freezeHarmonyStep == 2, "second Step");
    vm::Settings saved;
    check (vm::settingsfile::fromText (vm::settingsfile::toText (s), saved)
        && saved.freezeStepMode && ! saved.freezeHarmony && saved.freezeHarmonyStep == 0, "only Step mode persists");
}

} // namespace
