// R11: exercise the chord palette at the MIDI boundary and at the audio frame.
#pragma once

void smartPalette26()
{
    using C = vm::SmartChord;
    struct Example { C chord; int note; const char* expected; };
    const Example examples[] = {
        { C::Triad,   60, "1:60 2:60 2:64 2:67" },
        { C::Sus2,    60, "1:60 2:60 2:62 2:67" },
        { C::Sus4,    60, "1:60 2:60 2:65 2:67" },
        { C::Seventh, 60, "1:60 2:60 2:64 2:67 2:71" },
        { C::Seventh, 62, "1:62 2:62 2:65 2:69 2:72" },
        { C::Seventh, 67, "1:67 2:67 2:71 2:74 2:77" },
        { C::Ninth,   60, "1:60 2:60 2:64 2:67 2:71 2:74" },
        { C::Add9,    60, "1:60 2:60 2:64 2:67 2:74" },
    };
    for (const auto& ex : examples)
    {
        StageRig r ("R11a");
        r.s.triad = r.s.smartVoicing = true;
        r.s.smartChord = ex.chord;
        r.hop ({ noteOn (1, ex.note, 80) });
        r.soundingNow ("chord palette in C", ex.expected);
        r.hop ({ noteOff (1, ex.note) });
        r.soundingNow ("all ended", "");
    }

    StageRig r ("R11b");
    r.s.triad = r.s.smartVoicing = true;
    r.hop ({ noteOn (1, 60, 90) });
    r.hop ({ noteOff (1, 60) });
    r.hop ({ noteOn (1, 67, 90) });
    r.soundingNow ("C-E-G to B-D-G moves just three semitones", "1:67 2:59 2:62 2:67");
    r.s.smartLeading = false;
    r.hop();
    r.soundingNow ("back to root position", "1:67 2:67 2:71 2:74");
    r.s.smartMelodyTop = true;
    r.hop();
    r.soundingNow ("G as top voice above C and E", "1:67 2:60 2:64 2:67");
    r.s.smartDrop2 = true;
    r.hop();
    r.soundingNow ("E drops one octave", "1:67 2:52 2:60 2:67");
    r.s.triadChannel = 1;
    r.hop();
    r.soundingNow ("no doubled melody on the same channel", "1:52 1:60 1:67");
    r.releaseAll();
    r.soundingNow ("clean panic", "");

    // Every shape must stay ordered, unique and in range, also while
    // changing inversions. Pentatonic and blues use their seven-note parent.
    int examined = 0;
    for (int shape = 0; shape < (int) C::Count; ++shape)
    for (bool top : { false, true })
    for (bool drop : { false, true })
    for (int mode = 0; mode < vm::scale::kScaleCount; ++mode)
    for (int key = 0; key < 12; ++key)
    {
        vm::Settings s;
        s.smartChord = static_cast<C> (shape);
        s.smartMelodyTop = top;
        s.smartDrop2 = drop;
        s.keyRoot = key;
        s.scaleMode = mode;
        const auto mask = vm::scale::mask (key, vm::scale::kScales[mode].parent, false);
        vm::scale::Voices previous;
        for (int note = vm::kAbsLowestNote; note <= vm::kAbsHighestNote; ++note)
        {
            const auto v = vm::smart::voices (note, s, true, previous);
            previous = v;
            bool valid = v.count == vm::smart::palette[shape].count;
            bool unison = false;
            for (int i = 0; i < v.count; ++i)
            {
                const int n = v.notes[i];
                unison |= n == note;
                valid &= n >= 0 && n <= 127 && (! top || n <= note) && (i == 0 || n > v.notes[i - 1])
                      && (! vm::scale::contains (mask, note) || vm::scale::contains (mask, n));
            }
            check (unison && valid, "R11: shape %d top %d drop %d mode %d key %d note %d", shape, top, drop, mode, key, note);
            ++examined;
        }
    }
    info ("R11: %d combinations of chord, melody role, spacing, scale, key and note", examined);
}

void smartDynamics26()
{
    StageRig r ("R11c");
    r.s.triad = r.s.smartVoicing = r.s.smartDynamics = true;
    r.s.smartChord = vm::SmartChord::Ninth;
    r.s.smartThresholdDb = -20.0f;
    r.level = -21.0f;
    r.hop ({ noteOn (1, 60, 90) });
    r.soundingNow ("under threshold", "1:60 2:60 2:64 2:67");
    r.level = -20.0f;
    r.hop();
    r.notes ("only seventh and ninth added", "+2:71 +2:74");
    r.level = -22.9f;
    r.hop();
    r.notes ("no chatter", "");
    r.s.freezeHarmony = true;
    r.hop();
    r.level = -24.0f;
    r.hop();
    r.soundingNow ("frozen extensions stay", "1:60 2:60 2:64 2:67 2:71 2:74");
    r.s.freezeHarmony = false;
    r.hop();
    r.soundingNow ("extensions gone after release", "1:60 2:60 2:64 2:67");
    r.level = -17.0f;
    r.hop();
    r.level = -24.0f;
    r.hop();
    r.notes ("only extensions removed", "-2:71 -2:74");
    r.hop ({ noteOff (1, 60) });
    r.soundingNow ("clean release", "");
}

void smartSettings26()
{
    namespace file = vm::settingsfile;
    vm::Settings s;
    check (file::fromText ("voicing=1\n", s) && ! s.smartVoicing, "R11: old presets keep their voicing");
    s.smartVoicing = s.smartMelodyTop = s.smartDrop2 = s.smartDynamics = true;
    s.smartLeading = false;
    s.smartThresholdDb = -31.0f;
    s.smartChord = vm::SmartChord::Add9;
    vm::Settings back;
    check (file::fromText (file::toText (s), back) && back.smartVoicing && back.smartMelodyTop
        && back.smartDrop2 && back.smartDynamics && ! back.smartLeading && back.smartChord == s.smartChord
        && back.smartThresholdDb == s.smartThresholdDb, "R11: all smart fields round-trip");
    for (const auto* key : { "smartVoicing", "smartChord", "smartMelodyTop", "smartLeading", "smartDynamics",
                             "smartThresholdDb", "smartDrop2" })
        check (file::find (key) && file::find (key)->scope == file::Field::Scope::preset, "R11: %s belongs to sound", key);

    for (int path = 0; path < 3; ++path)
    {
        StageRig a ("reference"), b ("R11 bypass");
        a.s.triad = true;
        a.s.doubleString = path == 1;
        a.s.voicing = path == 1 ? 7 : 1;
        if (path == 2)
            a.s.harmonySource = vm::HarmonySource::ExternalChords;
        b.s = a.s;
        b.s.smartVoicing = path != 0;
        b.s.smartMelodyTop = b.s.smartDrop2 = true;
        b.s.smartChord = vm::SmartChord::Ninth;
        for (auto e : { noteOn (1, 60, 90), cc (1, 11, 80), noteOn (1, 62, 70), noteOff (1, 60), noteOff (1, 62) })
        {
            a.hop ({ e });
            b.hop ({ e });
            check (stList (a.last) == stList (b.last), "R11: identical MIDI for bypass path %d", path);
        }
    }
}

void smartAudio26()
{
    Synth synth (48000.0, 264);
    auto sig = synth.render ({ rest (0.1), tone (69.0, 0.6, -18.0, 0.02), rest (0.2) }, Timbre());
    for (bool top : { false, true })
    {
        auto s = int22Settings();
        s.smartVoicing = s.dropVoicing = true;
        s.smartChord = vm::SmartChord::Ninth;
        s.smartMelodyTop = s.smartDrop2 = top;
        s.harmonySource = vm::HarmonySource::AutoScale;
        s.keyRoot = 2;
        s.autoScaleLock = true;
        const auto hops = int22Run (sig, s);
        int examined = 0;
        for (const auto& h : hops)
        {
            if (h.t < 0.25 || h.t > 0.60)
                continue;
            std::vector<int> audio;
            for (float note : h.audio)
                audio.push_back ((int) std::lround (note));
            check (h.midi.size() == 4 && audio == h.midi, "R11: audio follows MIDI at %.3f s", h.t);
            if (top)
                check (! audio.empty() && audio.back() < 69, "R11: melody stays on top");
            else
                check (h.midi == std::vector<int> { 73, 76, 79, 83 }, "R11: A9 in D major, no extra audio drop");
            ++examined;
        }
        check (examined > 100, "R11: examined enough active frames");
    }
}
