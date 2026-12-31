// End-to-end MIDI routing plus deterministic collision and panic cases.
#pragma once

inline void midiEffectsRoutes()
{
    for (bool lower : { false, true })
        for (int mask = 0; mask < 4; ++mask)
        {
            vm::Settings s;
            s.triad = true;
            s.triadChannel = 2;
            s.mpe = s.mpeLower = lower;
            s.fxMidiSolo = (mask & 1) != 0;
            s.fxMidiHarmony = (mask & 2) != 0;
            s.crazyGrains = s.hallEnabled = true;
            s.grainMix = 0.8f;
            s.hallMix = 0.5f;
            s.grainActivity = 0.9f;
            s.grainTimeMs = 80;
            s.grainOctaves = true;
            const auto sig = Synth (lower ? 44100 : 48000, 25).render (
                { rest (0.03), tone (60, 0.5), tone (72, 0.32), rest (0.2) }, Timbre());
            const auto run = mo22Run (sig, [s] (double t) mutable {
                s.midiMain = t < 0.69;
                s.midiHarmony = t < 0.74;
                return s;
            });
            int hall[16] = {}, plays[2] = {}, sends[2] = {}, active = 0;
            int notes[16][128] = {};
            long long previous = -1;
            for (const auto& te : run.events)
            {
                const auto& e = te.event;
                const int ch = e.bytes[0] & 15, type = e.bytes[0] >> 4, a = e.bytes[1], b = e.bytes[2];
                check (te.sample >= previous, "MIDI FX: ordered events");
                previous = te.sample;
                if (type == 11 && a == 91)
                {
                    check (! lower || ch != 0, "MIDI FX: no global CC91 on Lower Zone");
                    hall[ch] = b;
                    if (b == 64)
                        ++sends[e.harmony];
                }
                if (type == 9 && b > 0)
                {
                    check (! notes[ch][a], "MIDI FX: duplicate note-on on %d:%d", ch + 1, a);
                    notes[ch][a] = e.particle ? 2 : 1;
                    const bool routed = e.harmony ? s.fxMidiHarmony : s.fxMidiSolo;
                    check (hall[ch] == (routed ? 64 : 0), "MIDI FX: CC91 on %d before note %d", ch + 1, a);
                    if (e.particle)
                    {
                        ++plays[e.harmony];
                        ++active;
                        check (active <= 8 && routed, "MIDI FX: bounded and routed to the chosen part");
                    }
                }
                if (type == 8 || (type == 9 && ! b))
                {
                    check (notes[ch][a] == (e.particle ? 2 : 1), "MIDI FX: exact note-off on %d:%d", ch + 1, a);
                    notes[ch][a] = 0;
                    if (e.particle)
                        --active;
                }
            }
            check (! active && ! run.stuck, "MIDI FX: no particles or source notes left");
            for (int k = 0; k < 2; ++k)
            {
                const bool on = k == 0 ? s.fxMidiSolo : s.fxMidiHarmony;
                check ((plays[k] > 0) == on && (sends[k] > 0) == on,
                       "MIDI FX: lower %d mask %d part %d plays %d sends %d", lower, mask, k, plays[k], sends[k]);
            }
        }
}

inline void midiEffectsSafety()
{
    vm::Settings s;
    s.fxMidiSolo = s.hallEnabled = s.crazyGrains = s.grainOctaves = true;
    s.grainMix = 1.0f;
    s.grainRepeat = 1.0f;
    s.grainTimeMs = 80;
    vm::MidiEffects fx;
    vm::MidiEventList out;
    out.reserve (vm::MidiEffects::extraEvents + 8);
    fx.hop ({ noteOn (1, 60, 96) }, s, 750, true, 0, out);
    check (out.size() == 3 && out.back().particle && out.back().bytes[1] == 72, "MIDI FX: first octave and CC91");
    out.clear();
    fx.hop ({ noteOff (1, 60), noteOn (1, 72, 100) }, s, 750, true, 0, out);
    check (out.size() == 3 && out[1].particle && stIsOff (out[1]) && ! out[2].particle && stIsOn (out[2]),
           "MIDI FX: release the grain before a real note reuses its key");
    out.clear();
    for (int hop = 0; hop < 100; ++hop)
        fx.hop ({}, s, 750, true, 0, out);
    fx.stop (0, out);
    check (out.size() >= 3 && stIsOff (out[out.size() - 2]) && out.back().bytes[1] == 91 && ! out.back().bytes[2],
           "MIDI FX: panic ends the grain and neutralises the send");
    for (int mode = 0; mode < 5; ++mode)
    {
        s.grainMode = mode;
        s.grainDucking = 1;
        s.grainActivity = 1;
        fx.reset();
        out.clear();
        fx.hop ({ noteOn (1, 60, 100) }, s, 750, true, 0, out);
        int active = 0, quiet = 0;
        for (int hop = 0; hop < 1600; ++hop)
        {
            out.clear();
            fx.hop (hop == 450 ? vm::MidiEventList { noteOff (1, 60) } : vm::MidiEventList {},
                    s, 750, hop < 450, 0, out);
            for (const auto& e : out)
                if (e.particle && stIsOn (e))
                {
                    check (e.bytes[1] % 12 == 0, "MIDI FX: octave lock");
                    if (hop > 300 && hop < 450) active = e.bytes[2];
                    if (hop > 450) quiet = std::max (quiet, (int) e.bytes[2]);
                    check (hop < 1200, "MIDI FX: repeats terminate");
                }
        }
        check (active > 0 && quiet > active, "MIDI FX: mode %d ducks during play (%d vs %d)", mode, active, quiet);
    }
}
