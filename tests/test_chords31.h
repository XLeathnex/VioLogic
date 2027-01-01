// R4k: chord channel contents, independent offsets and phase-safe monitoring.
#pragma once

namespace chords31
{
inline void presets()
{
    vm::Settings s;
    check (sf::fromText ("audioHarmony=1\ntriad=1\nrootInHarmony=1\ndryKill=1\nharmonyOffset=-0.35\n", s)
           && ! s.splitChordChannels && s.audioIncludesSolo() && ! s.soloEnabled()
           && std::abs (s.audioOffset() + .35f) < 1e-6f, "3.0 wet-only preset retains the root and offset");
    s.splitChords();
    s.harmonyOffset = -.1f;
    s.rootInHarmony = false;
    s.splitChords();
    check (s.audioIncludesSolo() && s.audioSoloBlocked() && std::abs (s.audioOffset() + .35f) < 1e-6f,
           "3.1 first edit copies the existing sound exactly once");
    vm::Settings loaded;
    check (sf::fromText (sf::toText (s), loaded) && loaded.splitChordChannels && ! loaded.rootInHarmony
           && loaded.audioIncludesSolo() && loaded.audioOffset() == s.audioOffset() && loaded.harmonyOffset == s.harmonyOffset,
           "independent MIDI/audio chord channels survive the text round trip");
    loaded.audioChordsWithSolo = false;
    check (loaded.audioOffset() == 0 && loaded.audioChordsOffset == s.audioChordsOffset,
           "chords-only bypass preserves the parked audio offset");
    vm::Settings live;
    live.audioHarmony = true;
    live.harmonyOffset = -.3f;
    live.splitChords();
    check (live.soloEnabled() && ! live.audioIncludesSolo() && live.audioOffset() == 0,
           "3.0 monitor remains a separate solo path after the first edit");
}

inline void midi()
{
    StageRig rig = s22Rig ("R4k");
    rig.s.voicing = 7;   // octave below, no unison in the template
    rig.s.dryKill = true;
    check (! rig.s.midiIncludesSolo() && ! rig.s.audioIncludesSolo(), "R4k: legacy octave omits the played note");
    rig.s.splitChords();
    check (! rig.s.rootInHarmony && ! rig.s.audioChordsWithSolo, "R4k: migration adds no voice to an octave");
    rig.s.rootInHarmony = true;
    rig.s.harmonyOffset = -.5f;
    rig.hop ({ noteOn (15, 60, 90) });
    s22Expect (rig, "Solo + Chords adds the played note independently of the voicing", 16, "48 60");
    rig.s.audioChordsWithSolo = ! rig.s.audioChordsWithSolo;
    rig.s.audioChordsOffset = -.3f;
    rig.hop();
    check (rig.last.empty(), "R4k: changing audio alone never retriggers MIDI");
    rig.s.rootInHarmony = false;
    rig.hop();
    s22Expect (rig, "Chords only excludes the unison", 16, "48");
    s22Expect (rig, "played note remains on the solo lane", 15, "60");
    rig.s.rootInHarmony = true;
    rig.s.voicing = vm::scale::kFreeVoicing;
    rig.s.freeVoicing = 0;
    for (int i = 1; i <= 10; ++i) rig.s.freeVoicing |= vm::scale::maskBit (-i);
    rig.s.harmonyMode = vm::HarmonyMode::Chromatic;
    rig.hop();
    check (rig.countAll() == 11 && rig.sounding[15][60], "R4k: the played note fits inside the ten chord voices");
    rig.releaseAll();
    check (rig.countAll() == 0, "R4k: no stuck MIDI notes after a channel change");

    for (bool octave : { false, true })
        for (bool step : { false, true })
        {
            auto shared = s22Rig ("R4k/R7");
            auto& lane = shared.s;
            lane.splitChords();
            lane.midiChannel = lane.triadChannel = 15;
            lane.midiMain = lane.audioHarmony = lane.audioSolo = false;
            lane.midiHarmony = lane.rootInHarmony = true;
            lane.voicing = vm::scale::kFreeVoicing;
            lane.freeVoicing = vm::scale::maskBit (octave ? 12 : 0);
            lane.freezeStepMode = step;
            lane.freezeSolo = step;    // muted MIDI Solo cannot veto a chord take
            shared.hop ({ noteOn (15, 60, 90) });
            lane.freezeHarmony = true;
            shared.hop();
            shared.hop ({ noteOff (15, 60) });
            check (shared.stage.harmonyFrozen() && shared.stage.frozenHarmonyRoot() == 60,
                   "R4k: hold the shared chord root without audio");
            s22Expect (shared, "root survives bow release", 15, octave ? "60 72" : "60");
            shared.hop ({ noteOn (15, 62, 90) });
            s22Expect (shared, "live notes stay behind frozen chord", 15, octave ? "60 72" : "60");
            if (step) ++lane.freezeHarmonyStep;
            else lane.freezeHarmony = false;
            shared.hop();
            s22Expect (shared, "step or release catches up with the live root", 15, octave ? "62 74" : "62");
            shared.hop ({ noteOff (15, 62) });
            check (shared.countAll() == (step ? (octave ? 2 : 1) : 0), "shared chord ends only when released");
            shared.releaseAll();
            check (shared.countAll() == 0, "R4k: shared freeze leaves no hanging notes");
        }

    constexpr int hz = 44100;
    Synth synth (hz, 3101);
    const auto sig = synth.render ({ rest (.03), tone (62, .35, -28), rest (.15) }, {});
    const auto phrase = synth.render ({ rest (.03), tone (62, .32, -28), rest (.15),
                                      tone (67, .30, -28), rest (.45) }, {});
    for (bool octave : { false, true })
    {
        auto cfg = sound30::sound();
        cfg.splitChords();
        cfg.triadChannel = cfg.midiChannel;
        cfg.midiMain = cfg.audioHarmony = false;
        cfg.rootInHarmony = cfg.midiHarmony = true;
        cfg.freeVoicing = vm::scale::maskBit (octave ? 12 : 0);
        const auto held = sound30::render (phrase, cfg, true, [] (vm::Settings& live, double t)
        {
            live.freezeHarmony = t > .19 && t < 1.0;
        });
        int on = 0, off = 0;
        for (const auto& event : held.events)
        {
            const int type = event.bytes[0] & 0xf0;
            if (type != 0x90 && type != 0x80) continue;
            if (type == 0x90) ++on;
            else ++off;
            check (event.harmony && (event.bytes[1] == 62 || (octave && event.bytes[1] == 74)),
                   "shared chord freeze routes only the captured notes to chord effects");
        }
        check (on == 1 + (int) octave && off == on && ! held.allocations, "R4k: shared freeze Note On/Off pairs");
    }

    for (bool startSolo : { false, true })
    {
        auto cfg = sound30::sound();
        cfg.splitChords();
        cfg.triadChannel = cfg.midiChannel;
        cfg.audioHarmony = false;
        cfg.rootInHarmony = true;
        cfg.freeVoicing = vm::scale::maskBit (0);
        const auto swap = sound30::render (sig, cfg, true, [startSolo] (vm::Settings& live, double t)
        {
            live.midiMain = (t > .18) != startSolo;
        });
        int owner = -1, pairs = 0;
        bool balanced = true;
        for (const auto& event : swap.events)
        {
            if ((event.bytes[0] & 0xf0) == 0x90)
            {
                balanced &= owner < 0;
                owner = (int) event.harmony;
            }
            if ((event.bytes[0] & 0xf0) == 0x80)
            {
                balanced &= owner == (int) event.harmony;
                owner = -1;
                ++pairs;
            }
        }
        check (balanced && owner < 0 && pairs == 2, "changing Solo hands over each shared note exactly once");
    }

    for (bool shared : { false, true })
        for (bool main : { false, true })
            for (bool include : { false, true })
            {
                auto s = sound30::sound();
                s.splitChords();
                s.midiMain = main;
                s.audioHarmony = false;
                s.harmonyOffset = -.5f;
                s.rootInHarmony = include;
                s.triadChannel = shared ? 1 : 2;
                const auto out = sound30::render (sig, s);
                int roots = 0, companions = 0, balance = 0, chordBalance = 0;
                for (const auto& event : out.events)
                {
                    const int kind = event.bytes[0] & 0xf0;
                    if (event.harmony) chordBalance += (int) (kind == 0x90) - (int) (kind == 0x80);
                    if (kind == 0x80) --balance;
                    if (kind != 0x90) continue;
                    ++balance;
                    if (event.bytes[1] == 62)
                    {
                        ++roots;
                        check (event.bytes[2] == 90, "R4k: full root velocity, shared=%d", (int) shared);
                    }
                    if (event.bytes[1] == 74)
                    {
                        ++companions;
                        check (event.harmony && event.bytes[2] == 45 && (event.bytes[0] & 15) == s.triadChannel - 1,
                               "R4k: companion velocity/channel, shared=%d", (int) shared);
                    }
                }
                check (balance == 0 && chordBalance == 0 && companions == 1 && roots == (shared ? (int) (main || include) : (int) main + (int) include),
                       "R4k: shared %d main %d include %d roots %d companions %d balance %d",
                       (int) shared, (int) main, (int) include, roots, companions, balance);
            }
}

inline void audio()
{
    constexpr int hz = 44100;
    Synth synth (hz, 3102);
    const auto sig = synth.render ({ rest (.04), tone (62, .56, -28), rest (.30) }, {});
    auto s = sound30::sound();
    s.audioSolo = s.soloExplicit = true;
    s.voicePan[0] = 1.0f; // root is centred, the right channel also carries the octave
    s.splitChords();
    const auto separate = sound30::render (sig, s);
    s.audioChordsOffset = -.5f;
    const auto bypass = sound30::render (sig, s);
    check (ofRms (separate.l[0], hz, .2, .5) > .001 && ofRms (separate.l[1], hz, .2, .5) > .001
        && ofRms (separate.l[2], hz, .2, .5) < 1e-6 && ofRms (separate.r[2], hz, .2, .5) > .001
        && separate.r[2] == bypass.r[2], "chords-only leaves Solo active and bypasses the Audio offset");

    s.audioChordsWithSolo = true;
    const auto half = sound30::render (sig, s);
    s.audioChordsOffset = 0;
    const auto full = sound30::render (sig, s);
    double error = 0;
    for (size_t i = 0; i < full.r[2].size(); ++i)
        error = std::max (error, std::abs ((double) half.r[2][i] - .5 * (full.r[2][i] + full.l[2][i])));
    check (ofRms (full.l[2], hz, .2, .5) > .001 && full.l[2] == half.l[2] && error < 1e-6
        && sound30::matching (full, half) && sound30::matching (full, separate),
        "Audio offset halves only the shifted voice and leaves MIDI unchanged (max error %.8g)", error);
    check (! s.soloEnabled() && ofRms (full.l[0], hz, 0, .8) == 0 && ofRms (full.l[1], hz, 0, .8) == 0
        && full.r[3] == full.r[4] && ! full.allocations && ! half.allocations,
        "phase guard removes both solo taps even with a stale Solo switch, without allocations");
    auto delaySettings = s;
    delaySettings.audioChordsWithSolo = false;
    vm::fx::assign (delaySettings, 0, vm::FxType::Delay);
    auto delay = vm::fx::slot (delaySettings, 0);
    delay.as = true;
    delay.ah = false;
    delay.mix = 1;
    delay.params[0] = 100;
    vm::fx::setSlot (delaySettings, 0, delay);
    const auto switched = sound30::render (sig, delaySettings, true, [] (vm::Settings& cfg, double t)
    {
        cfg.audioChordsWithSolo = t > .32;
    });
    check (ofRms (switched.l[1], hz, .24, .31) > .001 && ofRms (switched.l[1], hz, .34, .6) == 0
           && ofRms (switched.l[2], hz, .38, .52) > .001 && ! switched.allocations,
           "live phase guard fades the solo delay return and hands over to the audio chord without allocations");
    s.rootInHarmony = true;
    s.harmonyOffset = -.5f;
    const auto midiOnlyEdit = sound30::render (sig, s);
    check (midiOnlyEdit.l[2] == full.l[2] && midiOnlyEdit.r[2] == full.r[2] && ! sound30::matching (full, midiOnlyEdit),
           "MIDI selector and offset leave the Audio voices intact");
    auto dense = s;
    dense.audioChordsWithSolo = false;
    dense.harmonyMode = vm::HarmonyMode::Chromatic;
    dense.freeVoicing = 0;
    for (int i = 1; i <= 10; ++i) dense.freeVoicing |= vm::scale::maskBit (i);
    for (int i = 0; i < 9; ++i) dense.voiceMute[i] = true;
    const auto tenth = sound30::render (sig, dense);
    dense.rootInHarmony = false;
    const auto unchanged = sound30::render (sig, dense);
    check (ofRms (tenth.l[2], hz, .2, .5) > .001 && tenth.l[2] == unchanged.l[2] && tenth.r[2] == unchanged.r[2],
           "the MIDI unison never steals the tenth audio companion");

    dense.audioChordsWithSolo = true;
    dense.voicePan[9] = 1.0f;
    for (bool midiRoot : { false, true })
    {
        dense.rootInHarmony = midiRoot;
        const auto frozen = sound30::render (sig, dense, true, [] (vm::Settings& cfg, double t)
        {
            cfg.freezeHarmony = t > .40;
        });
        auto rightOnly = frozen.r[2];
        for (size_t i = 0; i < rightOnly.size(); ++i) rightOnly[i] -= frozen.l[2][i];
        check (ofRms (rightOnly, hz, .2, .37) > .001 && ofRms (rightOnly, hz, .73, .86) > .001
               && ofRms (frozen.l[2], hz, .73, .86) > .001 && ! frozen.allocations,
               "Freeze loops the centred unison and tenth panned companion together (MIDI root %d)", (int) midiRoot);
    }

    s.rootInHarmony = false;
    s.voiceMute[0] = true;
    const auto held = sound30::render (sig, s, true, [] (vm::Settings& live, double t) { live.freezeHarmony = t > .40; });
    check (ofRms (held.l[2], hz, .73, .86) > .001 && ! held.allocations,
           "frozen Audio unison survives the end of the bow even when the MIDI chord omits it");
    s.freeVoicing = vm::scale::maskBit (0);
    const auto alone = sound30::render (sig, s, true, [] (vm::Settings& live, double t) { live.freezeHarmony = t > .40; });
    check (ofRms (alone.l[2], hz, .73, .86) > .001 && ! alone.allocations,
           "Audio-only unison can be held even with an empty MIDI voicing");
    s.audioHarmony = false;
    const auto off = sound30::render (sig, s);
    check (ofRms (off.l[4], hz, .2, .5) == 0, "a disabled chord channel never leaks a second copy of the violin");
}
} // namespace chords31
