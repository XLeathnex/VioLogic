// ViolinMIDI - R12: physical MPE Lower Zone, after the two MIDI switches.
#pragma once

inline void mpe26Engine()
{
    vm::Settings s;
    check (vm::settingsfile::fromText ("mpe=1\ntriadChannel=8\n", s) && s.mpe && ! s.lowerZone(),
           "R12: legacy MPE presets keep their fixed harmony channel");
    s.mpeLower = s.mpeTimbre = s.triad = true;
    s.dynamics = vm::DynamicsMode::Fixed; // pressure must not depend on CC11
    vm::Settings back;
    check (vm::settingsfile::fromText (vm::settingsfile::toText (s), back) && back.lowerZone() && back.mpeTimbre,
           "R12: Lower Zone and CC74 persist in a sound preset");

    for (double rate : { 44100.0, 48000.0 })
    {
        auto bow = tone (60.13, 0.6, -34);
        bow.vibratoDepth = 0.19;
        bow.levelEndDb = -15;
        const auto sig = Synth (rate, 22).render ({ rest (0.03), bow, tone (64.19, 0.3), rest (0.4) }, Timbre());
        const auto r = mo22Run (sig, [&] (double) { return s; });

        int msb[16] = {}, lsb[16] = {}, range[16] = {}, notes[16] = {}, zones = 0, unzones = 0;
        bool harmony[16] = {};
        int melodyNotes = 0, chordNotes = 0, bends = 0, timbre = 0;
        int minPressure = 127, maxPressure = 0;
        long long previous = -1;
        for (const auto& te : r.events)
        {
            const auto& e = te.event;
            const int ch = e.bytes[0] & 15, type = e.bytes[0] & 240, a = e.bytes[1], b = e.bytes[2];
            check (te.sample >= previous, "R12: events in sample order");
            previous = te.sample;
            check (e.size == (type == 0xd0 ? 2 : 3) && a < 128 && b < 128, "R12: MIDI framing");
            if (type == 0xb0)
            {
                if (a == 101) msb[ch] = b;
                if (a == 100) lsb[ch] = b;
                if (a == 6 && msb[ch] == 0)
                {
                    if (ch == 0 && lsb[ch] == 6)
                    {
                        zones += b == 15;
                        unzones += b == 0;
                    }
                    else if (ch != 0 && lsb[ch] == 0 && b == 48)
                        ++range[ch];
                }
                if (a == 74 && notes[ch] && b > 0 && b < 127)
                    ++timbre;
            }
            if (type == 0x90 && b)
            {
                check (ch && zones == 1 && range[ch] == 1 && msb[ch] == 127 && lsb[ch] == 127,
                       "R12: configured member and null RPN before note");
                check (! notes[ch], "R12: member %d already occupied by %d", ch + 1, notes[ch]);
                notes[ch] = a;
                harmony[ch] = e.harmony;
                if (e.harmony) ++chordNotes; else ++melodyNotes;
            }
            if (type == 0x80 || (type == 0x90 && ! b))
            {
                check (ch && notes[ch] == a && e.harmony == harmony[ch], "R12: exact off for note %d on member %d", a, ch + 1);
                notes[ch] = 0;
            }
            if (type == 0xe0 && (a || b != 64))
            {
                check (! e.harmony && (! notes[ch] || ! harmony[ch]), "R12: melody bends cannot detune chord tones");
                ++bends;
            }
            if (type == 0xd0 && notes[ch] && ! e.harmony)
            {
                minPressure = std::min (minPressure, a);
                maxPressure = std::max (maxPressure, a);
            }
        }
        check (zones == 1 && unzones == 1, "R12: exactly one setup and teardown");
        for (int ch = 1; ch < 16; ++ch)
            check (range[ch] == 1 && ! notes[ch], "R12: member %d got its range and all offs", ch + 1);
        check (r.stuck == 0 && melodyNotes >= 2 && chordNotes >= 4 && bends > 1, "R12: melody, bends and chord notes");
        check (timbre > 1 && maxPressure - minPressure > 25, "R12: Y and Z follow the signal with fixed velocity");

        const auto switched = mo22Run (sig, [s] (double t) mutable {
            s.mpeTimbre = false;
            s.freezeHarmony = t > 0.15 && t < 0.47;
            s.mpeLower = t < 0.3 || t >= 0.5;
            s.mpe = t < 0.42 || t >= 0.5;
            s.midiMain = t < 0.6 || t > 0.8;
            s.midiHarmony = t < 0.78;
            return s;
        });
        check (! switched.stuck, "R12: no hanging note after freeze, mode and output changes");
        for (const auto& te : switched.events)
            check ((te.event.bytes[0] & 240) != 0xb0 || te.event.bytes[1] != 74, "R12: CC74 is optional");
    }
}

inline void mpe26Allocator()
{
    vm::MpeOutput router;
    vm::OutputStage stage;
    vm::Settings s;
    s.mpe = s.mpeLower = true;
    router.prepare (48000.0);
    stage.prepare (750.0);
    vm::MidiEventList out, logical;
    router.start (out);
    out.clear();
    float block[64] = {};
    auto input = [&] (int type, int i)
    {
        vm::MidiEvent e;
        e.bytes[0] = (uint8_t) (type | (i % 3 == 0 ? 0 : i % 15 + 1));
        e.bytes[1] = (uint8_t) (48 + i);
        e.bytes[2] = (uint8_t) (type == 0x90 ? 83 : 0);
        logical.push_back (e);
    };
    for (int i = 0; i < 17; ++i) input (0x90, i);
    for (int i = 0; i < 17; ++i) input (0x80, i);
    router.hop (logical, s, stage, block, 64, -18.0f, 0, out);
    int ons = 0, offs = 0, notes[16] = {};
    for (const auto& e : out)
    {
        const int ch = e.bytes[0] & 15;
        if ((e.bytes[0] & 240) == 0x90)
        {
            check (ch == ons % 15 + 1 && ! notes[ch], "R12: free member allocated round robin");
            notes[ch] = e.bytes[1];
            ++ons;
        }
        if ((e.bytes[0] & 240) == 0x80)
        {
            check (notes[ch] == e.bytes[1], "R12: stealing ends old note and ignores its later off");
            notes[ch] = 0;
            ++offs;
        }
    }
    check (ons == 17 && offs == 17, "R12: all notes paired even under exhaustion");

    // R4i: the root in the chord is independent from the two companions.
    // The logical channel-wide CC must only be scaled after allocation.
    s.triad = s.rootInHarmony = true;
    s.triadChannel = 1;
    s.voicing = vm::scale::kFreeVoicing;
    s.harmonyOffset = -0.5f;
    vm::MidiEvent in[] = { { 0, 3, { 0xb0, 11, 100 } }, { 0, 3, { 0x90, 60, 84 } } };
    logical.clear();
    out.clear();
    router.reset();
    stage.process (in, 2, -18.0f, s, 0, logical);
    router.hop (logical, s, stage, block, 64, -18.0f, 0, out);
    int cc11[16] = {}, roots = 0, companions = 0, pressureCount = 0;
    bool rootMember[16] = {};
    for (const auto& e : out)
    {
        const int ch = e.bytes[0] & 15;
        if ((e.bytes[0] & 240) == 0xb0 && e.bytes[1] == 11)
            cc11[ch] = e.bytes[2];
        if ((e.bytes[0] & 240) == 0x90)
        {
            const bool root = e.bytes[1] == 60;
            rootMember[ch] = root;
            check (e.bytes[2] == (root ? 84 : 42) && cc11[ch] == (root ? 100 : 50),
                   "R12: note %d velocity %d, CC11 %d, root stays unattenuated", e.bytes[1], e.bytes[2], cc11[ch]);
            if (root) ++roots; else ++companions;
        }
        if ((e.bytes[0] & 240) == 0xd0)
        {
            ++pressureCount;
            check (e.bytes[1] == (rootMember[ch] ? 109 : 55),
                   "R12: channel pressure on member %d preserves melody and unison", ch + 1);
        }
    }
    check (roots == 2 && companions == 2 && pressureCount == 4, "R12: separate members for melody, root and both companions");
    s.harmonyOffset = -0.25f;
    logical.clear();
    out.clear();
    stage.process (nullptr, 0, -18.0f, s, 0, logical);
    router.hop (logical, s, stage, block, 64, -18.0f, 0, out);
    check (out.size() == 2, "R12: a live offset change only adjusts companion controllers");
    for (const auto& e : out)
        check ((e.bytes[0] & 240) == 0xb0 && e.bytes[1] == 11 && e.bytes[2] == 75
                && ! rootMember[e.bytes[0] & 15], "R12: live companion CC11, no retrigger");

    // At the same pitch and level, moving the centroid from 375 to 3000 Hz
    // must move CC74. Both frequencies lie exactly on FFT bins at 48 kHz.
    stage.reset();
    router.reset();
    s.triad = false;
    s.mpeTimbre = true;
    logical.clear();
    stage.process (in, 2, -18.0f, s, 0, logical);
    for (int bin : { 4, 32 })
    {
        float samples[512];
        for (int i = 0; i < 512; ++i)
            samples[i] = (float) std::sin (2 * kPi * i * bin / 512);
        out.clear();
        router.hop (logical, s, stage, samples, 512, -18.0f, 0, out);
        logical.clear();
        int value = -1;
        for (const auto& e : out)
            if (e.bytes[0] == 0xb1 && e.bytes[1] == 74)
                value = e.bytes[2];
        check (std::abs (value - (bin == 4 ? 10 : 76)) <= 1, "R12: centroid bin %d gives CC74 = %d", bin, value);
    }
}
