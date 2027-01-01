// Independent solo and chord pedals, MIDI ownership and audible Solo Wet loops.
#pragma once

namespace
{
void independentFreeze31()
{
    StageRig rig = s2HarmonyRig ("Independent Hold / Step");
    rig.s.freezeSoloStepMode = rig.s.freezeStepMode = true;
    rig.s.freezeSoloGraceMs = 100;
    rig.s.freezeGraceMs = 300;
    vm::ChordFreeze solo, chords;
    auto press = [&] (bool main)
    {
        auto& pedal = main ? solo : chords;
        check (! pedal.controller (60, rig.s, main), "ignore half-pressed pedal");
        check (pedal.controller (127, rig.s, main), "first edge");
        check (! pedal.controller (127, rig.s, main), "duplicate edge");
        pedal.controller (0, rig.s, main);
    };
    rig.hop();
    press (true);
    press (false);
    for (int i = 0; i < 75; ++i)
        rig.hop();
    check (rig.stage.waitingForSoloStep() && rig.stage.waitingForStep(), "both pedals await a note");
    rig.hop ({ noteOn (1, 60, 90) });
    rig.hop ({ noteOff (1, 60) });
    rig.soundingNow ("both captured on last tick", "1:60 2:60 2:64 2:67");
    rig.hop ({ noteOn (1, 62, 90) });
    press (true);
    rig.hop();
    rig.soundingNow ("only Solo retaken", "1:62 2:60 2:64 2:67");
    press (false);
    rig.hop();
    rig.hop ({ noteOff (1, 62) });
    rig.soundingNow ("chords retaken", "1:62 2:62 2:65 2:69");
    press (true);
    press (false);
    for (int i = 0; i < 76; ++i)
        rig.hop();
    check (! rig.stage.waitingForSoloStep() && rig.stage.waitingForStep(), "independent deadlines");
    rig.soundingNow ("only Solo expired", "2:62 2:65 2:69");
    rig.hop ({ noteOn (1, 60, 90) });
    rig.hop ({ noteOff (1, 60) });
    rig.soundingNow ("late note is free on Solo", "2:60 2:64 2:67");
    vm::Settings saved;
    check (vm::settingsfile::fromText (vm::settingsfile::toText (rig.s), saved)
        && saved.freezeSoloStepMode && saved.freezeStepMode && saved.freezeSoloGraceMs == 100
        && saved.freezeGraceMs == 300 && ! saved.freezeSolo && ! saved.freezeHarmony
        && ! saved.freezeSoloStep && ! saved.freezeHarmonyStep, "save modes and delays, never live state");

    rig.s.freezeSoloGraceMs = 0;
    press (true);
    rig.hop();
    check (! rig.stage.waitingForSoloStep() && rig.stage.frozenNote() < 0, "zero grace expires immediately");
    rig.s.freezeSoloGraceMs = 50;
    press (true);
    rig.hop();
    rig.s.freezeSoloStepMode = false;
    for (int i = 0; i < 100; ++i)
        rig.hop();
    rig.hop ({ noteOn (1, 62, 90) });
    rig.hop ({ noteOff (1, 62) });
    rig.soundingNow ("pending Solo Step becomes Hold", "1:62 2:60 2:64 2:67");
    press (true);
    rig.hop();
    rig.soundingNow ("release Solo Hold", "2:60 2:64 2:67");
}

void soloFreezeAudio31()
{
    constexpr int fs = 44100, n = 128;
    vm::Engine engine;
    engine.prepare (fs);
    vm::Settings s;
    s.enabled = s.audioSolo = s.soloExplicit = true;
    s.audioHarmony = s.triad = s.dryKill = s.midiMain = s.midiHarmony = false;
    s.freezeSoloStepMode = true;
    s.freezeSoloGraceMs = 0;
    vm::ChordFreeze pedal;
    vm::MidiEventList events;
    float in[n] {}, l[n], r[n], dry[n], wet[n];
    vm::AudioBuses buses;
    buses.left[0] = dry;
    buses.left[1] = wet;
    float prev = 0, jump = 0;
    int crossings[2] {};
    double energy[2] {};
    for (int pos = 0; pos < fs * 1.7; pos += n)
    {
        for (double t : { .30, 1.10, 1.45 })
            if (pos <= t * fs && pos + n > t * fs)
            {
                pedal.press (s, true);
                pedal.release();
            }
        for (int i = 0; i < n; ++i)
        {
            const double t = (double) (pos + i) / fs;
            const double hz = t < .45 ? 440 : t >= .75 && t < 1.20 ? 587.33 : 0;
            in[i] = (float) (.1 * std::sin (6.28318530718 * hz * t));
        }
        events.clear();
        engine.process (in, n, s, events, l, r, &buses);
        for (int i = 0; i < n; ++i)
        {
            const double t = (double) (pos + i) / fs;
            const int j = t >= .54 && t < .69 ? 0 : t >= 1.25 && t < 1.40 ? 1 : -1;
            if (j >= 0)
            {
                check (dry[i] == 0 && l[i] == wet[i] && r[i] == wet[i], "only Solo Wet is held");
                energy[j] += wet[i] * wet[i];
                if (prev <= 0 && wet[i] > 0) ++crossings[j];
            }
            if (t > .28) jump = std::max (jump, std::abs (wet[i] - prev));
            if (t > 1.55) check (wet[i] == 0, "release returns to silent input");
            prev = wet[i];
        }
    }
    info ("solo wet: rising crossings %d / %d, largest sample delta %.5f", crossings[0], crossings[1], jump);
    check (energy[0] > 1 && energy[1] > 1 && std::abs (crossings[0] - 66) <= 1
        && std::abs (crossings[1] - 88) <= 1, "correct pitch and audible loop across rests");
    check (jump < .035f, "smooth takeover, seams, replacement and release");
    check (engine.meter().frozenNote < 0 && ! engine.meter().soloPending && engine.meter().soloStep == 3,
           "last silent press ends audio and clears the indicator");
}
} // namespace
