// ViolinMIDI - tests of 2.4 (S): Auto-Scale, the live key finder for the harmonies
// (core/AutoScale.h), its way through the Engine into the output stage (R5e) and
// the audio voices, and its settings.
//
// Included by test_main.cpp after the other test headers, inside the same anonymous
// namespace; uses StageRig, s22Rig and s22On (test_stage.h, test_stage22.h).
#pragma once

//==============================================================================
// Helpers: the tracker's notes played into an AutoScale at 750 hops a second.

struct AsPlayer
{
    vm::AutoScale a;
    vm::AutoScale::Config cfg;
    double rate = 750.0;
    int pendingOff = -1;         // a legato note: its note-off comes with the next note-on
    int played = 0;              // notes started
    int firstChange = -1;        // the note (1-based count) at or after which the key first changed
    std::vector<int> changes;    // the note counts of every change

    AsPlayer (int root, int mode, int window = 12, float confidence = 0.6f)
    {
        a.prepare (rate);
        a.reset (root, mode);
        cfg.notes = window;
        cfg.confidence = confidence;
    }

    static vm::MidiEvent msg (int status, int note, int vel)
    {
        vm::MidiEvent e;
        e.bytes[0] = (uint8_t) status;
        e.bytes[1] = (uint8_t) note;
        e.bytes[2] = (uint8_t) vel;
        return e;
    }

    void hops (int n, float db, const vm::MidiEvent* ev, int count)
    {
        for (int i = 0; i < n; ++i)
            if (a.hop (i == 0 ? ev : nullptr, i == 0 ? count : 0, db, cfg))
            {
                changes.push_back (played);
                if (firstChange < 0)
                    firstChange = played;
            }
    }

    /** One note, `sec` long; then `restSec` of silence (0: legato into the next note). */
    void play (int note, double sec, double restSec = 0.0, float db = -20.0f)
    {
        vm::MidiEvent ev[2];
        int n = 0;
        ev[n++] = msg (0x90, note, 100);
        if (pendingOff >= 0)
            ev[n++] = msg (0x80, pendingOff, 0);
        pendingOff = -1;
        ++played;
        hops (std::max (1, (int) std::lround (sec * rate)), db, ev, n);
        if (restSec > 0.0)
        {
            const vm::MidiEvent off = msg (0x80, note, 0);
            hops (std::max (1, (int) std::lround (restSec * rate)), -80.0f, &off, 1);
        }
        else
        {
            pendingOff = note;
        }
    }

    /** A phrase: (semitones above `tonic`, seconds) pairs, legato, then a rest. */
    void phrase (int tonic, std::initializer_list<std::pair<int, double>> notes, double restSec = 0.4)
    {
        const auto last = notes.end() - 1;
        for (auto it = notes.begin(); it != notes.end(); ++it)
            play (tonic + it->first, it->second, it == last ? restSec : 0.0);
    }

    bool is (int root, int mode) const { return a.root() == root && a.mode() == mode; }
};

const char* const kAsModeNames[] = { "Dur", "Dorisch", "Phrygisch", "Lydisch", "Mixolydisch", "Moll", "Lokrisch",
                                     "harm. Moll", "mel. Moll", "Phryg. Dom.", "Dur-Penta", "Moll-Penta", "Blues" };

inline std::string asKey (int root, int mode)
{
    static const char* roots[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return std::string (roots[((root % 12) + 12) % 12]) + " " + kAsModeNames[vm::scale::clampMode (mode)];
}

/** A typical phrase of each mode (semitones above the tonic), starting and ending on the tonic. */
inline void asModePhrase (AsPlayer& p, int tonic, int mode)
{
    switch (mode)
    {
        case 0: p.phrase (tonic, { { 0, 0.4 }, { 4, 0.2 }, { 7, 0.2 }, { 12, 0.4 }, { 11, 0.2 }, { 9, 0.2 }, { 7, 0.4 }, { 5, 0.2 }, { 4, 0.2 }, { 2, 0.2 }, { 0, 0.8 } }); break;
        case 5: p.phrase (tonic, { { 0, 0.4 }, { 3, 0.2 }, { 7, 0.2 }, { 12, 0.4 }, { 10, 0.2 }, { 8, 0.2 }, { 7, 0.4 }, { 5, 0.2 }, { 3, 0.2 }, { 2, 0.2 }, { 0, 0.8 } }); break;
        case 1: p.phrase (tonic, { { 0, 0.4 }, { 3, 0.2 }, { 7, 0.2 }, { 9, 0.4 }, { 10, 0.2 }, { 9, 0.2 }, { 7, 0.4 }, { 5, 0.2 }, { 3, 0.2 }, { 2, 0.2 }, { 0, 0.8 } }); break;
        case 4: p.phrase (tonic, { { 0, 0.4 }, { 4, 0.2 }, { 7, 0.2 }, { 10, 0.4 }, { 12, 0.2 }, { 10, 0.2 }, { 7, 0.4 }, { 5, 0.2 }, { 4, 0.2 }, { 2, 0.2 }, { 0, 0.8 } }); break;
        case 7: p.phrase (tonic, { { 0, 0.4 }, { 3, 0.2 }, { 7, 0.2 }, { 8, 0.4 }, { 11, 0.2 }, { 12, 0.4 }, { 11, 0.2 }, { 8, 0.2 }, { 7, 0.2 }, { 5, 0.2 }, { 3, 0.2 }, { 2, 0.2 }, { 0, 0.8 } }); break;
        case 8: p.phrase (tonic, { { 0, 0.4 }, { 2, 0.2 }, { 3, 0.2 }, { 5, 0.2 }, { 7, 0.4 }, { 9, 0.2 }, { 11, 0.2 }, { 12, 0.6 }, { 11, 0.2 }, { 9, 0.2 }, { 7, 0.2 }, { 3, 0.2 }, { 0, 0.8 } }); break;
        default: break;
    }
}

//==============================================================================
// 1. Every mode is found from a distant start key, the tonic included.
void autoScaleModes()
{
    for (const int mode : { 0, 5, 1, 4, 7, 8 })
        for (const int tonic : { 57, 62, 67 })   // A3, D4, G4
        {
            AsPlayer p ((tonic + 6) % 12, 0);   // a tritone away: nothing in common but two notes
            asModePhrase (p, tonic, mode);
            asModePhrase (p, tonic, mode);
            const vm::AutoScale::Result r = p.a.analyse();
            check (p.is (tonic % 12, mode), "%s: after two phrases the key is %s (confidence %.2f; best now %s %.2f)",
                   asKey (tonic % 12, mode).c_str(), asKey (p.a.root(), p.a.mode()).c_str(), (double) p.a.confidence(),
                   asKey (r.root, r.mode).c_str(), (double) r.confidence);
            check (p.a.confidence() >= 0.6f, "%s: confidence %.2f", asKey (tonic % 12, mode).c_str(), (double) p.a.confidence());
            if (gVerbose)
                info ("%-16s found after note %d of %d, confidence %.2f", asKey (tonic % 12, mode).c_str(), p.firstChange, p.played,
                      (double) p.a.confidence());
        }
}

//==============================================================================
// 2. C-Dur -> G-Dur: one F# does not switch, a modulation does after a few notes.
inline void asCMajor (AsPlayer& p)
{
    // with the F the key's own notes are all there; tonic at the start, the end and below
    p.phrase (60, { { 0, 0.4 }, { 2, 0.2 }, { 4, 0.2 }, { 5, 0.2 }, { 7, 0.4 }, { 9, 0.2 }, { 7, 0.2 }, { 5, 0.2 }, { 4, 0.2 }, { 2, 0.2 }, { 0, 0.8 } });
}

void autoScaleModulation()
{
    {
        AsPlayer p (0, 0);
        asCMajor (p);
        asCMajor (p);
        check (p.is (0, 0) && p.changes.empty(), "C-Dur stays C-Dur (now %s, %d change(s))", asKey (p.a.root(), p.a.mode()).c_str(), (int) p.changes.size());

        // a single F#, long, as a neighbour of G - then C-Dur again
        p.phrase (60, { { 4, 0.3 }, { 6, 0.5 }, { 7, 0.6 }, { 4, 0.2 }, { 2, 0.2 }, { 0, 0.8 } });
        asCMajor (p);
        check (p.is (0, 0) && p.changes.empty(), "a single F# does not switch C-Dur (now %s after %d change(s))",
               asKey (p.a.root(), p.a.mode()).c_str(), (int) p.changes.size());

        // the modulation: G-Dur phrases with F# again and again
        const int before = p.played;
        p.phrase (67, { { 0, 0.4 }, { 2, 0.2 }, { 4, 0.2 }, { -1, 0.3 }, { 0, 0.4 }, { 4, 0.2 }, { 7, 0.2 }, { 11, 0.3 }, { 12, 0.6 } });
        p.phrase (67, { { 7, 0.3 }, { 11, 0.3 }, { 9, 0.2 }, { 7, 0.2 }, { -1, 0.3 }, { 0, 0.8 } });
        check (p.is (7, 0), "the modulation to G-Dur is followed (now %s)", asKey (p.a.root(), p.a.mode()).c_str());
        const int at = p.changes.empty() ? -1 : p.changes.front() - before;
        check (at >= 4 && at <= 10, "G-Dur is taken a few notes after the first F# of the modulation (note %d of it; the F# is note 4)", at);
        check (p.changes.size() == 1, "one change on the way, not %d", (int) p.changes.size());
        if (gVerbose)
            info ("G-Dur taken at note %d of the modulation, confidence %.2f", at, (double) p.a.confidence());
    }

    // the same with the shortest and the longest window
    for (const int window : { 8, 16 })
    {
        AsPlayer p (0, 0, window);
        asCMajor (p);
        asCMajor (p);
        p.phrase (60, { { 4, 0.3 }, { 6, 0.5 }, { 7, 0.6 }, { 4, 0.2 }, { 2, 0.2 }, { 0, 0.8 } });
        check (p.changes.empty(), "window %d: a single F# does not switch", window);
        p.phrase (67, { { 0, 0.4 }, { 2, 0.2 }, { 4, 0.2 }, { -1, 0.3 }, { 0, 0.4 }, { 4, 0.2 }, { 7, 0.2 }, { 11, 0.3 }, { 12, 0.6 } });
        p.phrase (67, { { 7, 0.3 }, { 11, 0.3 }, { 9, 0.2 }, { 7, 0.2 }, { -1, 0.3 }, { 0, 0.8 } });
        check (p.is (7, 0), "window %d: the modulation to G-Dur is followed (now %s)", window, asKey (p.a.root(), p.a.mode()).c_str());
    }
}

//==============================================================================
// 3. Chromatic passing notes and short foreign notes never switch.
void autoScaleChromatic()
{
    AsPlayer p (0, 0);
    asCMajor (p);
    asCMajor (p);
    // a chromatic run up and down, 70 ms a note, then the tonic
    for (int n = 60; n <= 72; ++n)
        p.play (n, 0.07);
    for (int n = 71; n >= 60; --n)
        p.play (n, 0.07, n == 60 ? 0.4 : 0.0);
    check (p.is (0, 0) && p.changes.empty(), "a chromatic run leaves C-Dur (now %s, %d change(s))", asKey (p.a.root(), p.a.mode()).c_str(),
           (int) p.changes.size());

    // chromatic neighbours around the notes of the key, 90 ms each
    p.phrase (60, { { 4, 0.3 }, { 3, 0.09 }, { 4, 0.3 }, { 7, 0.3 }, { 8, 0.09 }, { 7, 0.3 }, { 1, 0.09 }, { 2, 0.3 }, { 6, 0.09 }, { 5, 0.3 }, { 0, 0.8 } });
    asCMajor (p);
    check (p.is (0, 0) && p.changes.empty(), "chromatic neighbours leave C-Dur (now %s)", asKey (p.a.root(), p.a.mode()).c_str());

    // a-Moll with its leading note G# as a passing note: stays (no harmonic minor from one G#)
    AsPlayer m (9, 5);
    asModePhrase (m, 57, 5);
    m.phrase (57, { { 0, 0.4 }, { 7, 0.3 }, { 11, 0.1 }, { 12, 0.5 }, { 10, 0.2 }, { 7, 0.3 }, { 3, 0.2 }, { 0, 0.8 } });
    check (m.is (9, 5), "one G# leaves a-Moll (now %s)", asKey (m.a.root(), m.a.mode()).c_str());
}

//==============================================================================
// 4. Lock Scale keeps the key; unlocked the key follows again. The start key stays for the first notes.
void autoScaleLock()
{
    AsPlayer p (0, 0);
    asCMajor (p);
    p.cfg.lock = true;
    for (int i = 0; i < 3; ++i)
        asModePhrase (p, 62, 0);   // D-Dur
    check (p.is (0, 0) && p.changes.empty(), "locked: C-Dur stays through D-Dur phrases (now %s)", asKey (p.a.root(), p.a.mode()).c_str());
    check (p.a.locked(), "locked() reports the lock");
    p.cfg.lock = false;
    asModePhrase (p, 62, 0);
    check (p.is (2, 0), "unlocked: D-Dur is taken (now %s)", asKey (p.a.root(), p.a.mode()).c_str());

    // the first notes: the start key stays until enough notes were heard
    AsPlayer q (0, 0);
    for (const int n : { 62, 66, 69, 74, 73 })   // D-Dur, five notes
        q.play (n, 0.5);
    check (q.is (0, 0), "five notes do not leave the start key (now %s)", asKey (q.a.root(), q.a.mode()).c_str());
    check (q.a.notes() == 5, "five notes in the window, not %d", q.a.notes());

    // reset(): the start key and an empty window again
    q.a.reset (5, 5);
    check (q.is (5, 5) && q.a.notes() == 0, "reset() starts from the given key with an empty window");

    // a pentatonic start key (not one of the six) is left for the key that is played
    AsPlayer r (0, 10);
    asModePhrase (r, 64, 5);
    asModePhrase (r, 64, 5);
    check (r.is (4, 5), "from C-Dur-Pentatonik to e-Moll (now %s)", asKey (r.a.root(), r.a.mode()).c_str());
}

//==============================================================================
// 5. R5e: a key change that comes with a note starting in the same hop leaves the outgoing
// harmony to end with its note; without it the stage exchanges the harmony first (R5a).
void autoScaleStageKeyWithNote()
{
    for (const bool withNote : { true, false })
    {
        StageRig rig = s22Rig (withNote ? "R5e: key with the note" : "R5a: key alone");
        rig.hop ({ noteOn (15, 71, 100) });        // B4 in C-Dur: B D F
        rig.hop();
        s22Expect (rig, "B in C-Dur", 16, "71 74 77");

        // G-Dur with the legato change to D5 (74): D F# A
        rig.s.keyRoot = 7;
        if (withNote)
            rig.stage.keyFollowsNote();
        const Events out = rig.hop ({ noteOn (15, 74, 100), noteOff (15, 71) });
        s22Expect (rig, "D in G-Dur", 16, "74 78 81");
        int fSharpOns = 0;
        for (const auto& e : out)
            if (stIsOn (e) && stChannel (e) == 16 && e.bytes[1] == 78)
                ++fSharpOns;
        if (withNote)
            check (fSharpOns == 1 && stNoteKeys (out).find ("+16:77") == std::string::npos,
                   "R5e: no harmony of zero length, only D F# A start (%s)", stList (out).c_str());
        else
            check (fSharpOns == 2, "R5a: the outgoing harmony is exchanged first (B D F#, then D F# A): %s", stList (out).c_str());
        rig.releaseAll();
    }

    // the flag is for one call only
    StageRig rig = s22Rig ("R5e once");
    rig.stage.keyFollowsNote();
    rig.hop();
    rig.hop ({ noteOn (15, 71, 100) });
    rig.hop();
    rig.s.keyRoot = 7;
    rig.hop();
    s22Expect (rig, "B: a later key change exchanges the harmony as R5a", 16, "71 74 78");
    rig.releaseAll();

    // R5e kept the old key's harmony, but its note goes on (the key filter with "Ton halten" holds B
    // when C#5 is not in G-Dur): the harmony follows the new key at the end of the hop.
    for (const bool withNote : { true, false })
    {
        StageRig held = s22Rig (withNote ? "R5e, note held" : "R5a, note held");
        held.key (0, 0, false, true);   // key filter on, Ton halten on
        held.hop ({ noteOn (15, 71, 100) });
        held.hop();
        s22Expect (held, "B in C-Dur (held case)", 16, "71 74 77");
        held.s.keyRoot = 7;
        if (withNote)
            held.stage.keyFollowsNote();
        held.hop ({ noteOn (15, 73, 100), noteOff (15, 71) });
        held.hop();
        s22Expect (held, withNote ? "R5e: B held in G-Dur gets B D F#" : "R5a: B held in G-Dur gets B D F#", 16, "71 74 78");
        held.releaseAll();
    }
}

//==============================================================================
// 6. Through the Engine: the MIDI harmony and the audio voices follow the key found; the key
// filter uses it and does not lock it; nothing of it runs with another source.
inline std::vector<Segment> asSong (bool withModulation)
{
    std::vector<Segment> segs { rest (0.1) };
    const auto ph = [&segs] (int tonic, std::initializer_list<std::pair<int, double>> notes)
    {
        for (const auto& [semis, sec] : notes)
            segs.push_back (tone (tonic + semis, sec));
        segs.push_back (rest (0.4));
    };
    for (int i = 0; i < 2; ++i)
        ph (60, { { 0, 0.4 }, { 2, 0.25 }, { 4, 0.25 }, { 5, 0.25 }, { 7, 0.4 }, { 9, 0.25 }, { 7, 0.25 }, { 5, 0.25 }, { 4, 0.25 }, { 2, 0.25 }, { 0, 0.8 } });
    if (withModulation)
        for (int i = 0; i < 2; ++i)
            ph (67, { { 0, 0.4 }, { 2, 0.25 }, { 4, 0.25 }, { -1, 0.3 }, { 0, 0.4 }, { 4, 0.25 }, { 7, 0.25 }, { 11, 0.3 }, { 12, 0.6 },
                      { 7, 0.3 }, { 11, 0.3 }, { 9, 0.25 }, { 7, 0.25 }, { -1, 0.3 }, { 0, 0.8 } });
    ph (67, { { 7, 0.6 } });   // D5, the last note: D F# A in G-Dur
    return segs;
}

/** The protocol with a harmony channel: the main channel (1) is mono, every channel well formed, nothing stuck. */
inline void asProtocol (const RunResult& r, const char* what)
{
    for (const std::string& p : r.problems)
        if (p != "two notes sounding at once")
            check (false, "%s: %s", what, p.c_str());
    check (r.stuckNotes == 0, "%s: %d note(s) never released", what, r.stuckNotes);
    const Note* prev = nullptr;
    for (const Note& n : r.notes)
    {
        if (n.channel != 0)
            continue;
        check (prev == nullptr || (prev->off >= 0.0 && n.on >= prev->off - 1.0e-9), "%s: two main notes at once (%d, %d at %.3f s)", what,
               prev != nullptr ? prev->note : -1, n.note, n.on);
        prev = &n;
    }
}

void autoScaleEngine()
{
    Synth synth (48000.0, 24);
    const Signal sig = synth.render (asSong (true), Timbre());

    vm::Settings s = baseSettings();
    s.triad = true;
    s.triadChannel = 2;
    s.harmonySource = vm::HarmonySource::AutoScale;
    s.keyRoot = 0;
    s.scaleMode = 0;

    // the MIDI harmony
    {
        vm::Engine engine;
        engine.prepare (sig.sampleRate);
        vm::MidiEventList out;
        out.reserve (8192);
        RunResult r;
        r.sampleRate = sig.sampleRate;
        bool sawG = false;
        for (size_t pos = 0; pos < sig.samples.size(); pos += 128)
        {
            out.clear();
            const int n = (int) std::min<size_t> (128, sig.samples.size() - pos);
            engine.process (sig.samples.data() + pos, n, s, out);
            for (const auto& e : out)
                r.events.push_back ({ (long long) pos + e.sampleOffset, e });
            const auto& m = engine.meter();
            sawG = sawG || (m.autoRoot == 7 && m.autoMode == 0);
            check (m.autoRoot >= 0, "the meter reports the key while Auto-Scale is on");
            if (m.autoRoot < 0)
                break;
        }
        out.clear();
        engine.shutdown (out);
        for (const auto& e : out)
            r.events.push_back ({ (long long) sig.samples.size(), e });
        decode (r);
        asProtocol (r, "Auto-Scale through the engine");
        check (sawG && engine.autoScale().root() == 7, "the engine follows the modulation to G-Dur (now %s)",
               asKey (engine.autoScale().root(), engine.autoScale().mode()).c_str());
        // the intonation display's "Rein (Tonart)" counts in the key found, not the fixed C-Dur
        const vm::Intonation::Key ik = engine.intonationKey (s), gk = vm::Intonation::keyOf (7, 0);
        check (ik.root == gk.root && ik.mask == gk.mask, "the intonation display uses the key found (root %d)", ik.root);
        check (engine.meter().keyTonic == vm::chord::homeCollection (7, 0), "chord names are spelled in the key found (%d)",
               engine.meter().keyTonic);

        // double-string mode pauses Auto-Scale: the key found and its lock stay
        vm::Settings d = s;
        d.autoScaleLock = true;
        std::vector<float> silence (128, 0.0f);
        const auto quiet = [&] (int hops) { for (int i = 0; i < hops; ++i) { out.clear(); engine.process (silence.data(), 128, d, out); } };
        quiet (20);
        d.doubleString = true;
        quiet (20);
        check (engine.meter().autoRoot < 0, "double-string mode: Auto-Scale paused");
        d.doubleString = false;
        quiet (20);
        check (engine.autoScale().root() == 7 && engine.meter().autoLocked, "the locked G-Dur survives double-string mode (%s, locked %d)",
               asKey (engine.autoScale().root(), engine.autoScale().mode()).c_str(), (int) engine.meter().autoLocked);
        // another source and back starts again from the fixed key
        d.autoScaleLock = false;
        d.harmonySource = vm::HarmonySource::FixedKey;
        quiet (5);
        d.harmonySource = vm::HarmonySource::AutoScale;
        quiet (5);
        check (engine.autoScale().root() == 0, "chosen again: Auto-Scale starts from the fixed key (%s)",
               asKey (engine.autoScale().root(), engine.autoScale().mode()).c_str());

        // the harmony of the last D: D F# A (in C-Dur it was D F A); before the modulation no F#
        bool lastDHasFSharp = false, fSharpBefore = false;
        const double modulationAt = 0.1 + 2 * (0.4 + 0.25 * 7 + 0.4 * 2 + 0.8 + 0.4) - 0.01;
        for (const auto& n : r.notes)
        {
            if (n.channel != 1)
                continue;
            if (n.note % 12 == 6 && n.on < modulationAt)
                fSharpBefore = true;
            if (n.note == 78 && n.on > sig.samples.size() / sig.sampleRate - 1.0)
                lastDHasFSharp = true;
            check (n.off < 0 || n.off - n.on > 0.005, "no harmony note of zero length (%d at %.3f s, %.4f s long)", n.note, n.on, n.off - n.on);
        }
        check (! fSharpBefore, "in C-Dur no F# in the harmony");
        check (lastDHasFSharp, "the last D is harmonised D F# A in G-Dur");
    }

    // the key filter on: the F# of the modulation is not sent at first, but Auto-Scale hears it
    {
        vm::Settings f = s;
        f.keyFilter = true;
        const RunResult r = run (sig, f, 128);
        asProtocol (r, "Auto-Scale with the key filter");
        bool fSharpSent = false;
        for (const auto& n : r.notes)
            fSharpSent = fSharpSent || (n.channel == 0 && n.note % 12 == 6);
        check (fSharpSent, "with the key filter the F# is sent once Auto-Scale has found G-Dur");
    }

    // the audio voices follow the stage's chord: the last D gets an F# voice (4 semitones up)
    {
        vm::Settings a = s;
        a.audioHarmony = true;
        vm::Engine engine;
        engine.prepare (sig.sampleRate);
        vm::MidiEventList out;
        out.reserve (8192);
        std::vector<float> left (128), right (128);
        bool majorThirdOnD = false;
        const size_t lastNoteFrom = sig.samples.size() - (size_t) (0.5 * sig.sampleRate);
        for (size_t pos = 0; pos + 128 <= sig.samples.size(); pos += 128)
        {
            out.clear();
            engine.process (sig.samples.data() + pos, 128, a, out, left.data(), right.data());
            if (pos < lastNoteFrom)
                continue;
            const auto& fr = engine.harmonizerFrame();
            for (int i = 0; i < fr.voiceCount; ++i)
                majorThirdOnD = majorThirdOnD || (fr.sounding && std::abs (fr.semitones[i] - 4.0f) < 0.5f);
        }
        check (majorThirdOnD, "the audio harmonizer plays D F# A on the last D");
    }

    // another source: nothing of Auto-Scale runs, the meter says so
    {
        vm::Settings fixed = s;
        fixed.harmonySource = vm::HarmonySource::FixedKey;
        vm::Engine engine;
        engine.prepare (sig.sampleRate);
        vm::MidiEventList out;
        out.reserve (8192);
        for (size_t pos = 0; pos + 128 <= sig.samples.size(); pos += 128)
        {
            out.clear();
            engine.process (sig.samples.data() + pos, 128, fixed, out);
        }
        check (engine.meter().autoRoot < 0 && engine.autoScale().notes() == 0, "with the fixed key Auto-Scale does not run");
    }
}

//==============================================================================
// 7. Settings: harmonySource 2, the two values per Sound-Preset, old data gets the defaults.
void autoScaleSettings()
{
    namespace sf = vm::settingsfile;
    vm::Settings e;
    e.harmonySource = vm::HarmonySource::AutoScale;
    e.autoScaleConfidence = 0.75f;
    e.autoScaleNotes = 9;
    e.autoScaleLock = true;
    const std::string text = sf::toText (e);
    check (text.find ("harmonySource=2\n") != std::string::npos, "harmonySource=2 is written");
    check (text.find ("autoScaleNotes=9\n") != std::string::npos && text.find ("autoScaleConfidence=0.75") != std::string::npos,
           "the two values are written");
    check (text.find ("autoScaleLock") == std::string::npos, "Lock Scale is not stored");

    vm::Settings back;
    check (sf::fromText (text, back), "the text reads back");
    check (back.harmonySource == vm::HarmonySource::AutoScale && std::abs (back.autoScaleConfidence - 0.75f) < 1.0e-6f
           && back.autoScaleNotes == 9 && ! back.autoScaleLock, "round trip: Auto-Scale, 75 %%, 9 notes, not locked");

    // older data: the defaults; out of range: clamped
    vm::Settings old;
    old.autoScaleNotes = 3;
    check (sf::fromText ("harmonySource=1\nkeyRoot=2\n", old) && old.harmonySource == vm::HarmonySource::ExternalChords
           && old.autoScaleNotes == 3, "a 2.3 text leaves the Auto-Scale values alone");
    const vm::Settings defaults;
    check (defaults.autoScaleNotes == 12 && std::abs (defaults.autoScaleConfidence - 0.6f) < 1.0e-6f, "defaults 12 notes, 60 %%");
    vm::Settings wide;
    check (sf::fromText ("harmonySource=7\nautoScaleNotes=40\nautoScaleConfidence=0.1\n", wide)
           && wide.harmonySource == vm::HarmonySource::AutoScale && wide.autoScaleNotes == 16 && std::abs (wide.autoScaleConfidence - 0.3f) < 1.0e-6f,
           "out of range: clamped");

    // both are Sound-Preset values (not profile, not wiring)
    for (const char* key : { "autoScaleConfidence", "autoScaleNotes", "harmonySource" })
    {
        const sf::Field* f = sf::find (key);
        check (f != nullptr && f->scope == sf::Field::Scope::preset, "%s is a Sound-Preset value", key);
    }

    // the engine's config is clamped as well
    vm::Settings c;
    c.autoScaleNotes = 99;
    c.autoScaleConfidence = 2.0f;
    const auto cfg = vm::AutoScale::configFor (c);
    check (cfg.notes == 16 && cfg.confidence <= 0.95f, "configFor clamps");

    // double-string mode plays the fixed key (DoubleString::restrict)
    vm::Settings d = e;
    d.doubleString = true;
    check (vm::DoubleString::restrict (d).harmonySource == vm::HarmonySource::FixedKey, "double-string mode: the fixed key");
}

//==============================================================================
// 8. Cost: no allocation is possible (fixed state); a decision is cheap.
void autoScaleCost()
{
    AsPlayer p (0, 0, 16);
    const auto started = std::chrono::steady_clock::now();
    for (int i = 0; i < 200; ++i)
        asModePhrase (p, 60 + (i % 5) * 7 % 12, i % 2 == 0 ? 0 : 5);
    const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count();
    const double audioSec = (double) p.played * 0.3;
    check (sec < audioSec * 0.002, "Auto-Scale costs %.3f ms for %.0f s of notes", sec * 1000.0, audioSec);
    if (gVerbose)
        info ("%d notes, %.3f ms, %d key changes", p.played, sec * 1000.0, (int) p.a.changes());
}
