// Harmony offset and randomized MIDI output invariants.
// Included by test_main.cpp right after test_stage2.h, inside the same anonymous
// namespace; uses StageRig, TrackerSim and the helpers of test_stage.h and
// test_stage2.h.
#pragma once

//==============================================================================
// Helpers.

/** The value the stage should send on the harmony channel for `v` (1 + offset, the offset as a float). */
inline int s3Scaled (int v, float offset)
{
    const float o = std::min (0.0f, std::max (-0.5f, offset));
    return o >= 0.0f ? v : (int) std::lround ((float) v * (1.0f + o));
}

inline void harmonyOffsetTests()
{
    for (float offset : { 0.0f, -0.1f, -0.25f, -0.3f, -0.5f })
    {
        char name[80];
        std::snprintf (name, sizeof (name), "harmony offset %.2f", (double) offset);
        for (int vel : { 1, 2, 3, 5, 15, 64, 90, 100, 127 })
        {
            StageRig rig (name);
            rig.s.triad = true;
            rig.s.rootInHarmony = false;
            rig.s.harmonyOffset = offset;
            rig.hop ({ cc (1, 1, 100), cc (1, 2, 50), cc (1, 11, vel), noteOn (1, 60, vel) });
            const int expected = std::max (1, s3Scaled (vel, offset));
            for (const vm::MidiEvent& e : rig.last)
            {
                if (stIsOn (e) && stChannel (e) == 2)
                    check (e.bytes[2] == expected, "%s: velocity %d: harmony note-on %s, expected velocity %d", rig.where().c_str(), vel, stText (e).c_str(), expected);
                if (stIsOn (e) && stChannel (e) == 1)
                    check (e.bytes[2] == vel, "%s: main velocity unchanged, found %s", rig.where().c_str(), stText (e).c_str());
            }
            s2Cc (rig, "CC1 scaled", 2, 1, s3Scaled (100, offset));
            s2Cc (rig, "CC2 scaled", 2, 2, s3Scaled (50, offset));
            s2Cc (rig, "CC11 scaled", 2, 11, s3Scaled (vel, offset));
            s2Cc (rig, "main CC11 unscaled", 1, 11, vel);
            rig.s.triad = false;
            rig.hop();
            s2Cc (rig, "hand-back CC1 neutral", 2, 1, 0);
            s2Cc (rig, "hand-back CC2 neutral, not scaled", 2, 2, 127);
            s2Cc (rig, "hand-back CC11 neutral, not scaled", 2, 11, 127);
        }
    }
    {   // R4i: a root even on the separate channel keeps its original velocity and expression.
        StageRig rig ("R4i: unison and two companions");
        rig.s.triad = rig.s.rootInHarmony = true;
        rig.s.harmonyOffset = -0.25f;
        rig.hop ({ cc (1, 11, 92), noteOn (1, 60, 100) });
        rig.soundingNow ("root and companions", "1:60 2:60 2:64 2:67");
        s2Cc (rig, "CC11 shared with unison unchanged", 2, 11, 92);
        for (const auto& event : rig.last)
            if (stIsOn (event))
                check (event.bytes[2] == (event.bytes[1] == 60 ? 100 : 75), "only companions attenuated");
    }
    {   // offset 0 is the old behaviour: identical output
        StageRig a ("offset 0 vs default"), b ("offset 0 vs default");
        a.s.triad = b.s.triad = true;
        b.s.harmonyOffset = 0.0f;
        a.s.harmonyOffset = 0.3f;   // clamped to 0
        TrackerSim t;
        std::mt19937 rng (7);
        for (int h = 0; h < 3000; ++h)
        {
            Events in;
            const int r = (int) (rng() % 100);
            if (t.note < 0 && r < 5) t.start (in, 55 + (int) (rng() % 20), 1 + (int) (rng() % 127), 8192, (int) (rng() % 128));
            else if (t.note >= 0 && r < 8) t.change (in, 55 + (int) (rng() % 20), 1 + (int) (rng() % 127), 8192 + (int) (rng() % 2000) - 1000);
            else if (t.note >= 0 && r < 10) t.stop (in);
            else if (r < 30) in.push_back (cc (1, (int) (rng() % 3) == 0 ? 1 : 11, (int) (rng() % 128)));
            a.hop (in);
            b.hop (in);
            check (stList (a.last) == stList (b.last), "offset +0.3 (clamped) and 0: outputs differ at hop %d: %s vs %s", h, stList (a.last).c_str(), stList (b.last).c_str());
            if (stList (a.last) != stList (b.last)) break;
        }
    }
    {   // changed mid-note: update expression before the next tracker event
        StageRig rig ("offset changed mid-note");
        rig.s.triad = true;
        rig.s.rootInHarmony = false;
        rig.hop ({ cc (1, 11, 100), noteOn (1, 60, 100) });
        s2Cc (rig, "before", 2, 11, 100);
        rig.s.harmonyOffset = -0.5f;
        rig.hop();
        s2Cc (rig, "held controller updated immediately", 2, 11, 50);
        rig.hop ({ cc (1, 11, 80) });
        s2Cc (rig, "next controller scaled", 2, 11, 40);
        rig.hop ({ noteOn (1, 62, 100), noteOff (1, 60) });
        for (const vm::MidiEvent& e : rig.last)
            if (stIsOn (e) && stChannel (e) == 2)
                check (e.bytes[2] == 50, "%s: next harmony velocity 50 expected, found %s", rig.where().c_str(), stText (e).c_str());
    }
    {   // clamped below -0.5
        StageRig rig ("offset -0.9 clamped");
        rig.s.triad = true;
        rig.s.rootInHarmony = false;
        rig.s.harmonyOffset = -0.9f;
        rig.hop ({ cc (1, 11, 100), noteOn (1, 60, 100) });
        s2Cc (rig, "CC11 at half", 2, 11, 50);
        for (const vm::MidiEvent& e : rig.last)
            if (stIsOn (e) && stChannel (e) == 2)
                check (e.bytes[2] == 50, "%s: velocity 50 expected, found %s", rig.where().c_str(), stText (e).c_str());
    }
    {   // mpe: harmony on its own channel inside the zone, scaled as well
        StageRig rig = s2MpeRig ("offset, mpe");
        rig.s.triad = true;
        rig.s.triadChannel = 16;
        rig.s.rootInHarmony = false;
        rig.s.harmonyOffset = -0.5f;
        rig.hop();
        rig.hop ({ cc (1, 11, 100), noteOn (1, 60, 100) });
        s2Cc (rig, "harmony CC11", 16, 11, 50);
        s2Cc (rig, "main CC11", 2, 11, 100);
    }
}

//==============================================================================
// Fuzz: invariants after every hop, nothing left at the end.
inline void stageRandom3()
{
    const unsigned seeds[] = { 3, 77, 4242, 65537 };
    const int hopsPerSeed = 80000;
    const float ranges[] = { 0.5f, 1.0f, 2.0f, 12.0f, 48.0f };
    const float offsets[] = { 0.0f, -0.1f, -0.25f, -0.5f, -0.8f, 0.3f };
    long long totalHops = 0;
    int r0Hops = 0, mpeHops = 0, frozenHops = 0;

    for (unsigned seed : seeds)
    {
        std::mt19937 rng (seed);
        auto pick = [&rng] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };
        std::normal_distribution<float> levelDist (-48.0f, 8.0f);

        char name[64];
        std::snprintf (name, sizeof (name), "random 3, seed %u", seed);
        StageRig rig (name);
        TrackerSim tracker;
        double semis = 0.0;
        const int startFailures = gFailuresInTest;
        bool clean = true;

        auto allOff = [] (const vm::Settings& c) { return ! c.keyFilter && ! c.pentaFilter && ! c.triad && ! c.mpe && ! c.freezeSolo && ! c.freezeHarmony; };

        for (int h = 0; h < hopsPerSeed && gFailuresInTest - startFailures < 20; ++h)
        {
            Events in;
            const vm::Settings before = rig.s;
            if (pick (0, 120) == 0)
            {
                switch (pick (0, 19))
                {
                    case 0: rig.s.keyFilter = pick (0, 2) != 0; break;
                    case 1: rig.s.keyRoot = pick (0, 11); break;
                    case 2: rig.s.scaleMode = pick (-1, 13); break;
                    case 3: rig.s.pentatonic = pick (0, 2) == 0; break;
                    case 4: rig.s.pentaSustain = pick (0, 1) != 0; break;
                    case 5: rig.s.triad = pick (0, 2) != 0; break;
                    case 6: rig.s.triadChannel = pick (0, 3) == 0 ? rig.s.midiChannel : pick (1, 16); break;
                    case 7: rig.s.voicing = pick (0, 12); break;
                    case 8: rig.s.harmonyMode = pick (0, 1) ? vm::HarmonyMode::Chromatic : vm::HarmonyMode::Diatonic; break;
                    case 9:
                    {
                        uint64_t m = 0;
                        const int bits = pick (0, 14);
                        for (int b = 0; b < bits; ++b) m |= 1ull << pick (0, pick (0, 1) ? 48 : 63);
                        if (pick (0, 1)) rig.s.freeVoicing = m;
                        else { rig.s.voicingVoices = m; rig.s.voicingEdited = pick (0, 1) != 0; }
                        break;
                    }
                    case 10: rig.s.mpe = pick (0, 2) == 0; break;
                    case 11: rig.s.freezeSolo = pick (0, 2) == 0; break;
                    case 12: rig.s.freezeHarmony = pick (0, 2) == 0; break;
                    case 13: rig.s.gateOffDb = (float) pick (-70, -40); break;
                    case 14:
                    {
                        const int ch = pick (1, 4);
                        if (ch != rig.s.midiChannel)
                        {
                            tracker.moveChannel (in, ch);
                            rig.s.midiChannel = ch;
                            semis = 0.0;
                        }
                        break;
                    }
                    case 15: rig.s.bendRangeSemis = ranges[pick (0, 4)]; break;
                    case 16: rig.s.rootInHarmony = pick (0, 1) != 0; break;
                    case 17: rig.s.pentaFilter = pick (0, 1) != 0; break;
                    case 18: rig.s.harmonyOffset = offsets[pick (0, 5)]; break;
                    default:
                        rig.s.keyFilter = rig.s.pentaFilter = rig.s.triad = rig.s.mpe = rig.s.freezeSolo = rig.s.freezeHarmony = false;
                        break;
                }
            }

            const double range = rig.s.bendRangeSemis;
            auto dyn = [&] () { return pick (0, 2) == 0 ? -1 : pick (1, 127); };
            const int a = pick (0, 999);
            if (tracker.note < 0 && a < 40)
            {
                semis = (pick (0, 200) - 100) * 0.006;
                tracker.moveBend (in, bendValue (semis, range));
                const int d = dyn();
                if (d >= 0) in.push_back (cc (tracker.channel, pick (0, 1) ? 11 : pick (1, 2), d));
                in.push_back (noteOn (tracker.channel, pick (55, 80), pick (1, 127)));
                tracker.note = in.back().bytes[1];
            }
            else if (tracker.note >= 0 && a < 55)
            {
                int n = pick (55, 80);
                if (n == tracker.note) ++n;
                semis = (pick (0, 200) - 100) * 0.006;
                tracker.moveBend (in, bendValue (semis, range));
                const int d = dyn();
                if (d >= 0) in.push_back (cc (tracker.channel, pick (0, 1) ? 11 : pick (1, 2), d));
                if (pick (0, 3) == 0) in.push_back (cc (tracker.channel, 1, pick (0, 127)));
                in.push_back (noteOn (tracker.channel, n, pick (1, 127)));
                in.push_back (noteOff (tracker.channel, tracker.note));
                tracker.note = n;
            }
            else if (tracker.note >= 0 && a < 75)
            {
                tracker.stop (in);
                if (pick (0, 2) == 0) in.push_back (cc (tracker.channel, 11, 127));
            }
            else if (a < 450)
            {
                semis = std::max (-range, std::min (range, semis + (pick (0, 200) - 100) * 0.004));
                tracker.moveBend (in, bendValue (semis, range));
            }
            else if (a < 520)
            {
                const int number = pick (0, 2) == 0 ? 2 : (pick (0, 1) ? 1 : 11);
                in.push_back (cc (tracker.channel, number, number == 11 ? pick (1, 127) : pick (0, 127)));
            }
            else if (a < 530)
                in.push_back (cc (tracker.channel, 7, pick (0, 127)));

            rig.level = levelDist (rng);
            const int failuresBefore = gFailuresInTest;
            rig.hop (in);
            ++totalHops;
            frozenHops += rig.stage.frozenNote() >= 0 ? 1 : 0;
            mpeHops += rig.s.mpe ? 1 : 0;

            auto context = [&] () {
                char b[900];
                const vm::Settings& c = rig.s;
                std::snprintf (b, sizeof (b), "\n          seed %u hop %d; settings: filter %d root %d mode %d penta %d sustain %d triad %d triadCh %d voicing %d hmode %d "
                                              "mpe %d fzS %d fzH %d mainCh %d range %.1f gateOff %.0f offset %.2f, level %.1f dB\n          in: %s\n          out: %s\n          sounding: %s",
                               seed, h, (int) c.keyFilter, c.keyRoot, c.scaleMode, (int) c.pentatonic, (int) c.pentaSustain, (int) c.triad, c.triadChannel, c.voicing,
                               (int) c.harmonyMode, (int) c.mpe, (int) c.freezeSolo, (int) c.freezeHarmony, c.midiChannel,
                               (double) c.bendRangeSemis, (double) c.gateOffDb, (double) c.harmonyOffset, (double) rig.level,
                               stList (in).c_str(), stList (rig.last).c_str(), rig.soundingText().c_str());
                return std::string (b);
            };

            if (gFailuresInTest > failuresBefore)
                info ("context of the failure above:%s", context().c_str());

            // R0: with everything off, nothing left from before, the output is the input
            const bool off = allOff (rig.s) && allOff (before);
            if (! off)
                clean = false;
            else if (! clean && ! rig.stage.isSounding() && rig.countAll() == 0 && tracker.note < 0 && rig.stage.triadCount() == 0)
                clean = true;
            else if (clean)
            {
                ++r0Hops;
                Events expected = in;
                for (vm::MidiEvent& e : expected) e.sampleOffset = rig.offset;
                bool same = rig.last.size() == expected.size();
                for (size_t i = 0; same && i < expected.size(); ++i)
                    same = rig.last[i].size == expected[i].size && std::memcmp (rig.last[i].bytes, expected[i].bytes, 3) == 0;
                if (! same)
                    check (false, "%s: R0: expected the input unchanged: %s, found %s%s", rig.where().c_str(), stList (expected).c_str(), stList (rig.last).c_str(), context().c_str());
            }

            const vm::Settings& c = rig.s;
            if (rig.countOn (1) > 0 && c.mpe && before.mpe && ! (c.triad && c.triadChannel == 1)
                && ! c.freezeHarmony && ! before.freezeHarmony && ! c.freezeSolo && ! before.freezeSolo)
                check (false, "%s: mpe: a note on channel 1 (not the harmony channel), found %s%s", rig.where().c_str(), rig.soundingText().c_str(), context().c_str());
        }

        rig.s.freezeSolo = rig.s.freezeHarmony = false;
        rig.hop();
        Events in;
        if (tracker.note >= 0) tracker.stop (in);
        rig.hop (in);
        rig.level = -90.0f;
        rig.hop();
        rig.soundingNow ("end: no notes left before releaseAll", "");
        rig.releaseAll();
        rig.soundingNow ("end: freeze off, tracker off, releaseAll", "");
        for (int ch = 0; ch < 16; ++ch)
        {
            check (rig.lastBend[ch] < 0 || rig.lastBend[ch] == 8192, "%s: end: bend on channel %d left at %d (seed %u)", rig.where().c_str(), ch + 1, rig.lastBend[ch], seed);
            check (rig.lastCc11[ch] != 0, "%s: end: CC11 on channel %d left at 0 - the next note there would be silent (seed %u)", rig.where().c_str(), ch + 1, seed);
        }
        check (! rig.stage.isSounding() && rig.stage.triadCount() == 0 && rig.stage.frozenNote() < 0, "%s: end: stage still reports a note", rig.where().c_str());
    }
    info ("%lld hops over %d seeds; R0 checked on %d hops, %d with a frozen solo note, %d with mpe", totalHops,
          (int) (sizeof (seeds) / sizeof (seeds[0])), r0Hops, frozenHops, mpeHops);
}
