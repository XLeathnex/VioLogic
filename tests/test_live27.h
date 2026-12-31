// VioLogic 2.7: pedal timing, signal paths and compatibility at the engine boundary.
#pragma once

namespace
{
void stepGrace27()
{
    check (vm::Settings().freezeGraceMs == 100, "Step waits 100 ms by default");
    for (int ms : { 0, 100, 300 })
    {
        StageRig rig = s2HarmonyRig ("Step grace period");
        vm::ChordFreeze pedal;
        rig.s.freezeStepMode = true;
        rig.s.freezeGraceMs = (float) ms;
        rig.hop();
        auto press = [&] {
            pedal.controller (127, rig.s);
            pedal.controller (0, rig.s);
        };
        const int hops = ms * 750 / 1000;
        press();
        for (int i = 0; i < hops; ++i)
        {
            rig.hop();
            check (rig.stage.waitingForStep() && ! rig.stage.harmonyFrozen(), "waiting for first note %d/%d", i, hops);
        }
        rig.hop ({ noteOn (1, 60, 90) });
        check (! rig.stage.waitingForStep() && rig.stage.frozenHarmonyRoot() == 60, "first note on the deadline is captured");
        rig.hop ({ noteOff (1, 60) });
        rig.soundingNow ("first drone", "2:60 2:64 2:67");
        press();
        for (int i = 0; i < hops; ++i)
        {
            rig.hop();
            s2Nothing (rig, "no gap before the next note");
            rig.soundingNow ("drone kept until replacement", "2:60 2:64 2:67");
        }
        rig.hop ({ noteOn (1, 62, 90) });
        rig.soundingNow ("new chord", "1:62 2:62 2:65 2:69");
        check (rig.stage.frozenHarmonyRoot() == 62 && rig.stage.freezeTakes() == 2, "one new take at %d ms", ms);
        rig.hop ({ noteOff (1, 62) });
        press();
        for (int i = 0; i < hops; ++i)
        {
            rig.hop();
            s2Nothing (rig, "wait for the entire grace period");
        }
        rig.hop();
        rig.noteSet ("timeout sends each Note-Off once", "-2:62 -2:65 -2:69");
        check (! rig.stage.harmonyFrozen() && ! rig.stage.waitingForStep(), "timeout disarms");
        rig.hop ({ noteOn (1, 65, 90) });
        rig.hop ({ noteOff (1, 65) });
        rig.soundingNow ("late note is free", "");
    }

    {
        StageRig rig = s2HarmonyRig ("Hold during a pending Step");
        rig.s.freezeStepMode = true;
        vm::ChordFreeze pedal;
        pedal.press (rig.s);
        rig.hop();
        rig.s.freezeStepMode = false;
        for (int i = 0; i < 100; ++i)
            rig.hop();
        rig.hop ({ noteOn (1, 60, 90) });
        rig.hop ({ noteOff (1, 60) });
        rig.soundingNow ("Hold stays armed beyond the original deadline", "2:60 2:64 2:67");
    }

    StageRig rig = s2HarmonyRig ("Step cancellation");
    rig.s.freezeStepMode = true;
    vm::ChordFreeze pedal;
    pedal.press (rig.s);
    for (int i = 0; i < 65; ++i)
        rig.hop();
    pedal.release();
    pedal.press (rig.s);
    for (int i = 0; i < 65; ++i)
        rig.hop();
    check (rig.stage.waitingForStep(), "second edge renews deadline");
    rig.s.freezeHarmony = false;
    rig.hop();
    rig.hop ({ noteOn (1, 60, 90) });
    check (! rig.stage.harmonyFrozen() && ! rig.stage.waitingForStep(), "cancel while armed never freezes the next note");
}

void stepBow27()
{
    Synth synth (48000, 27);
    const auto sig = synth.render ({ rest (0.3), tone (60.0, 0.9), rest (0.6) }, Timbre());
    for (bool octave : { false, true })
    {
        auto s = int22Settings();
        s.voicing = 10;
        s.voicingVoices = vm::scale::presetMask (10);
        s.doubleString = octave;
        s.freezeStepMode = true;
        vm::ChordFreeze pedal;
        std::vector<float> audio;
        vm::Engine engine;
        bool waiting = false;
        int22Run (sig, s, [&] (vm::Engine& e, double t, vm::Settings& live) {
            pedal.controller (t >= 0.3 && t < 0.31 ? 127 : 0, live);
            waiting |= e.meter().harmonyPending;
        }, &audio, &engine);
        const auto& m = engine.meter();
        check (waiting && ! m.harmonyPending && m.harmonyFrozen && m.triadCount > 0
               && ofRms (audio, 48000, 1.4, 1.7) > 1.0e-3, "CC25 and bow together freeze both outputs (octaves %d)", (int) octave);
    }
}

void soloFx27()
{
    Synth synth (48000, 27);
    auto sig = synth.render ({ rest (0.2), tone (62.0, 1.0), rest (0.8) }, Timbre());
    // Silence before the first stroke must be exact or the room returns the generated noise floor.
    std::fill_n (sig.samples.begin(), 9600, 0.0f);
    for (bool octave : { false, true })
    {
        auto s = baseSettings();
        s.doubleString = octave;
        s.audioHarmony = s.triad = s.dryKill = false;
        s.hallEnabled = true;
        s.hallMix = 0.75f;
        s.hallPreDelayMs = 100.0f;
        s.fxAudioHarmony = false;
        s.fxMidiSolo = true;
        std::vector<float> left;
        int22Run (sig, s, nullptr, &left);
        check (! s.rendersAudio() && ofRms (left, 48000, 0, 2) == 0, "MIDI-only FX produce no audio");
        s.fxAudioSolo = true;
        int22Run (sig, s, nullptr, &left);
        const double dry = ofRms (left, 48000, 0.2, 0.28);
        const double wet = ofRms (left, 48000, 0.6, 1.1);
        const double tail = ofRms (left, 48000, 1.3, 1.7);
        info ("solo hall, octaves %d: before predelay %.6f, playing %.6f, tail %.6f", (int) octave, dry, wet, tail);
        check (s.rendersAudio() && dry == 0 && wet > 0.001 && tail > 0.0001,
               "Solo-only FX returns wet signal and no dry copy (octaves %d)", (int) octave);
        s.hallEnabled = false;
        s.crazyGrains = true;
        s.grainMix = 0.7f;
        s.grainSpace = 1.0f;
        int22Run (sig, s, nullptr, &left);
        check (ofRms (left, 48000, 0.7, 1.8) > 0.0001, "Solo grains with the harmonizer off (octaves %d)", (int) octave);
    }

    vm::Settings old;
    check (vm::settingsfile::fromText ("grainSpace=1\noverlapMs=40\nreleaseMs=500\n", old)
           && std::abs (old.grainSpace - 0.30f) < 1e-6f && old.fxAudioHarmony && ! old.fxAudioSolo
           && ! old.fxMidiSolo && ! old.fxMidiHarmony, "2.6 Space and routing migrate to the original range");
    old.grainDucking = 0.8f;
    old.freezeGraceMs = 233;
    old.fxMidiHarmony = old.fxAudioSolo = true;
    vm::Settings again;
    const auto saved = vm::settingsfile::toText (old);
    check (vm::settingsfile::fromText (saved, again) && saved == vm::settingsfile::toText (again)
           && again.fxMidiHarmony && again.fxAudioSolo && again.grainDucking == old.grainDucking
           && again.freezeGraceMs == 233 && again.grainSpace == old.grainSpace, "2.7 routing round-trip does not rescale Space");
}
}

namespace
{
void openAttack27()
{
    double latency = 0, slowest = 0;
    int cases = 0, wrong = 0, missed = 0;
    for (int open : { 69, 62, 55 })
        for (double rate : { 44100.0, 48000.0 })
            for (double gap : { 4.0, 6.0, 8.0 })
                for (int low : { 55, 34 })
                    for (unsigned seed = 1; seed <= 3; ++seed)
                    {
                        Bleed23Scene sc;
                        sc.sampleRate = rate;
                        sc.open = open;
                        sc.next = open + (open == 62 ? 5 : 9);
                        sc.ringDb = -19;
                        sc.nextDb = sc.ringDb - gap;
                        sc.seed = seed;
                        const auto o = bleed23Run (sc, true, low);
                        checkProtocol (o.run, "onset priority");
                        ++cases;
                        wrong += o.wrongNotes;
                        missed += o.latencyMs < 0;
                        latency += o.latencyMs;
                        slowest = std::max (slowest, o.latencyMs);
                    }
    info ("quiet attacks: %d cases, mean %.2f ms, maximum %.2f ms, %d wrong, %d missed",
          cases, latency / cases, slowest, wrong, missed);
    check (missed == 0 && wrong == 0 && slowest <= 45, "quiet attacks win within 45 ms");

    // Observe the detector before the output decisions, as shown on the pitch graph.
    Bleed23Scene sc;
    sc.sampleRate = 48000;
    sc.ringDb = -19;
    sc.nextDb = -27;
    auto s = int22Settings();
    s.bleedSuppression = true;
    vm::Engine e;
    const auto hops = int22Run (bleed23Render (sc), s, nullptr, nullptr, &e);
    int observed = 0, errors = 0;
    for (const auto& h : hops)
        if (h.t > sc.bowSec + 0.045 && h.t < sc.bowSec + 0.25)
        {
            ++observed;
            errors += std::abs (h.detected - sc.next) >= 0.5;
        }
    check (e.bleedGuard().onsetHops() > 0 && observed > 100 && errors == 0,
           "pitch graph follows the new bow without jumping (%d bad hops out of %d)", errors, observed);
}
}
