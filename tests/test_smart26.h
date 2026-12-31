// R11: exercise the chord palette at the MIDI boundary and at the audio frame.
#pragma once

void smartPalette26()
{
    using C = vm::SmartChord;
    struct Example { C chord; int note; const char* expected; };
    const Example examples[] = {
        { C::Triad,   60, "1:60 2:60 2:64 2:67" },
        { C::Sus2,    60, "1:60 2:60 2:64 2:67" },
        { C::Sus4,    60, "1:60 2:60 2:64 2:67" },
        { C::Seventh, 60, "1:60 2:60 2:64 2:67" },
        { C::Seventh, 62, "1:62 2:62 2:65 2:69 2:72" },
        { C::Seventh, 67, "1:67 2:67 2:71 2:74 2:77" },
        { C::Ninth,   67, "1:67 2:67 2:71 2:74 2:77 2:81" },
        { C::Power,   71, "1:71 2:71 2:78" },
        { C::Add9,    60, "1:60 2:60 2:64 2:67 2:74" },
    };
    for (const auto& ex : examples)
    {
        StageRig r ("R11a");
        r.s.triad = r.s.smartVoicing = true;
        r.s.smartChord = ex.chord;
        vm::settingsfile::tidy (r.s);   // a 2.6 preset becomes one permission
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
    r.s.smartRole = vm::SmartRole::Top;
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
        s.smartRole = top ? vm::SmartRole::Top : vm::SmartRole::Root;
        s.smartDrop2 = drop;
        s.keyRoot = key;
        s.scaleMode = mode;
        const auto mask = vm::scale::mask (key, vm::scale::kScales[mode].parent, false);
        vm::smart::Chord previous;
        for (int note = vm::kAbsLowestNote; note <= vm::kAbsHighestNote; ++note)
        {
            previous = vm::smart::arrange (note, { s.smartChord, top ? 4 : 0 }, vm::smart::Key (s), s, previous);
            const auto& v = previous.notes;
            bool valid = v.count == vm::smart::palette[shape].count;
            bool unison = false;
            for (int i = 0; i < v.count; ++i)
            {
                const int n = v.notes[i];
                unison |= n == note;
                valid &= n >= 0 && n <= 127 && (! top || n <= note) && (i == 0 || n > v.notes[i - 1])
                      && (s.smartChord == C::Power || ! vm::scale::contains (mask, note) || vm::scale::contains (mask, n));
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
    r.s.smartNinth = true;
    r.s.smartColour = 100;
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
    s.smartVoicing = s.smartDrop2 = s.smartDynamics = true;
    s.smartRole = vm::SmartRole::Automatic;
    s.smartSus2 = s.smartSus4 = s.smartSeventh = s.smartNinth = s.smartAdd9 = s.smartBass = true;
    s.smartLow = 43;
    s.smartHigh = 86;
    s.smartColour = 37;
    s.smartLeading = false;
    s.smartThresholdDb = -31.0f;
    s.smartChord = vm::SmartChord::Power;
    vm::Settings back;
    check (file::fromText (file::toText (s), back) && back.smartVoicing && back.smartRole == s.smartRole
        && back.smartSus2 && back.smartSus4 && back.smartSeventh && back.smartNinth && back.smartAdd9
        && back.smartBass && back.smartLow == 43 && back.smartHigh == 86 && back.smartColour == 37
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
        b.s.smartRole = vm::SmartRole::Top;
        b.s.smartDrop2 = b.s.smartNinth = true;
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
        s.smartNinth = true;
        s.smartColour = 100;
        s.smartRole = top ? vm::SmartRole::Top : vm::SmartRole::Root;
        s.smartDrop2 = top;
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

void smartContext27()
{
    using C = vm::SmartChord;
    using R = vm::SmartRole;
    vm::Settings s;
    s.smartVoicing = s.triad = true;
    s.smartLeading = false;
    s.smartColour = 100;
    vm::smart::History h;
    const auto play = [&] (int pitch, C wanted) {
        vm::smart::voices (pitch, s, true, h, h.attack + 1, &h);
        check (h.current.shape == wanted, "R11d: note %d at %d%%: wanted %d, got %d",
               pitch, s.smartColour, (int) wanted, (int) h.current.shape);
    };
    play (67, C::Triad);                      // an empty list never opens
    s.smartSus2 = s.smartSus4 = s.smartSeventh = s.smartNinth = s.smartAdd9 = true;
    s.smartColour = 0;
    for (int n : { 60, 62, 64, 67, 69, 71 })
        play (n, C::Triad);
    s.smartColour = 33;
    h = {};
    play (60, C::Add9);
    play (60, C::Triad);                      // a little colour, not on every attack
    play (67, C::Triad);
    s.smartColour = 66;
    play (67, C::Ninth);                      // dominant
    h = {};                                   // no G prepared as a fourth over D
    play (62, C::Seventh);                    // D minor, no E against F
    s.smartColour = 100;
    play (62, C::Seventh);                    // no semitone clash even at 100%
    h = {};
    play (60, C::Ninth);
    s.smartColour = 66;
    s.smartRole = R::Automatic;
    h = {};
    play (60, C::Add9);
    play (62, C::Sus2);
    check (h.current.root == 60, "R11d: D is a suspended second over C");
    play (64, C::Triad);
    play (65, C::Sus4);
    check (h.current.root == 60, "R11d: F is a suspended fourth over C");
    play (65, C::Triad);                      // no repeated suspension
    h = {};
    s.smartSus2 = s.smartSus4 = false;
    play (60, C::Add9);
    play (62, C::Add9);
    check (vm::scale::pitchClass (h.current.root) == 0, "R11d: D as ninth over C");
    play (71, C::Seventh);
    check (vm::scale::pitchClass (h.current.root) == 0, "R11d: B as seventh over C");

    vm::Settings old;
    check (vm::settingsfile::fromText ("smartChord=3\nsmartMelodyTop=1\n", old) && old.smartRole == R::Top
           && old.smartSeventh && ! old.smartAdd9 && old.smartChord == C::Triad, "R11d: migrate 2.6");
    StageRig rig ("R11d: attack, control change and reattack");
    rig.s.triad = rig.s.smartVoicing = rig.s.smartSus2 = true;
    rig.s.smartRole = R::Automatic;
    rig.s.smartLeading = false;
    rig.hop ({ noteOn (1, 60, 90) });
    rig.hop ({ noteOff (1, 60), noteOn (1, 62, 90) });
    rig.soundingNow ("the D suspends the third of C", "1:62 2:60 2:62 2:67");
    rig.s.smartColour = 70;
    rig.hop();
    rig.notes ("settings previews never consume the suspension", "");
    rig.hop ({ noteOff (1, 62), noteOn (1, 62, 90) });
    rig.soundingNow ("repeating D releases the suspension", "1:62 2:55 2:59 2:62");

    s = vm::Settings();
    s.smartSeventh = true;
    h = {};
    play (65, C::Triad);
    play (64, C::Seventh);
    h = {};
    play (62, C::Seventh);
    play (64, C::Seventh);
    play (65, C::Seventh);                    // passing motion D-E-F
    h = {};
    s.smartSeventh = false;
    s.smartSus4 = true;
    play (65, C::Triad);
    play (60, C::Sus4);                       // F retained over the new root
    play (60, C::Triad);
}

void smartRegister27()
{
    using R = vm::SmartRole;
    StageRig rig ("R11e");
    auto& s = rig.s;
    s.triad = s.smartVoicing = s.smartBass = true;
    s.smartRole = R::Third;
    rig.hop ({ noteOn (1, 64, 90) });
    rig.soundingNow ("third of C", "1:64 2:60 2:64 2:67");
    rig.hop ({ noteOff (1, 64) });
    s.smartRole = R::Fifth;
    rig.hop ({ noteOn (1, 67, 90) });
    rig.soundingNow ("fifth of C", "1:67 2:60 2:64 2:67");
    s.smartDrop2 = true;
    s.smartLow = 55;
    s.smartHigh = 72;
    rig.hop();
    rig.soundingNow ("drop-2 respects root bass and register", "1:67 2:60 2:64 2:67");
    rig.hop ({ noteOff (1, 67) });
    s.smartRole = R::Root;
    rig.hop ({ noteOn (1, 36, 90) });
    rig.soundingNow ("low C solo untouched, companions in range", "1:36 2:60 2:64 2:67");
    rig.hop ({ noteOff (1, 36) });
    rig.soundingNow ("clean release", "");
    s.smartChord = vm::SmartChord::Power;
    rig.hop ({ noteOn (1, 60, 90) });
    rig.soundingNow ("power has no third", "1:60 2:60 2:67");
    s.smartHigh = 65;
    rig.hop();
    rig.soundingNow ("impossible fifth omitted, never clipped", "1:60 2:60");
    rig.releaseAll();

    Synth synth (48000, 127);
    const auto signal = synth.render ({ rest (0.1), tone (69.0, 0.6), rest (0.2) }, Timbre());
    s = int22Settings();
    s.smartVoicing = s.rootInHarmony = s.smartBass = true;
    s.smartLow = 76;
    s.smartHigh = 91;
    const auto hops = int22Run (signal, s);
    int matched = 0;
    for (const auto& hop : hops)
        if (hop.t >= 0.25 && hop.t <= 0.55)
        {
            bool ok = hop.midi == std::vector<int> { 81, 84, 88 } && hop.audio.size() == hop.midi.size();
            for (size_t i = 0; ok && i < hop.audio.size(); ++i)
                ok = std::abs (hop.audio[i] - (float) hop.midi[i]) < 0.3f;
            check (ok, "R11e: register and bass agree in MIDI and Audio at %.3f", hop.t);
            ++matched;
        }
    check (matched > 100, "R11e: active frames checked");

    // Drop-2 and a fixed top may need the bass another octave down.
    s = vm::Settings();
    s.smartRole = R::Top;
    s.smartBass = s.smartDrop2 = s.smartSeventh = true;
    s.smartColour = 100;
    const auto full = vm::smart::voices (67, s, true, {}, 1);
    check (full.count == 4 && vm::scale::pitchClass (full.notes[0]) == 0 && full.notes[3] == 67,
           "R11e: root below the seventh, melody still on top");
}
