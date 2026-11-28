// ViolinMIDI - tests for the engine's 2.1 hooks on the audio thread: the camera's
// bow cue in the note tracker (rules B1 - B7: a softer dip is a new stroke while
// the camera announces one; a new attack in the audio harmonizer) and the
// calibration's telemetry ring, plus the plain parts of AudioHost (meters, the
// clock of the cue, the chord queue's entries).
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// Engine.h and SpscRing.h are included at its top. Comes after
// test_harmonizer.h, whose allocation counter it uses.
#pragma once

#include "AudioHostParts.h"

//==============================================================================
// Helpers

inline bool cueIsOn (const vm::MidiEvent& e)  { return (e.bytes[0] & 0xF0) == 0x90 && e.bytes[2] > 0; }
inline bool cueIsOff (const vm::MidiEvent& e) { return (e.bytes[0] & 0xF0) == 0x80 || ((e.bytes[0] & 0xF0) == 0x90 && e.bytes[2] == 0); }

inline bool cueSameBits (float a, float b)
{
    uint32_t x = 0, y = 0;
    std::memcpy (&x, &a, sizeof (x));
    std::memcpy (&y, &b, sizeof (y));
    return x == y;
}

inline bool cueSameEvent (const vm::MidiEvent& a, const vm::MidiEvent& b)
{
    return a.sampleOffset == b.sampleOffset && a.size == b.size
        && a.bytes[0] == b.bytes[0] && a.bytes[1] == b.bytes[1] && a.bytes[2] == b.bytes[2];
}

/** Note-on/off pairing per channel: never a note-on for a sounding note, never a
    note-off for a silent one. Returns the problems; `stuck` gets what is left open. */
inline int cueProtocolProblems (const std::vector<TimedEvent>& events, int* stuck = nullptr)
{
    bool sounding[16][128] = {};
    int problems = 0;
    for (const TimedEvent& te : events)
    {
        const vm::MidiEvent& e = te.event;
        const int ch = e.bytes[0] & 0x0F, n = e.bytes[1] & 0x7F;
        if (cueIsOn (e))
        {
            problems += sounding[ch][n] ? 1 : 0;
            sounding[ch][n] = true;
        }
        else if (cueIsOff (e))
        {
            problems += sounding[ch][n] ? 0 : 1;
            sounding[ch][n] = false;
        }
    }
    if (stuck != nullptr)
    {
        *stuck = 0;
        for (const auto& ch : sounding)
            for (bool b : ch)
                *stuck += b ? 1 : 0;
    }
    return problems;
}

//==============================================================================
// The tracker alone, fed hop by hop with made-up input (750 hops per second).

struct CueHopEvent
{
    int hop = 0;
    vm::MidiEvent e;
};

struct CueRig
{
    vm::NoteTracker tracker;
    vm::Settings settings;
    std::vector<CueHopEvent> events;
    int hop = 0;
    int maxPerHop = 0;

    explicit CueRig (bool assist)
    {
        tracker.prepare (750.0);
        settings = baseSettings();
        settings.dynamics = vm::DynamicsMode::VelocityOnly;   // notes and bends only: easier to read
        settings.bowAssist = assist;
    }

    void step (float pitch, float levelDb, bool cue, bool voiced = true)
    {
        vm::NoteTracker::Input in;
        in.voiced = voiced;
        in.pitch = pitch;
        in.clarity = voiced ? 0.95f : 0.1f;
        in.hintClarity = in.clarity;
        in.levelDb = levelDb;
        in.bowCue = cue;
        vm::MidiEventList out;
        tracker.process (in, settings, hop % 64, out);
        maxPerHop = std::max (maxPerHop, (int) out.size());
        for (const vm::MidiEvent& e : out)
            events.push_back ({ hop, e });
        ++hop;
    }

    void hold (int hops, float pitch, float levelDb, bool cue)
    {
        for (int i = 0; i < hops; ++i)
            step (pitch, levelDb, cue);
    }

    /** `depth` dB down over 3 hops, held for `hops`, back up over 3 hops. */
    void dip (float pitch, float baseDb, float depth, int hops, bool cue)
    {
        for (int i = 1; i <= 3; ++i)
            step (pitch, baseDb - depth * (float) i / 3.0f, cue);
        hold (hops, pitch, baseDb - depth, cue);
        for (int i = 2; i >= 0; --i)
            step (pitch, baseDb - depth * (float) i / 3.0f, cue);
    }

    int noteOns (int fromHop = 0) const
    {
        int n = 0;
        for (const CueHopEvent& h : events)
            n += h.hop >= fromHop && cueIsOn (h.e) ? 1 : 0;
        return n;
    }

    /** Note events from `fromHop` on, as "hop:+62 hop:-62 ..." for messages. */
    std::string notes (int fromHop = 0) const
    {
        std::string s;
        char buf[32];
        for (const CueHopEvent& h : events)
            if (h.hop >= fromHop && (cueIsOn (h.e) || cueIsOff (h.e)))
            {
                std::snprintf (buf, sizeof (buf), "%d:%c%d ", h.hop, cueIsOn (h.e) ? '+' : '-', h.e.bytes[1]);
                s += buf;
            }
        return s;
    }

    /** The note events of hop `h` in order: 'f' off, 'n' on, with their notes. */
    std::string hopNotes (int h) const
    {
        std::string s;
        for (const CueHopEvent& x : events)
            if (x.hop == h && (cueIsOn (x.e) || cueIsOff (x.e)))
                s += (cueIsOn (x.e) ? "n" : "f") + std::to_string (x.e.bytes[1]) + " ";
        return s;
    }

    /** The hop of the first note-on from `fromHop` on, or -1. */
    int firstOnFrom (int fromHop) const
    {
        for (const CueHopEvent& h : events)
            if (h.hop >= fromHop && cueIsOn (h.e))
                return h.hop;
        return -1;
    }

    std::vector<TimedEvent> timed() const
    {
        std::vector<TimedEvent> t;
        for (const CueHopEvent& h : events)
            t.push_back ({ (long long) h.hop * 64 + h.e.sampleOffset, h.e });
        return t;
    }
};

inline bool cueSameEvents (const std::vector<CueHopEvent>& a, const std::vector<CueHopEvent>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].hop != b[i].hop || ! cueSameEvent (a[i].e, b[i].e))
            return false;
    return true;
}

//==============================================================================
// The engine over a signal, with the cue as a function of the block's start time.

struct CueRun
{
    RunResult r;
    unsigned strokes = 0;
    std::vector<unsigned> attacks;      // harmonizerFrame().attack after each block
    std::vector<float> left, right;     // the audio harmonizer (with `sound`)
};

inline CueRun runCue (const Signal& sig, const vm::Settings& s, const std::function<bool (double)>& cueAt, bool sound = false)
{
    CueRun c;
    c.r.sampleRate = sig.sampleRate;
    vm::Engine engine;
    engine.prepare (sig.sampleRate);
    vm::MidiEventList out;
    out.reserve (4096);
    const long long total = (long long) sig.samples.size();
    if (sound)
    {
        c.left.assign (sig.samples.size(), 0.0f);
        c.right.assign (sig.samples.size(), 0.0f);
    }
    for (long long pos = 0; pos < total; pos += 64)
    {
        const int n = (int) std::min<long long> (64, total - pos);
        engine.setBowCue (cueAt ((double) pos / sig.sampleRate));
        out.clear();
        if (sound)
            engine.process (sig.samples.data() + pos, n, s, out, c.left.data() + pos, c.right.data() + pos);
        else
            engine.process (sig.samples.data() + pos, n, s, out);
        for (const vm::MidiEvent& e : out)
            c.r.events.push_back ({ pos + e.sampleOffset, e });
        c.attacks.push_back (engine.harmonizerFrame().attack);
    }
    c.strokes = engine.meter().bowStrokes;
    out.clear();
    engine.shutdown (out);
    for (const vm::MidiEvent& e : out)
        c.r.events.push_back ({ total, e });
    decode (c.r);
    return c;
}

inline bool cueSameTimed (const std::vector<TimedEvent>& a, const std::vector<TimedEvent>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].sample != b[i].sample || ! cueSameEvent (a[i].event, b[i].event))
            return false;
    return true;
}

inline std::function<bool (double)> cueNever()  { return [] (double) { return false; }; }
inline std::function<bool (double)> cueAlways() { return [] (double) { return true; }; }

/** The cue is on inside any of the windows [from, until). */
inline std::function<bool (double)> cueWindows (std::vector<std::pair<double, double>> windows)
{
    return [windows] (double t)
    {
        for (const auto& w : windows)
            if (t >= w.first && t < w.second)
                return true;
        return false;
    };
}

inline vm::Settings cueSettings (bool assist)
{
    vm::Settings s = baseSettings();
    s.bowAssist = assist;
    return s;
}

//==============================================================================
// B1 - B7 on the tracker alone: exact hops, exact rules.
inline void bowCueTrackerRules()
{
    const float d4 = 62.0f, e4 = 64.0f;

    // --- B3: a 6 dB dip while announced is a new stroke on the same note, in one hop.
    {
        CueRig with (true), without (true);
        for (CueRig* rig : { &with, &without })
        {
            const bool cue = rig == &with;
            rig->hold (150, d4, -20.0f, cue);
            rig->dip (d4, -20.0f, 6.0f, 12, cue);
            rig->hold (100, d4, -20.0f, cue);
        }
        check (without.noteOns() == 1, "B3: without a cue a 6 dB dip is no new stroke: %s", without.notes().c_str());
        check (with.noteOns() == 2, "B3: with the cue a 6 dB dip is a new stroke: %s", with.notes().c_str());
        const int h = with.firstOnFrom (150);
        check (h >= 0 && with.hopNotes (h) == "f62 n62 ", "B3: note-off then note-on of the same note in one hop: hop %d '%s'",
               h, h >= 0 ? with.hopNotes (h).c_str() : "");
        // The rise counts at min (6, 0.6 x 4.5) = 2.7 dB: on the way up -24 is not enough, -22 is.
        check (h == 150 + 3 + 12 + 1, "B3: the stroke at the hop the level is 2.7 dB up again (hop %d)", h);
        check (with.tracker.cueStrokes() == 1 && without.tracker.cueStrokes() == 0, "B3: cue strokes %u / %u",
               with.tracker.cueStrokes(), without.tracker.cueStrokes());
        check (with.tracker.attacks() == 2 && without.tracker.attacks() == 1, "attacks: %u / %u (fresh note + re-strike)",
               with.tracker.attacks(), without.tracker.attacks());
        int sameOffset = 0;
        for (const CueHopEvent& x : with.events)
            sameOffset += x.hop == h ? 1 : 0;
        check (sameOffset >= 2, "B3: the off and the on in the same hop and offset");
    }

    // --- bowCueDipDb: the dip must reach it; the setting is clamped to 3 .. 8.
    {
        int strokes[4] = {};
        const float dips[4] = { 8.0f, 20.0f, 1.0f, 3.0f };
        for (int i = 0; i < 4; ++i)
        {
            CueRig rig (true);
            rig.settings.bowCueDipDb = dips[i];
            rig.hold (150, d4, -20.0f, true);
            rig.dip (d4, -20.0f, 6.0f, 12, true);
            rig.hold (100, d4, -20.0f, true);
            strokes[i] = (int) rig.tracker.cueStrokes();
        }
        check (strokes[0] == 0, "bowCueDipDb 8: a 6 dB dip is too shallow");
        check (strokes[1] == 0, "bowCueDipDb 20 is clamped to 8: a 6 dB dip is too shallow");
        check (strokes[2] == 1 && strokes[3] == 1, "bowCueDipDb 1 is clamped to 3, 3 dB: a 6 dB dip counts (%d %d)", strokes[2], strokes[3]);
        CueRig shallow (true);
        shallow.hold (150, d4, -20.0f, true);
        shallow.dip (d4, -20.0f, 3.0f, 12, true);
        shallow.hold (100, d4, -20.0f, true);
        check (shallow.noteOns() == 1, "a 3 dB dip with the cue (4.5 dB) is no new stroke: %s", shallow.notes().c_str());

        // The clamp itself: 20 acts as 8 (an 8.5 dB dip counts), 1 and NaN act as 3 (2 dB does not, 6 dB does).
        struct Case { float setting, dip; unsigned expected; };
        const Case cases[] = { { 20.0f, 8.5f, 1 }, { 1.0f, 2.0f, 0 }, { std::numeric_limits<float>::quiet_NaN(), 2.0f, 0 },
                               { std::numeric_limits<float>::quiet_NaN(), 6.0f, 1 } };
        for (const Case& c : cases)
        {
            CueRig rig (true);
            rig.settings.bowCueDipDb = c.setting;
            rig.hold (150, d4, -20.0f, true);
            rig.dip (d4, -20.0f, c.dip, 12, true);
            rig.hold (100, d4, -20.0f, true);
            check (rig.tracker.cueStrokes() == c.expected, "bowCueDipDb %g, a %g dB dip: %u strokes, expected %u (clamped to 3 .. 8)",
                   (double) c.setting, (double) c.dip, rig.tracker.cueStrokes(), c.expected);
        }
    }

    // --- B2: the cue counts for 60 ms after it was last seen, not longer.
    {
        CueRig inGrace (true), late (true);
        inGrace.hold (150, d4, -20.0f, false);
        inGrace.step (d4, -20.0f, true);
        inGrace.hold (5, d4, -20.0f, false);
        inGrace.dip (d4, -20.0f, 6.0f, 8, false);        // over within 60 ms of the cue
        inGrace.hold (100, d4, -20.0f, false);
        late.hold (150, d4, -20.0f, false);
        late.step (d4, -20.0f, true);
        late.hold (50, d4, -20.0f, false);               // 67 ms: the cue is gone
        late.dip (d4, -20.0f, 6.0f, 8, false);
        late.hold (100, d4, -20.0f, false);
        check (inGrace.tracker.cueStrokes() == 1, "B2: a dip within 60 ms of the cue counts: %s", inGrace.notes().c_str());
        check (late.tracker.cueStrokes() == 0 && late.noteOns() == 1, "B2: a dip 67 ms after the cue does not: %s", late.notes().c_str());

        // A cue that ends while its dip is armed: the dip is dropped, nothing is struck later.
        CueRig ended (true);
        ended.hold (150, d4, -20.0f, true);
        for (int i = 1; i <= 3; ++i)
            ended.step (d4, -20.0f - 2.0f * (float) i, true);   // armed at -26
        ended.hold (60, d4, -26.0f, false);                      // the cue goes (80 ms)
        ended.hold (100, d4, -20.0f, false);                     // the level comes back
        check (ended.tracker.cueStrokes() == 0 && ended.noteOns() == 1, "B2: an armed dip dies with its cue: %s", ended.notes().c_str());

        // The assist switched off (the camera stops) while the cue still says so: 2.0 at once.
        CueRig switched (true);
        switched.hold (150, d4, -20.0f, true);
        switched.settings.bowAssist = false;
        switched.hold (2, d4, -20.0f, true);
        switched.dip (d4, -20.0f, 6.0f, 8, true);
        switched.hold (100, d4, -20.0f, true);
        check (switched.tracker.cueStrokes() == 0 && switched.noteOns() == 1, "B1: without the assist a cue counts for nothing: %s",
               switched.notes().c_str());
    }

    // --- B7: one new stroke per window; a new window after 60 ms without the cue.
    {
        CueRig rig (true);
        rig.hold (150, d4, -20.0f, true);
        rig.dip (d4, -20.0f, 6.0f, 12, true);
        rig.hold (150, d4, -20.0f, true);
        rig.dip (d4, -20.0f, 6.0f, 12, true);       // same window: spent
        rig.hold (150, d4, -20.0f, true);
        check (rig.tracker.cueStrokes() == 1 && rig.noteOns() == 2, "B7: two dips in one window give one stroke: %s", rig.notes().c_str());
        rig.hold (80, d4, -20.0f, false);           // 107 ms without the cue
        rig.hold (40, d4, -20.0f, true);
        rig.dip (d4, -20.0f, 6.0f, 12, true);
        rig.hold (100, d4, -20.0f, true);
        check (rig.tracker.cueStrokes() == 2 && rig.noteOns() == 3, "B7: the next window has its stroke: %s", rig.notes().c_str());
    }

    // --- B6: a dip of 9 dB or more is 2.0's stroke, cue or not, and it spends the window.
    {
        CueRig with (true), without (true);
        for (CueRig* rig : { &with, &without })
        {
            const bool cue = rig == &with;
            rig->hold (150, d4, -20.0f, cue);
            rig->dip (d4, -20.0f, 15.0f, 15, cue);
            rig->hold (150, d4, -20.0f, cue);
            rig->dip (d4, -20.0f, 6.0f, 12, cue);   // soft, same window
            rig->hold (100, d4, -20.0f, cue);
        }
        check (cueSameEvents (with.events, without.events), "B6: a 15 dB dip with the cue: the same events as without (%s | %s)",
               with.notes().c_str(), without.notes().c_str());
        check (with.noteOns() == 2 && with.tracker.cueStrokes() == 0, "B6: 2.0's new stroke, no cue stroke, the soft dip after it spent: %s",
               with.notes().c_str());
        const int h = with.firstOnFrom (150);
        check (h >= 0 && with.hopNotes (h) == "n62 ", "B6: 2.0's way, the new note after the note-off in an earlier hop: '%s'",
               h >= 0 ? with.hopNotes (h).c_str() : "");
    }

    // --- A young note (< 40 ms) and a dying one get no new stroke; neither spends the window.
    {
        CueRig young (true);
        young.hold (10, d4, -20.0f, true);          // note-on at hop 2
        young.dip (d4, -20.0f, 6.0f, 4, true);      // risen 20 ms into the note
        young.hold (200, d4, -20.0f, true);
        const int strokesYoung = (int) young.tracker.cueStrokes();
        young.dip (d4, -20.0f, 6.0f, 12, true);
        young.hold (100, d4, -20.0f, true);
        check (strokesYoung == 0, "a dip 20 ms into a note is no new stroke: %s", young.notes().c_str());
        check (young.tracker.cueStrokes() == 1, "... and the window is still open for a later dip: %s", young.notes().c_str());

        CueRig dying (true);
        dying.hold (100, d4, -10.0f, true);
        for (int i = 0; i < 300; ++i)
            dying.step (d4, -10.0f - 0.05f * (float) i, true);   // 37 dB/s down, slower than the recent max falls
        dying.dip (d4, -25.0f, 6.0f, 12, true);                  // 14 dB under the note's peak
        dying.hold (40, d4, -25.0f, true);
        check (dying.tracker.cueStrokes() == 0 && dying.noteOns() == 1, "a dip while the note dies away is no new stroke: %s",
               dying.notes().c_str());
    }

    // --- B4: a step while the cue's dip is armed: note-off old, then note-on new, one hop.
    {
        CueRig with (true), without (true);
        for (CueRig* rig : { &with, &without })
        {
            const bool cue = rig == &with;
            rig->hold (150, d4, -20.0f, cue);
            for (int i = 1; i <= 3; ++i)
                rig->step (d4, -20.0f - 2.0f * (float) i, cue);   // armed at -26
            rig->hold (6, e4, -26.0f, cue);                         // the finger lands in the dip
            rig->hold (100, e4, -20.0f, cue);
        }
        const int hw = with.firstOnFrom (150), hn = without.firstOnFrom (150);
        check (hn >= 0 && without.hopNotes (hn) == "n64 f62 ", "B4: without a cue the change is legato: '%s'",
               hn >= 0 ? without.hopNotes (hn).c_str() : "");
        check (hw >= 0 && with.hopNotes (hw) == "f62 n64 ", "B4: with the cue, off 62 then on 64: '%s'", hw >= 0 ? with.hopNotes (hw).c_str() : "");
        check (hw == hn, "B4: at the same hop as the legato change (%d vs %d)", hw, hn);
        check (with.noteOns() == 2, "B4: no second trigger: %s", with.notes().c_str());
        check (with.tracker.cueStrokes() == 1 && with.tracker.attacks() == 2 && without.tracker.attacks() == 1,
               "B4: one cue stroke, a new attack (%u, %u / %u)", with.tracker.cueStrokes(), with.tracker.attacks(), without.tracker.attacks());
    }

    // --- B4 safety: a step without a dip stays legato, cue or not; a young note too.
    {
        CueRig with (true), without (true);
        for (CueRig* rig : { &with, &without })
        {
            const bool cue = rig == &with;
            rig->hold (150, d4, -20.0f, cue);
            rig->hold (100, e4, -20.0f, cue);
        }
        check (cueSameEvents (with.events, without.events), "B4: a step without a dip is the same legato change with the cue: %s | %s",
               with.notes().c_str(), without.notes().c_str());
        check (with.tracker.attacks() == 1, "B4: a legato change is no new attack (%u)", with.tracker.attacks());

        CueRig young (true);
        young.hold (12, d4, -20.0f, true);           // 13 ms old
        for (int i = 1; i <= 3; ++i)
            young.step (d4, -20.0f - 2.0f * (float) i, true);
        young.hold (6, e4, -26.0f, true);            // 25 ms old when the step is believed
        young.hold (100, e4, -20.0f, true);
        const int h = young.firstOnFrom (3);
        check (h >= 0 && young.hopNotes (h) == "n64 f62 ", "B4: a young note changes legato: '%s'", h >= 0 ? young.hopNotes (h).c_str() : "");
    }

    // --- B5: the rise comes during a pitch transition and waits for its outcome.
    {
        auto prelude = [] (CueRig& rig, float d)
        {
            rig.hold (150, d, -20.0f, true);
            for (int i = 1; i <= 3; ++i)
                rig.step (d, -20.0f - 2.0f * (float) i, true);   // armed at -26
            rig.hold (3, d, -26.0f, true);
        };

        CueRig stepRig (true);
        prelude (stepRig, d4);
        stepRig.step (e4, -26.0f, true);     // the transition starts
        stepRig.step (e4, -22.0f, true);     // the rise: waits
        const int waited = stepRig.noteOns (150);
        stepRig.hold (100, e4, -20.0f, true);
        const int h = stepRig.firstOnFrom (150);
        check (waited == 0, "B5: nothing while the pitch is in a transition");
        check (h >= 0 && stepRig.hopNotes (h) == "f62 n64 ", "B5: a step after the rise is B4: '%s'", h >= 0 ? stepRig.hopNotes (h).c_str() : "");

        CueRig back (true);
        prelude (back, d4);
        back.step (e4, -26.0f, true);        // a stray estimate ...
        back.step (e4, -22.0f, true);        // ... the rise waits ...
        const int at = back.hop;
        back.step (d4, -20.0f, true);        // ... and the pitch is back: B3 at this hop
        back.hold (100, d4, -20.0f, true);
        check (back.hopNotes (at) == "f62 n62 ", "B5: a return to the old note is B3 at that hop: '%s' (%s)", back.hopNotes (at).c_str(),
               back.notes().c_str());
        check (back.tracker.cueStrokes() == 1, "B5: one stroke");

        CueRig slide (true);
        prelude (slide, d4);
        slide.step (62.45f, -26.0f, true);   // not a new note: a little higher on the same one
        slide.step (62.45f, -22.0f, true);
        slide.hold (10, 62.45f, -20.0f, true);
        slide.hold (100, e4, -20.0f, true);  // a plain step 20 ms later: legato, the rise is gone
        const int hs = slide.firstOnFrom (150);
        check (slide.tracker.cueStrokes() == 0 && hs >= 0 && slide.hopNotes (hs) == "n64 f62 ",
               "B5: no step, no return: the rise is dropped, a later step is legato: %s", slide.notes().c_str());

        // A transition held longer than 60 ms (the jump guard's lock) drops the rise: legato then.
        CueRig locked (true);
        locked.settings.jumpGuard = true;
        locked.settings.jumpWindowMs = 200.0f;
        locked.settings.jumpLockMs = 150.0f;
        locked.hold (45, d4, -20.0f, true);                  // 57 ms old
        for (int i = 1; i <= 3; ++i)
            locked.step (d4, -20.0f - 2.0f * (float) i, true);
        locked.step (69.0f, -26.0f, true);                   // a fifth up: locked for 150 ms
        locked.step (69.0f, -22.0f, true);                   // the rise waits
        locked.hold (200, 69.0f, -20.0f, true);
        const int hl = locked.firstOnFrom (10);
        check (hl >= 0 && locked.hopNotes (hl) == "n69 f62 " && locked.tracker.cueStrokes() == 0,
               "B5: after 60 ms the waiting rise is dropped, the change is legato: '%s'", hl >= 0 ? locked.hopNotes (hl).c_str() : "");
    }

    // --- Quantized bends: B3 and B4 the same.
    {
        CueRig rig (true);
        rig.settings.bendMode = vm::BendMode::Quantized;
        rig.hold (150, d4, -20.0f, true);
        rig.dip (d4, -20.0f, 6.0f, 12, true);
        rig.hold (150, d4, -20.0f, false);
        rig.hold (60, d4, -20.0f, true);
        for (int i = 1; i <= 3; ++i)
            rig.step (d4, -20.0f - 2.0f * (float) i, true);
        rig.hold (8, e4, -26.0f, true);
        rig.hold (100, e4, -20.0f, true);
        check (rig.tracker.cueStrokes() == 2, "quantized: B3 and B4 (%s)", rig.notes().c_str());
        check (cueProtocolProblems (rig.timed()) == 0, "quantized: note protocol");
    }
}

//==============================================================================
// B1 on the tracker: random input, the cue never on or the assist off -> 2.0 event for event.
// With the cue: never more than Engine::kMaxEventsPerHop per hop (critique 3.1), clean notes.
inline void bowCueTrackerRandom()
{
    std::mt19937 rng (20261128);
    auto uni = [&rng] (double a, double b) { return std::uniform_real_distribution<double> (a, b) (rng); };
    auto pick = [&rng] (int a, int b) { return std::uniform_int_distribution<int> (a, b) (rng); };

    struct Hop { vm::NoteTracker::Input in; bool cue = false; };
    int identical = 0, rounds = 0, maxPerHop = 0, strokesTotal = 0, b4Total = 0, problems = 0, stuck = 0;

    for (int round = 0; round < 60; ++round)
    {
        // An input: notes with steps, dips of every depth, stray estimates, gaps; cue windows.
        std::vector<Hop> hops;
        float pitch = (float) uni (55.0, 80.0), level = (float) uni (-40.0, -12.0);
        bool cueNow = false;
        while (hops.size() < 6000)
        {
            const int kind = pick (0, 9);
            const int len = pick (3, 120);
            if (pick (0, 5) == 0)
                cueNow = ! cueNow;
            for (int i = 0; i < len; ++i)
            {
                Hop h;
                h.cue = cueNow;
                h.in.voiced = true;
                h.in.pitch = pitch + (float) uni (-0.05, 0.05);
                h.in.clarity = (float) uni (0.6, 1.0);
                h.in.hintClarity = h.in.clarity;
                h.in.octaveDoubt = pick (0, 50) == 0;
                float l = level;
                if (kind == 1)      l = level - (float) uni (2.0, 16.0) * std::sin (3.14159f * (float) i / (float) len);   // a dip
                else if (kind == 2) h.in.pitch = pitch + (i < 2 ? (float) uni (-3.0, 3.0) : 0.0f);                       // a stray estimate
                else if (kind == 3) h.in.voiced = i % 7 != 0;                                                            // flicker
                else if (kind == 4 && i == 0) pitch += (float) pick (-7, 7);                                              // a step ...
                else if (kind == 5 && i < len / 2) l = level - (float) uni (4.0, 9.0);                                    // ... into a dip
                else if (kind == 6) { l = -90.0f; h.in.voiced = false; }                                                  // rest
                else if (kind == 7) l = level + (float) uni (-6.0, 6.0);
                else if (kind == 8) h.in.pitch = pitch + 0.02f * (float) i;                                               // a slide
                if (kind == 5 && i == len / 3)
                    pitch += (float) pick (-5, 5);
                h.in.levelDb = l;
                hops.push_back (h);
            }
            if (kind == 8)
                pitch += 0.02f * (float) len;
            pitch = std::min (90.0f, std::max (40.0f, pitch));
            level = std::min (-8.0f, std::max (-45.0f, level + (float) uni (-4.0, 4.0)));
        }

        vm::Settings base = baseSettings();
        base.bendMode = (vm::BendMode) pick (0, 2);
        base.dynamics = (vm::DynamicsMode) pick (0, 2);
        base.dynamicsTarget = (vm::DynamicsTarget) pick (0, 3);
        base.articulation = (vm::Articulation) pick (0, 2);
        base.response = (vm::Response) pick (0, 2);
        base.bowCueDipDb = (float) uni (0.0, 12.0);

        // Settings that change now and then (the same sequence for every run).
        std::vector<std::pair<int, vm::Settings>> changes;
        {
            vm::Settings s = base;
            for (int h = 0; h < (int) hops.size(); h += pick (20, 600))
            {
                const int what = pick (0, 6);
                if (what == 0)      s.midiChannel = pick (1, 16);
                else if (what == 1) s.dynamicsTarget = (vm::DynamicsTarget) pick (0, 3);
                else if (what == 2) s.dynamics = (vm::DynamicsMode) pick (0, 2);
                else if (what == 3) s.bendMode = (vm::BendMode) pick (0, 2);
                else if (what == 4) s.bendRangeSemis = (float) pick (1, 48);
                else if (what == 5) s.bowCueDipDb = (float) uni (0.0, 12.0);
                else                s.dynamicsSmoothingMs = (float) uni (0.0, 150.0);
                changes.push_back ({ h, s });
            }
        }

        auto runTracker = [&] (bool assist, int cueMode, std::vector<CueHopEvent>& events, int& worst, unsigned& strokes, int& b4)
        {
            vm::NoteTracker t;
            t.prepare (750.0);
            vm::Settings s = base;
            size_t next = 0;
            worst = 0;
            b4 = 0;
            vm::MidiEventList out;
            for (int h = 0; h < (int) hops.size(); ++h)
            {
                while (next < changes.size() && changes[next].first <= h)
                    s = changes[next++].second;
                s.bowAssist = assist;
                vm::NoteTracker::Input in = hops[(size_t) h].in;
                in.bowCue = cueMode == 0 ? false : (cueMode == 1 ? hops[(size_t) h].cue : true);
                out.clear();
                t.process (in, s, h % 64, out);
                worst = std::max (worst, (int) out.size());
                // B4: an off, then an on of another note, in one hop
                for (size_t i = 0; i + 1 < out.size(); ++i)
                    if (cueIsOff (out[i]))
                        for (size_t j = i + 1; j < out.size(); ++j)
                            if (cueIsOn (out[j]) && out[j].bytes[1] != out[i].bytes[1])
                                ++b4;
                for (const vm::MidiEvent& e : out)
                    events.push_back ({ h, e });
            }
            out.clear();
            t.shutdown (0, out);
            for (const vm::MidiEvent& e : out)
                events.push_back ({ (int) hops.size(), e });
            strokes = t.cueStrokes();
        };

        std::vector<CueHopEvent> off, assistNoCue, cueNoAssist, live;
        int w0 = 0, w1 = 0, w2 = 0, w3 = 0, b4a = 0, b4b = 0, b4c = 0, b4d = 0;
        unsigned s0 = 0, s1 = 0, s2 = 0, s3 = 0;
        runTracker (false, 0, off, w0, s0, b4a);
        runTracker (true, 0, assistNoCue, w1, s1, b4b);
        runTracker (false, 2, cueNoAssist, w2, s2, b4c);
        runTracker (true, 1, live, w3, s3, b4d);
        ++rounds;
        const bool same = cueSameEvents (off, assistNoCue) && cueSameEvents (off, cueNoAssist);
        identical += same ? 1 : 0;
        check (same, "round %d: B1 - the assist without a cue, or a cue without the assist, changes the events", round);
        check (s1 == 0 && s2 == 0 && b4b == b4a && b4c == b4a, "round %d: cue strokes without the cue or the assist (%u, %u)", round, s1, s2);
        maxPerHop = std::max ({ maxPerHop, w0, w1, w2, w3 });
        strokesTotal += (int) s3;
        b4Total += b4d - b4a;

        std::vector<TimedEvent> timed;
        for (const CueHopEvent& h : live)
            timed.push_back ({ (long long) h.hop * 64 + h.e.sampleOffset, h.e });
        int st = 0;
        problems += cueProtocolProblems (timed, &st);
        stuck += st;
    }
    check (maxPerHop <= vm::Engine::kMaxEventsPerHop, "%d events in one hop, the bound is %d", maxPerHop, vm::Engine::kMaxEventsPerHop);
    check (problems == 0 && stuck == 0, "with the cue: %d note protocol problems, %d stuck notes", problems, stuck);
    check (strokesTotal >= 100 && b4Total >= 10, "the stress makes B3 and B4 often enough to mean something (%d strokes, %d B4)",
           strokesTotal, b4Total);
    info ("tracker, %d random runs of 8 s: B1 identical in %d; with the cue %d strokes (%d more off-then-on changes than without), "
          "at most %d events per hop (bound %d)", rounds, identical, strokesTotal, b4Total, maxPerHop, vm::Engine::kMaxEventsPerHop);
}

//==============================================================================
// The design's cases (camera 11.6) through the whole engine, from synthesised sound.
inline void bowCueEngine()
{
    const double fs = 48000.0;

    // --- B1: 2.0's bow strokes, legato and vibrato: the assist without a cue changes nothing.
    {
        std::vector<std::vector<Segment>> signals;
        { std::vector<Segment> s = { rest (0.1) }; for (int i = 0; i < 6; ++i) { s.push_back (tone (67, 0.18, -20.0, 0.015)); s.push_back (rest (0.03)); } s.push_back (rest (0.2)); signals.push_back (s); }
        { std::vector<Segment> s = { rest (0.1), tone (62, 0.2, -20.0, 0.02) }; for (int i = 0; i < 4; ++i) { s.push_back (tone (62, 0.02, -38.0, 0.0)); s.push_back (tone (62, 0.2, -20.0, 0.0)); } s.push_back (rest (0.2)); signals.push_back (s); }
        { std::vector<Segment> s = { rest (0.1), tone (38, 0.3, -20.0, 0.04) }; for (int i = 0; i < 3; ++i) { s.push_back (tone (38, 0.04, -38.0, 0.0)); s.push_back (tone (38, 0.3, -20.0, 0.0)); } s.push_back (rest (0.2)); signals.push_back (s); }
        { std::vector<Segment> s = { rest (0.1), tone (62, 0.3, -20.0, 0.02) }; for (int i = 0; i < 4; ++i) { s.push_back (tone (62, 0.02, -23.0, 0.0)); s.push_back (tone (62, 0.3, -20.0, 0.0)); } s.push_back (rest (0.2)); signals.push_back (s); }
        { std::vector<Segment> s = { rest (0.1) }; for (int i = 0; i < 12; ++i) { s.push_back (tone (74, 0.063, -20.0, 0.008)); s.push_back (tone (74, 0.02, -40.0, 0.0)); } s.push_back (rest (0.2)); signals.push_back (s); }
        { Segment v = tone (64, 2.0, -20.0, 0.03); v.vibratoDepth = 0.35; v.vibratoRateHz = 6.5; v.vibratoAmDb = 3.5; signals.push_back ({ rest (0.1), v, rest (0.2) }); }
        { std::vector<Segment> s = { rest (0.1) }; for (int n = 62; n <= 74; ++n) s.push_back (tone (n, 0.15, -20.0, n == 62 ? 0.02 : 0.0)); s.push_back (rest (0.2)); signals.push_back (s); }

        int same = 0;
        for (size_t i = 0; i < signals.size(); ++i)
        {
            Synth synth (fs, 40 + (unsigned) i);
            const Signal sig = synth.render (signals[i], Timbre());
            const CueRun off = runCue (sig, cueSettings (false), cueNever());
            const CueRun assist = runCue (sig, cueSettings (true), cueNever());
            const CueRun noAssist = runCue (sig, cueSettings (false), cueAlways());
            const bool ok = cueSameTimed (off.r.events, assist.r.events) && cueSameTimed (off.r.events, noAssist.r.events);
            same += ok ? 1 : 0;
            check (ok, "B1, signal %d: the assist without a cue or a cue without the assist changes the MIDI (%s | %s)",
                   (int) i, describeNotes (off.r).c_str(), describeNotes (assist.r).c_str());
        }
        info ("B1: %d of %d 2.0 signals byte for byte the same with the assist and no cue", same, (int) signals.size());
    }

    // --- Soft changes of bow on D4: 6 x (0.4 s at -20 dB, 20 ms at -26 dB).
    {
        std::vector<Segment> segs = { rest (0.1) };
        std::vector<std::pair<double, double>> dips, windows;
        double t = 0.1;
        for (int i = 0; i < 6; ++i)
        {
            segs.push_back (tone (62, 0.4, -20.0, i == 0 ? 0.02 : 0.0));
            t += 0.4;
            segs.push_back (tone (62, 0.02, -26.0, 0.0));
            dips.push_back ({ t, t + 0.02 });
            windows.push_back ({ t + 0.01 - 0.1, t + 0.01 + 0.12 });
            t += 0.02;
        }
        segs.push_back (tone (62, 0.4, -20.0, 0.0));
        segs.push_back (rest (0.2));
        Synth synth (fs, 61);
        const Signal sig = synth.render (segs, Timbre());

        const CueRun none = runCue (sig, cueSettings (true), cueNever());
        const CueRun cue = runCue (sig, cueSettings (true), cueWindows (windows));
        vm::Settings deep = cueSettings (true);
        deep.bowCueDipDb = 8.0f;
        const CueRun eight = runCue (sig, deep, cueWindows (windows));
        checkProtocol (cue.r, "soft bow changes with the cue");
        check (none.r.notes.size() == 1, "soft bow changes without a cue: one note, got %s", describeNotes (none.r).c_str());
        check (eight.r.notes.size() == 1, "soft bow changes, cue dip 8 dB: one note, got %s", describeNotes (eight.r).c_str());
        check (cue.r.notes.size() == 7, "soft bow changes with the cue: seven notes, got %s", describeNotes (cue.r).c_str());
        check (cue.strokes == 6 && none.strokes == 0, "meter: %u cue strokes (6), %u without", cue.strokes, none.strokes);

        double worstMs = 0.0;
        for (size_t i = 1; i < cue.r.notes.size() && i <= dips.size(); ++i)
        {
            const Note& prev = cue.r.notes[i - 1];
            const Note& n = cue.r.notes[i];
            const double ms = (n.on - dips[i - 1].second) * 1000.0;
            worstMs = std::max (worstMs, ms);
            check (n.note == 62 && prev.note == 62, "stroke %d: note %d after %d", (int) i, n.note, prev.note);
            check (n.on >= dips[i - 1].first && ms <= 15.0, "stroke %d: note-on %.1f ms after the dip's end", (int) i, ms);
            check (std::abs (prev.off - n.on) < 1.0e-9, "stroke %d: the note-off at the same sample as the note-on", (int) i);
        }
        // order inside the sample: the note-off comes first
        int offFirst = 0;
        for (size_t i = 1; i < cue.r.events.size(); ++i)
            if (cueIsOn (cue.r.events[i].event) && cue.r.events[i].sample > 0)
                for (size_t j = i; j-- > 0 && cue.r.events[j].sample == cue.r.events[i].sample;)
                    if (cueIsOff (cue.r.events[j].event) && cue.r.events[j].event.bytes[1] == cue.r.events[i].event.bytes[1])
                    {
                        ++offFirst;
                        break;
                    }
        check (offFirst == 6, "the off before the on in each of the 6 re-strikes (%d)", offFirst);
        info ("soft bow changes, D4, 6 dB for 20 ms: 1 note without the cue, %d with (new note-on at most %.1f ms after the dip), "
              "%d with an 8 dB cue dip", (int) cue.r.notes.size(), worstMs, (int) eight.r.notes.size());

        // A cue window that opens 50 ms after the dip's rise: no late re-strike.
        std::vector<std::pair<double, double>> late;
        for (const auto& d : dips)
            late.push_back ({ d.second + 0.05, d.second + 0.25 });
        const CueRun lateRun = runCue (sig, cueSettings (true), cueWindows (late));
        check (lateRun.r.notes.size() == 1, "a cue 50 ms after each dip: one note, got %s", describeNotes (lateRun.r).c_str());

        // -3 dB with the cue all the time: one note.
        std::vector<Segment> shallow;
        for (const Segment& s : segs)
        {
            Segment x = s;
            if (! x.silent && x.levelStartDb < -25.0)
                x.levelStartDb = x.levelEndDb = -23.0;
            shallow.push_back (x);
        }
        Synth synth3 (fs, 62);
        const CueRun three = runCue (synth3.render (shallow, Timbre()), cueSettings (true), cueAlways());
        check (three.r.notes.size() == 1, "a 3 dB dip with the cue: one note, got %s", describeNotes (three.r).c_str());
    }

    // --- Vibrato with loudness changes, the cue on for the whole note.
    {
        int notesAt[2] = {};
        int windowed = 0;
        const double am[2] = { 3.5, 5.0 };
        for (int k = 0; k < 2; ++k)
        {
            Segment v = tone (64, 4.0, -20.0, 0.03);
            v.vibratoDepth = 0.35;
            v.vibratoRateHz = 6.5;
            v.vibratoAmDb = am[k];
            Synth synth (fs, 70 + (unsigned) k);
            const Signal sig = synth.render ({ rest (0.1), v, rest (0.2) }, Timbre());
            const CueRun r = runCue (sig, cueSettings (true), cueAlways());
            checkProtocol (r.r, "vibrato with the cue");
            notesAt[k] = (int) r.r.notes.size();
            if (k == 1)
            {
                // eight windows of 0.3 s, 0.2 s apart
                std::vector<std::pair<double, double>> w;
                for (int i = 0; i < 8; ++i)
                    w.push_back ({ 0.2 + 0.5 * i, 0.5 + 0.5 * i });
                const CueRun rw = runCue (sig, cueSettings (true), cueWindows (w));
                windowed = (int) rw.r.notes.size();
                check (windowed <= 1 + 8, "vibrato +-5 dB, eight windows: at most one new stroke each, got %d notes", windowed);
            }
        }
        check (notesAt[0] == 1, "vibrato +-3.5 dB with the cue all along: one note, got %d", notesAt[0]);
        check (notesAt[1] <= 2, "vibrato +-5 dB with the cue all along: at most one new stroke (B7), got %d notes", notesAt[1]);
        info ("vibrato with loudness, cue on for 4 s: +-3.5 dB %d note(s), +-5 dB %d; +-5 dB in eight windows: %d",
              notesAt[0], notesAt[1], windowed);
    }

    // --- B4 through the engine: D4 -> E4 with a 6 dB dip at the change.
    {
        const double change = 0.51;
        const std::vector<Segment> segs = { rest (0.1), tone (62, 0.4, -20.0, 0.02), tone (62, 0.01, -26.0, 0.0),
                                            tone (64, 0.015, -26.0, 0.0), tone (64, 0.4, -20.0, 0.0), rest (0.2) };
        Synth synth (fs, 81);
        const Signal sig = synth.render (segs, Timbre());
        const auto window = cueWindows ({ { change - 0.1, change + 0.12 } });

        const CueRun legato = runCue (sig, cueSettings (true), cueNever());
        const CueRun clean = runCue (sig, cueSettings (true), window);
        checkProtocol (clean.r, "B4 with the cue");
        auto sequence = [] (const RunResult& r)
        {
            std::string s;
            for (const TimedEvent& te : r.events)
                if (cueIsOn (te.event) || cueIsOff (te.event))
                    s += (cueIsOn (te.event) ? "n" : "f") + std::to_string (te.event.bytes[1]) + "@" + std::to_string (te.sample) + " ";
            return s;
        };
        // `first`, then `second` later at the same sample (bend and controllers may come between)
        auto findPair = [] (const RunResult& r, int first, bool firstIsOn, int second, bool secondIsOn)
        {
            for (size_t i = 0; i < r.events.size(); ++i)
            {
                const vm::MidiEvent& a = r.events[i].event;
                if (! ((firstIsOn ? cueIsOn (a) : cueIsOff (a)) && a.bytes[1] == first))
                    continue;
                for (size_t j = i + 1; j < r.events.size() && r.events[j].sample == r.events[i].sample; ++j)
                {
                    const vm::MidiEvent& b = r.events[j].event;
                    if ((secondIsOn ? cueIsOn (b) : cueIsOff (b)) && b.bytes[1] == second)
                        return true;
                }
            }
            return false;
        };
        check (legato.r.notes.size() == 2 && findPair (legato.r, 64, true, 62, false),
               "B4 without a cue: legato, on 64 before off 62: %s", sequence (legato.r).c_str());
        check (clean.r.notes.size() == 2 && findPair (clean.r, 62, false, 64, true),
               "B4 with the cue: off 62, then on 64 at the same offset: %s", sequence (clean.r).c_str());
        int ons64 = 0;
        for (const Note& n : clean.r.notes)
            ons64 += n.note == 64 && n.on >= change - 0.1 && n.on < change + 0.12 ? 1 : 0;
        check (ons64 == 1, "B4: exactly one note-on 64 in the window (%d)", ons64);
        check (clean.strokes == 1, "B4: one cue stroke on the meter (%u)", clean.strokes);

        // with the harmony (diatonic C major on channel 2): its notes end and start at that offset too
        vm::Settings h = cueSettings (true);
        h.triad = true;
        h.triadChannel = 2;
        h.harmonyMode = vm::HarmonyMode::Diatonic;
        const CueRun harm = runCue (sig, h, window);
        int stuck = 0;
        check (cueProtocolProblems (harm.r.events, &stuck) == 0 && stuck == 0, "B4 with the harmony: note protocol (%d stuck)", stuck);
        long long at = -1;
        for (const TimedEvent& te : harm.r.events)
            if (cueIsOn (te.event) && te.event.bytes[1] == 64 && (te.event.bytes[0] & 0x0F) == 0)
                at = te.sample;
        int offs = 0, ons = 0, harmOns = 0, harmOffs = 0;
        bool order = true;
        for (const TimedEvent& te : harm.r.events)
        {
            if (te.sample != at)
                continue;
            if (cueIsOff (te.event)) { ++offs; order = order && ons == 0; harmOffs += (te.event.bytes[0] & 0x0F) == 1 ? 1 : 0; }
            if (cueIsOn (te.event))  { ++ons; harmOns += (te.event.bytes[0] & 0x0F) == 1 ? 1 : 0; }
        }
        check (at >= 0 && order && harmOffs >= 1 && harmOns >= 1, "B4 with the harmony: at the change %d offs (%d harmony) before %d ons "
               "(%d harmony): %s", offs, harmOffs, ons, harmOns, sequence (harm.r).c_str());

        // releaseMs 500, overlapMs 0: the old note ends at the change and does not ring on
        vm::Settings rel = cueSettings (true);
        rel.releaseMs = 500.0f;
        const CueRun released = runCue (sig, rel, window);
        checkProtocol (released.r, "B4 with a release");
        check (released.r.notes.size() == 2 && std::abs (released.r.notes[0].off - released.r.notes[1].on) < 0.001,
               "B4 with releaseMs 500: the old note ends at the change: %s", describeNotes (released.r).c_str());

        // B4 safety: the same change without the dip, the cue on: legato as without a cue
        Synth synth2 (fs, 82);
        const Signal plain = synth2.render ({ rest (0.1), tone (62, 0.4, -20.0, 0.02), tone (64, 0.4, -20.0, 0.0), rest (0.2) }, Timbre());
        const CueRun a = runCue (plain, cueSettings (true), cueAlways());
        const CueRun b = runCue (plain, cueSettings (false), cueNever());
        check (cueSameTimed (a.r.events, b.r.events), "B4 safety: a change without a dip is the same with the cue: %s | %s",
               describeNotes (a.r).c_str(), describeNotes (b.r).c_str());
    }

    // --- B6: a deep dip (2.0's change of bow), with and without the cue: the same notes.
    {
        Synth synth (fs, 91);
        const Signal sig = synth.render ({ rest (0.1), tone (62, 0.4, -20.0, 0.02), tone (62, 0.03, -40.0, 0.0),
                                           tone (62, 0.4, -20.0, 0.0), rest (0.2) }, Timbre());
        const CueRun with = runCue (sig, cueSettings (true), cueAlways());
        const CueRun without = runCue (sig, cueSettings (true), cueNever());
        bool same = with.r.notes.size() == without.r.notes.size() && with.r.notes.size() == 2;
        for (size_t i = 0; same && i < with.r.notes.size(); ++i)
            same = with.r.notes[i].note == without.r.notes[i].note && std::abs (with.r.notes[i].on - without.r.notes[i].on) <= 0.002
                && std::abs (with.r.notes[i].off - without.r.notes[i].off) <= 0.002;
        check (same, "B6: a 20 dB dip gives the same notes with the cue: %s | %s", describeNotes (with.r).c_str(), describeNotes (without.r).c_str());
        check (with.strokes == 0, "B6: no cue stroke on the meter (%u)", with.strokes);
    }

    // --- Ringing, held and MPE notes around the cue's strokes: clean MIDI (critique 3.2).
    {
        std::vector<Segment> segs = { rest (0.1), tone (62, 0.4, -20.0, 0.02), tone (62, 0.02, -26.0, 0.0), tone (62, 0.4, -20.0, 0.0),
                                      tone (62, 0.01, -26.0, 0.0), tone (61, 0.015, -26.0, 0.0), tone (61, 0.4, -20.0, 0.0),
                                      tone (61, 0.01, -26.0, 0.0), tone (64, 0.015, -26.0, 0.0), tone (64, 0.4, -20.0, 0.0), rest (0.3) };
        Synth synth (fs, 95);
        const Signal sig = synth.render (segs, Timbre());
        const auto window = cueWindows ({ { 0.4, 0.65 }, { 0.85, 1.1 }, { 1.3, 1.55 } });
        struct Case { const char* name; vm::Settings s; };
        std::vector<Case> cases;
        { vm::Settings s = cueSettings (true); s.releaseMs = 300.0f; s.triad = true; cases.push_back ({ "release 300 ms + harmony", s }); }
        { vm::Settings s = cueSettings (true); s.overlapMs = 200.0f; s.triad = true; cases.push_back ({ "overlap 200 ms + harmony", s }); }
        { vm::Settings s = cueSettings (true); s.releaseMs = 300.0f; s.overlapMs = 200.0f; cases.push_back ({ "release + overlap", s }); }
        { vm::Settings s = cueSettings (true); s.keyFilter = true; s.pentaSustain = true; s.triad = true; cases.push_back ({ "key filter, held note", s }); }
        { vm::Settings s = cueSettings (true); s.mpe = true; s.releaseMs = 300.0f; s.triad = true; cases.push_back ({ "mpe + release + harmony", s }); }
        { vm::Settings s = cueSettings (true); s.mpe = true; s.overlapMs = 200.0f; cases.push_back ({ "mpe + overlap", s }); }
        { vm::Settings s = cueSettings (true); s.triad = true; s.triadChannel = 1; s.releaseMs = 200.0f; cases.push_back ({ "harmony on the main channel", s }); }
        for (const Case& c : cases)
        {
            const CueRun r = runCue (sig, c.s, window);
            int stuck = 0;
            const int problems = cueProtocolProblems (r.r.events, &stuck);
            check (problems == 0 && stuck == 0, "%s: %d note protocol problems, %d stuck", c.name, problems, stuck);
            check (r.strokes == 3, "%s: three cue strokes (%u)", c.name, r.strokes);
        }
    }

    // --- The audio harmonizer: one new attack per re-strike, and no jump in its output.
    {
        Synth synth (fs, 99);
        const Signal sig = synth.render ({ rest (0.1), tone (64, 0.6, -20.0, 0.02), tone (64, 0.02, -26.0, 0.0),
                                           tone (64, 0.6, -20.0, 0.0), rest (0.2) }, Timbre());
        vm::Settings s = cueSettings (true);
        s.triad = true;
        s.audioHarmony = true;
        s.dryKill = true;
        const double dip = 0.7;
        const CueRun with = runCue (sig, s, cueWindows ({ { dip - 0.1, dip + 0.12 } }), true);
        const CueRun without = runCue (sig, s, cueNever(), true);
        check (with.r.notes.size() >= 2 && with.strokes == 1, "harmonizer case: the re-strike happened (%s)", describeNotes (with.r).c_str());
        int steps = 0, restrikeBlock = -1;
        bool byOne = true;
        for (size_t i = 1; i < with.attacks.size(); ++i)
            if (with.attacks[i] != with.attacks[i - 1])
            {
                ++steps;
                byOne = byOne && with.attacks[i] == with.attacks[i - 1] + 1;
                if ((double) i * 64.0 / fs > dip - 0.05)
                    restrikeBlock = (int) i;
            }
        check (steps == 2 && byOne && restrikeBlock >= 0, "Frame::attack: +1 at the note and +1 at the re-strike (%d steps)", steps);
        int stepsWithout = 0;
        for (size_t i = 1; i < without.attacks.size(); ++i)
            stepsWithout += without.attacks[i] != without.attacks[i - 1] ? 1 : 0;
        check (stepsWithout == 1, "without the cue: one attack (%d)", stepsWithout);

        const long long r0 = (long long) std::max (0, restrikeBlock) * 64;
        auto maxStep = [] (const std::vector<float>& y, long long a, long long b)
        {
            double m = 0.0;
            for (long long i = std::max (1LL, a); i < std::min ((long long) y.size(), b); ++i)
                m = std::max (m, (double) std::abs (y[(size_t) i] - y[(size_t) i - 1]));
            return m;
        };
        const double before = maxStep (with.left, (long long) ((dip - 0.2) * fs), (long long) (dip * fs));
        const double around = maxStep (with.left, r0 - (long long) (0.02 * fs), r0 + (long long) (0.05 * fs));
        check (before > 0.0 && around <= 1.5 * before, "harmonizer: largest step around the re-strike %.4f, before %.4f", around, before);
        bool sameUntil = true;
        for (long long i = 0; i < r0 - 64 && sameUntil; ++i)
            sameUntil = cueSameBits (with.left[(size_t) i], without.left[(size_t) i]);
        check (sameUntil, "harmonizer: the same output up to the re-strike");
        info ("audio harmonizer at the re-strike: +1 attack, largest sample step %.4f vs %.4f before", around, before);
    }

    // --- the clock of the cue: when a chunk was heard (AudioHost, per 256-sample chunk)
    {
        const double at = hostparts::heardSec (100.0, 0.004, 512, 0, 256, 48000.0);
        const double at2 = hostparts::heardSec (100.0, 0.004, 512, 256, 256, 48000.0);
        check (std::abs (at - (100.0 - 0.004 - 256.0 / 48000.0)) < 1e-9 && std::abs (at2 - (100.0 - 0.004)) < 1e-9,
               "heardSec: first chunk %.6f, second %.6f", at, at2);
        check (std::abs (hostparts::heardSec (5.0, -1.0, 64, 0, 64, 0.0) - 5.0) < 1e-9, "heardSec: no negative latency, no rate 0");
    }
}

//==============================================================================
void bowCue()
{
    vm::NoteTracker::Input in;
    check (! in.bowCue, "no cue unless the camera announces one");
    vm::Settings s;
    check (! s.bowAssist, "the assist is off unless the app sets it");

    bowCueTrackerRules();
    bowCueTrackerRandom();
    bowCueEngine();
}

//==============================================================================
// The calibration's live telemetry, the chord meter and the host's meters.
inline void engineTelemetry()
{
    const double fs = 48000.0;
    Synth synth (fs, 123);
    Segment vib = tone (69, 0.5, -18.0, 0.0);
    vib.vibratoDepth = 0.3;
    const Signal sig = synth.render ({ rest (0.1), tone (62, 0.3, -20.0, 0.02), rest (0.1), vib, slide (69, 74, 0.3),
                                       tone (61, 0.3, -20.0, 0.02), rest (0.2) }, Timbre());

    auto sameRow = [] (const vm::Engine::TraceRow& a, const vm::Engine::TraceRow& b)
    {
        return std::memcmp (&a.timeSec, &b.timeSec, sizeof (double)) == 0 && a.voiced == b.voiced && cueSameBits (a.pitch, b.pitch)
            && cueSameBits (a.clarity, b.clarity) && cueSameBits (a.levelDb, b.levelDb) && a.active == b.active && a.note == b.note
            && a.hop == b.hop && cueSameBits (a.hintClarity, b.hintClarity) && a.octaveDoubt == b.octaveDoubt
            && a.stageNote == b.stageNote && cueSameBits (a.outputPitch, b.outputPitch);
    };

    vm::Settings s = baseSettings();
    s.keyFilter = true;                  // C major: the C sharp at the end is not sent
    const long long total = (long long) sig.samples.size();

    // --- ring rows = trace rows, every field
    std::vector<vm::Engine::TraceRow> trace;
    vm::SpscRing<vm::Engine::TraceRow> ring (1u << 12);
    long long hopsSeen = 0;
    RunResult midi;
    midi.sampleRate = fs;
    {
        vm::Engine a, b;
        a.prepare (fs);
        b.prepare (fs);
        a.setTrace (&trace);
        b.setTelemetry (&ring);
        vm::MidiEventList out;
        out.reserve (4096);
        for (long long pos = 0; pos < total; pos += 64)
        {
            const int n = (int) std::min<long long> (64, total - pos);
            out.clear();
            a.process (sig.samples.data() + pos, n, s, out);
            out.clear();
            gHzCountAllocs = true;
            b.process (sig.samples.data() + pos, n, s, out);
            gHzCountAllocs = false;
            for (const vm::MidiEvent& e : out)
                midi.events.push_back ({ pos + e.sampleOffset, e });
        }
        hopsSeen = b.hops();
        check (b.telemetryDrops() == 0, "a big ring loses nothing (%u)", b.telemetryDrops());
        check (a.hops() == b.hops() && b.hops() == total / b.hopSize(), "hops() %lld, expected %lld", b.hops(), total / b.hopSize());
    }
    const long long allocs = gHzAllocs.exchange (0);
    check (allocs == 0, "%lld allocations in Engine::process with the telemetry ring", allocs);
    decode (midi);

    std::vector<vm::Engine::TraceRow> rows (ring.available());
    rows.resize (ring.pop (rows.data(), rows.size()));
    check (rows.size() == trace.size() && (long long) rows.size() == hopsSeen, "%d ring rows, %d trace rows, %lld hops",
           (int) rows.size(), (int) trace.size(), hopsSeen);
    int differ = 0;
    for (size_t i = 0; i < std::min (rows.size(), trace.size()); ++i)
        differ += sameRow (rows[i], trace[i]) ? 0 : 1;
    check (differ == 0, "%d ring rows differ from the trace rows", differ);

    // --- the 2.1 fields
    {
        int badHop = 0, badTime = 0, voicedHint = 0, active = 0, stageWrong = 0, blocked = 0, outPitch = 0;
        for (size_t i = 0; i < trace.size(); ++i)
        {
            const vm::Engine::TraceRow& r = trace[i];
            badHop += r.hop == (long long) i + 1 ? 0 : 1;
            badTime += std::abs (r.timeSec - (double) r.hop * 64.0 / fs) < 1e-12 ? 0 : 1;
            if (r.active)
            {
                ++active;
                voicedHint += r.hintClarity > 0.5f ? 1 : 0;
                outPitch += std::abs (r.outputPitch - r.pitch) < 1.0f || r.stageNote < 0 ? 1 : 0;
            }
            // stageNote: what the stage sends, not the tracker's note
            const long long sample = r.hop * 64;
            int sounding = -1;
            for (const Note& n : midi.notes)
                if (n.channel == 0 && n.on * fs <= (double) sample && (n.off < 0.0 || (double) sample < n.off * fs))
                    sounding = n.note;
            stageWrong += r.stageNote == sounding ? 0 : 1;
            blocked += r.note == 61 && r.stageNote < 0 ? 1 : 0;
        }
        check (badHop == 0 && badTime == 0, "TraceRow::hop counts the hops since prepare (%d wrong), timeSec = hop x hop size (%d wrong)",
               badHop, badTime);
        check (active > 0 && voicedHint > active / 2, "hintClarity is filled while a note sounds (%d of %d)", voicedHint, active);
        check (outPitch > active * 9 / 10, "outputPitch follows the played pitch (%d of %d)", outPitch, active);
        check (stageWrong <= 2, "stageNote is the note the stage sends (%d rows differ)", stageWrong);
        check (blocked > 50, "stageNote -1 while the key filter keeps the tracker's C sharp back (%d rows)", blocked);
    }

    // --- a ring of 64 rows that nobody empties: it is full, the rest is counted, nothing breaks
    {
        vm::SpscRing<vm::Engine::TraceRow> small (64);
        vm::Engine e;
        e.prepare (fs);
        e.setTelemetry (&small);
        vm::MidiEventList out;
        out.reserve (4096);
        long long pos = 0;
        for (; pos < total / 2; pos += 64)
        {
            out.clear();
            e.process (sig.samples.data() + pos, (int) std::min<long long> (64, total - pos), s, out);
        }
        const unsigned dropsAtHalf = e.telemetryDrops();
        check (small.available() == 64 && (long long) dropsAtHalf == e.hops() - 64, "full ring: %d rows kept, %u dropped of %lld",
               (int) small.available(), dropsAtHalf, e.hops());
        vm::Engine::TraceRow first[64];
        small.pop (first, 64);
        bool firstRows = true;
        for (int i = 0; i < 64; ++i)
            firstRows = firstRows && sameRow (first[i], trace[(size_t) i]);
        check (firstRows, "the ring keeps the first 64 rows");
        // detached: nothing more is pushed or dropped
        e.setTelemetry (nullptr);
        for (; pos < total; pos += 64)
        {
            out.clear();
            e.process (sig.samples.data() + pos, (int) std::min<long long> (64, total - pos), s, out);
        }
        check (small.available() == 0 && e.telemetryDrops() == dropsAtHalf, "without a ring nothing is pushed or counted");
    }

    // --- a consumer on another thread, as the calibration's capture thread: order intact, nothing lost twice
    {
        vm::SpscRing<vm::Engine::TraceRow> r (256);
        std::atomic<bool> done { false };
        long long received = 0, last = 0, outOfOrder = 0;
        std::thread consumer ([&]
        {
            vm::Engine::TraceRow buf[32];
            for (;;)
            {
                const bool finished = done.load();
                for (size_t n = r.pop (buf, 32); n > 0; n = r.pop (buf, 32))
                    for (size_t i = 0; i < n; ++i)
                    {
                        outOfOrder += buf[i].hop > last ? 0 : 1;
                        last = buf[i].hop;
                        ++received;
                    }
                if (finished)
                    break;
                std::this_thread::yield();
            }
        });
        vm::Engine e;
        e.prepare (fs);
        e.setTelemetry (&r);
        vm::MidiEventList out;
        out.reserve (4096);
        for (int repeat = 0; repeat < 3; ++repeat)
            for (long long pos = 0; pos < total; pos += 64)
            {
                out.clear();
                e.process (sig.samples.data() + pos, (int) std::min<long long> (64, total - pos), s, out);
            }
        done = true;
        consumer.join();
        check (outOfOrder == 0, "two threads: %lld rows out of order", outOfOrder);
        check (received + (long long) e.telemetryDrops() == e.hops(), "two threads: %lld received + %u dropped = %lld hops",
               received, e.telemetryDrops(), e.hops());
    }

    // --- master switch off: hops go on, rows only while it detects (like the trace)
    {
        vm::SpscRing<vm::Engine::TraceRow> r (1u << 12);
        vm::Engine e;
        e.prepare (fs);
        e.setTelemetry (&r);
        vm::Settings off = baseSettings();
        off.enabled = false;
        vm::MidiEventList out;
        out.reserve (4096);
        for (long long pos = 0; pos < total; pos += 64)
        {
            out.clear();
            e.process (sig.samples.data() + pos, (int) std::min<long long> (64, total - pos), off, out);
        }
        check (e.hops() == total / e.hopSize() && r.available() == 0, "switched off: %lld hops, %d rows", e.hops(), (int) r.available());
    }

    // --- the chord meter: the chord tracker's context, every block, also with the detection off
    {
        vm::Engine e;
        e.prepare (fs);
        vm::Settings cs = baseSettings();
        cs.harmonySource = vm::HarmonySource::ExternalChords;
        cs.keyRoot = 7;                 // G: the start key the context begins with
        vm::MidiEventList out;
        out.reserve (4096);
        int mismatch = 0, blocks = 0, withChord = 0, offBlocks = 0;
        auto noteOn = [] (int n) { vm::MidiEvent m; m.bytes[0] = 0x90; m.bytes[1] = (uint8_t) n; m.bytes[2] = 90; return m; };
        auto noteOff = [] (int n) { vm::MidiEvent m; m.bytes[0] = 0x80; m.bytes[1] = (uint8_t) n; m.bytes[2] = 0; return m; };
        for (long long pos = 0; pos < total; pos += 64)
        {
            const int block = (int) (pos / 64);
            cs.enabled = (block / 300) % 2 == 0;          // on and off every 0.4 s
            if (block % 500 == 100)
            {
                const vm::MidiEvent chordOn[3] = { noteOn (48), noteOn (52), noteOn (55) };   // C E G below the split
                e.chordInput (chordOn, 3);
            }
            if (block % 500 == 400)
            {
                const vm::MidiEvent chordOff[3] = { noteOff (48), noteOff (52), noteOff (55) };
                e.chordInput (chordOff, 3);
            }
            out.clear();
            e.process (sig.samples.data() + pos, (int) std::min<long long> (64, total - pos), cs, out);
            const vm::chord::Context& c = e.chordTracker().context();
            const vm::Engine::Meter& m = e.meter();
            const bool inForce = c.hasChord && c.chord.valid();
            uint32_t keys[4] = {};
            e.chordTracker().heldKeys (keys);
            const bool same = m.chordRoot == (inForce ? c.chord.root : -1) && m.chordBass == (inForce ? c.chord.bass : -1)
                           && m.chordQuality == (inForce ? (int) c.chord.quality : 0) && m.chordScaleRoot == c.scaleRoot
                           && m.chordScaleType == (int) c.scaleType && m.keyTonic == c.keyTonic && m.chordActive == c.active
                           && std::memcmp (m.chordKeys, keys, sizeof (keys)) == 0;
            mismatch += same ? 0 : 1;
            withChord += inForce ? 1 : 0;
            offBlocks += cs.enabled ? 0 : 1;
            ++blocks;
        }
        check (mismatch == 0, "the chord meter differs from the tracker's context in %d of %d blocks", mismatch, blocks);
        info ("chord meter = tracker context in %d blocks (%d with the detection off), %d of them with a chord in force%s", blocks,
              offBlocks, withChord, withChord == 0 ? " (the chord tracker in this build commits no chords yet)" : "");
    }

    // --- bowStrokes counts up and stays while the detection is off (2.0 cleared the meter there)
    {
        std::vector<Segment> segs = { rest (0.1) };
        std::vector<std::pair<double, double>> windows;
        double t = 0.1;
        for (int i = 0; i < 3; ++i)
        {
            segs.push_back (tone (62, 0.4, -20.0, i == 0 ? 0.02 : 0.0));
            t += 0.4;
            segs.push_back (tone (62, 0.02, -26.0, 0.0));
            windows.push_back ({ t - 0.1, t + 0.12 });
            t += 0.02;
        }
        segs.push_back (tone (62, 0.4, -20.0, 0.0));
        segs.push_back (rest (0.5));
        Synth synth2 (fs, 131);
        const Signal sig2 = synth2.render (segs, Timbre());
        vm::Engine e;
        e.prepare (fs);
        vm::Settings bs = cueSettings (true);
        vm::MidiEventList out;
        out.reserve (4096);
        const auto cue = cueWindows (windows);
        const long long n2 = (long long) sig2.samples.size();
        unsigned beforeOff = 0, whileOff = 0;
        bool seenOff = false;
        for (long long pos = 0; pos < n2; pos += 64)
        {
            bs.enabled = (double) pos / fs < t + 0.3;
            if (! bs.enabled && ! seenOff)
            {
                beforeOff = e.meter().bowStrokes;
                seenOff = true;
            }
            e.setBowCue (cue ((double) pos / fs));
            out.clear();
            e.process (sig2.samples.data() + pos, (int) std::min<long long> (64, n2 - pos), bs, out);
            if (! bs.enabled)
                whileOff = e.meter().bowStrokes;
        }
        check (beforeOff == 3 && whileOff == 3, "bowStrokes: %u before the switch went off, %u while off (3)", beforeOff, whileOff);
    }

    // --- AudioHost's meters: the chord word, the min/max band, the chord queue's entries
    {
        int bad = 0;
        for (int root = -1; root < 12; ++root)
            for (int q = 0; q < vm::chord::kQualityCount; ++q)
                for (int st = 0; st < vm::chord::kScaleTypeCount; st += 4)
                    for (int k = 0; k < 12; k += 5)
                    {
                        hostparts::ChordFields f;
                        f.root = root;
                        f.quality = q;
                        f.bass = (root + 4 + k) % 13 - 1;
                        f.scaleType = st;
                        f.scaleRoot = (root + 12 + k) % 12;
                        f.keyTonic = (k * 7) % 12;
                        f.active = (q + k) % 2 == 0;
                        const hostparts::ChordFields g = hostparts::unpackChord (hostparts::packChord (f));
                        bad += g.root == f.root && g.quality == f.quality && g.bass == f.bass && g.scaleType == f.scaleType
                                && g.scaleRoot == f.scaleRoot && g.keyTonic == f.keyTonic && g.active == f.active ? 0 : 1;
                    }
        check (bad == 0, "chord word: %d round trips wrong", bad);
        const hostparts::ChordFields none = hostparts::unpackChord (hostparts::packChord (hostparts::ChordFields()));
        check (none.root == -1 && none.bass == -1 && ! none.active, "chord word: no chord stays no chord");
        hostparts::ChordFields wild;
        wild.root = 40;
        wild.bass = -7;
        wild.scaleRoot = 99;
        const hostparts::ChordFields w = hostparts::unpackChord (hostparts::packChord (wild));
        check (w.root == 11 && w.bass == -1 && w.scaleRoot == 11, "chord word: values out of range are clamped");

        hostparts::LevelRange range;
        float lo = 0.0f, hi = 0.0f;
        range.take (-33.0f, lo, hi);
        check (cueSameBits (lo, -33.0f) && cueSameBits (hi, -33.0f), "level band: nothing noted -> both the current level");
        for (float l : { -20.0f, -26.5f, -18.0f, std::numeric_limits<float>::quiet_NaN(), -22.0f })
            range.note (l);
        range.take (-22.0f, lo, hi);
        check (cueSameBits (lo, -26.5f) && cueSameBits (hi, -18.0f), "level band: %.1f .. %.1f (expected -26.5 .. -18, NaN ignored)",
               (double) lo, (double) hi);
        range.take (-40.0f, lo, hi);
        check (cueSameBits (lo, -40.0f) && cueSameBits (hi, -40.0f), "level band: a take starts a new interval");

        // The audio thread notes 0.0625 dB steps upwards while the window takes: the intervals
        // follow each other without a gap, so no level was lost and none counted twice.
        constexpr int kSteps = 30000;
        std::atomic<bool> finished { false };
        std::thread audio ([&]
        {
            for (int k = 0; k < kSteps; ++k)
                range.note (-999.0f + 0.0625f * (float) k);
            finished = true;
        });
        std::vector<std::pair<float, float>> spans;
        for (bool last = false; ! last;)
        {
            last = finished.load();
            range.take (5000.0f, lo, hi);
            if (! cueSameBits (lo, 5000.0f))
                spans.push_back ({ lo, hi });
        }
        audio.join();
        int gaps = 0;
        for (size_t i = 1; i < spans.size(); ++i)
            gaps += cueSameBits (spans[i].first, spans[i - 1].second + 0.0625f) ? 0 : 1;
        const bool ends = ! spans.empty() && cueSameBits (spans.front().first, -999.0f)
                       && cueSameBits (spans.back().second, -999.0f + 0.0625f * (float) (kSteps - 1));
        check (gaps == 0 && ends, "level band, two threads: %d intervals, %d gaps, ends %s", (int) spans.size(), gaps, ends ? "ok" : "wrong");

        vm::MidiEvent e;
        const uint8_t noteOn[3] = { 0x91, 60, 100 }, keysUp[1] = { 0xFF }, data[2] = { 60, 100 };
        check (hostparts::chordEvent (noteOn, 3, e) && e.size == 3 && e.bytes[0] == 0x91 && e.bytes[2] == 100 && e.sampleOffset == 0,
               "chord queue: a note-on goes in as it is");
        check (hostparts::chordEvent (keysUp, 1, e) && e.size == 1 && e.bytes[0] == 0xFF, "chord queue: 0xFF alone (every key up)");
        check (! hostparts::chordEvent (data, 2, e) && ! hostparts::chordEvent (noteOn, 0, e) && ! hostparts::chordEvent (noteOn, 4, e)
               && ! hostparts::chordEvent (nullptr, 3, e), "chord queue: no status byte, no length, too long, nothing: refused");
    }
}
