// ViolinMIDI - tests for the MIDI output switches of 2.2 (Settings::midiMain
// "MIDI-Hauptstimme", midiHarmony "MIDI-Harmonien"; Engine::filterMidiOutputs):
// a switched-off output sends nothing, its sounding notes end at once, it
// resumes with the bend it missed, and the audio harmonizer does not care.
//
// Included by test_main.cpp inside its anonymous namespace.
#pragma once

#include <functional>

struct Mo22Run
{
    std::vector<TimedEvent> events;
    double audioRms = 0.0;      ///< of the sound output
    int stuck = 0;              ///< notes still sounding after shutdown, any channel
};

/** Runs the engine with sound output; `settingsAt` gives the settings per block (by time). */
inline Mo22Run mo22Run (const Signal& sig, const std::function<vm::Settings (double)>& settingsAt)
{
    const int block = 64;
    vm::Engine engine;
    engine.prepare (sig.sampleRate);
    std::vector<float> left (sig.samples.size()), right (sig.samples.size());
    vm::MidiEventList out;
    out.reserve ((size_t) engine.maxEventsFor (block));
    const size_t capacity = out.capacity();
    Mo22Run r;
    bool grew = false;
    for (size_t pos = 0; pos < sig.samples.size(); pos += block)
    {
        const int n = (int) std::min<size_t> (block, sig.samples.size() - pos);
        out.clear();
        engine.process (sig.samples.data() + pos, n, settingsAt ((double) pos / sig.sampleRate), out,
                        left.data() + pos, right.data() + pos);
        grew = grew || out.capacity() != capacity;
        for (const vm::MidiEvent& e : out)
            r.events.push_back ({ (long long) pos + e.sampleOffset, e });
    }
    out.clear();
    engine.shutdown (out);
    for (const vm::MidiEvent& e : out)
        r.events.push_back ({ (long long) sig.samples.size(), e });
    check (! grew, "midi outputs: the output list grew beyond maxEventsFor()");

    double sum = 0.0;
    for (size_t i = 0; i < left.size(); ++i)
        sum += (double) left[i] * left[i] + (double) right[i] * right[i];
    r.audioRms = std::sqrt (sum / (double) std::max<size_t> (1, left.size() * 2));

    bool on[16][128] = {};
    for (const TimedEvent& te : r.events)
    {
        const int status = te.event.bytes[0] & 0xF0, ch = te.event.bytes[0] & 0x0F;
        if (status == 0x90 && te.event.bytes[2] > 0)
            on[ch][te.event.bytes[1]] = true;
        else if (status == 0x80 || status == 0x90)
            on[ch][te.event.bytes[1]] = false;
        else if (status == 0xB0 && te.event.bytes[1] == 123)
            for (bool& b : on[ch])
                b = false;
    }
    for (auto& ch : on)
        for (bool b : ch)
            r.stuck += b ? 1 : 0;
    return r;
}

/** Note-ons on `channel` (1..16) in [t0, t1) seconds. */
inline int mo22NoteOns (const Mo22Run& r, int channel, double t0 = 0.0, double t1 = 1.0e9, double fs = 48000.0)
{
    int n = 0;
    for (const TimedEvent& te : r.events)
        if ((te.event.bytes[0] & 0xF0) == 0x90 && te.event.bytes[2] > 0 && (te.event.bytes[0] & 0x0F) == channel - 1
            && te.sample >= (long long) (t0 * fs) && te.sample < (long long) (t1 * fs))
            ++n;
    return n;
}

/** Any event on `channel` (1..16) in [t0, t1) seconds, except all-notes-off. */
inline int mo22Events (const Mo22Run& r, int channel, double t0 = 0.0, double t1 = 1.0e9, double fs = 48000.0)
{
    int n = 0;
    for (const TimedEvent& te : r.events)
        if ((te.event.bytes[0] & 0x0F) == channel - 1 && te.sample >= (long long) (t0 * fs) && te.sample < (long long) (t1 * fs)
            && ! ((te.event.bytes[0] & 0xF0) == 0xB0 && te.event.bytes[1] == 123))
            ++n;
    return n;
}

/** Notes sounding on `channel` (1..16) at `t` seconds. */
inline int mo22Sounding (const Mo22Run& r, int channel, double t, double fs = 48000.0)
{
    bool on[128] = {};
    for (const TimedEvent& te : r.events)
    {
        if (te.sample > (long long) (t * fs))
            break;
        if ((te.event.bytes[0] & 0x0F) != channel - 1)
            continue;
        const int status = te.event.bytes[0] & 0xF0;
        if (status == 0x90 && te.event.bytes[2] > 0)
            on[te.event.bytes[1]] = true;
        else if (status == 0x80 || status == 0x90)
            on[te.event.bytes[1]] = false;
    }
    int n = 0;
    for (bool b : on)
        n += b ? 1 : 0;
    return n;
}

/** The last bend on `channel` (1..16) up to `t` seconds, 8192 if none. */
inline int mo22Bend (const Mo22Run& r, int channel, double t, double fs = 48000.0)
{
    int bend = 8192;
    for (const TimedEvent& te : r.events)
        if (te.sample <= (long long) (t * fs) && te.event.bytes[0] == (uint8_t) (0xE0 | (channel - 1)))
            bend = te.event.bytes[1] | (te.event.bytes[2] << 7);
    return bend;
}

inline void midiOutputs22()
{
    // Stored with the preset; older files have no keys: both on, as before.
    {
        vm::Settings old;
        check (sf::fromText ("triad=true\n", old) && old.midiMain && old.midiHarmony, "midi outputs: an old file switches them off");
        vm::Settings e;
        e.midiMain = false;
        vm::Settings back;
        check (sf::fromText (sf::toText (e), back) && ! back.midiMain && back.midiHarmony, "midi outputs: midiMain does not read back");
        e.midiMain = true;
        e.midiHarmony = false;
        check (sf::fromText (sf::toText (e), back) && back.midiMain && ! back.midiHarmony, "midi outputs: midiHarmony does not read back");
    }

    const double fs = 48000.0;
    Synth synth (fs, 22);
    // D4, a slide up by 1.4 semitones that stays there (bent), then G4
    Segment slide = tone (62.0, 0.4, -20.0, 0.0);
    slide.pitchEnd = 63.4;
    const Signal sig = synth.render ({ rest (0.2), tone (62.0, 0.8), slide, tone (63.4, 0.6, -20.0, 0.0), rest (0.2),
                                       tone (67.0, 0.8), rest (0.3) }, Timbre());

    vm::Settings es = baseSettings();
    es.midiChannel = 15;
    es.triad = true;
    es.triadChannel = 16;
    es.audioHarmony = true;

    const auto fixed = [] (vm::Settings s) { return [s] (double) { return s; }; };

    // Both on (the default): main voice and harmony as always.
    const Mo22Run both = mo22Run (sig, fixed (es));
    check (mo22NoteOns (both, 15) >= 2 && mo22NoteOns (both, 16) >= 4, "midi outputs: both on: %d main, %d harmony note-ons",
           mo22NoteOns (both, 15), mo22NoteOns (both, 16));
    check (both.stuck == 0, "midi outputs: both on: %d stuck notes", both.stuck);
    check (both.audioRms > 1.0e-4, "midi outputs: both on: the audio harmonizer is silent");

    // Main voice off: nothing on channel 15, the harmony as with both on.
    {
        vm::Settings s = es;
        s.midiMain = false;
        const Mo22Run r = mo22Run (sig, fixed (s));
        check (mo22Events (r, 15) == 0, "midi outputs: main off: %d events on the main channel", mo22Events (r, 15));
        check (mo22NoteOns (r, 16) == mo22NoteOns (both, 16), "midi outputs: main off: %d harmony note-ons, %d with both on",
               mo22NoteOns (r, 16), mo22NoteOns (both, 16));
        check (r.stuck == 0, "midi outputs: main off: %d stuck notes", r.stuck);
        check (std::abs (r.audioRms - both.audioRms) < 1.0e-6, "midi outputs: main off changed the audio harmonizer");
    }
    // Harmony off: nothing on channel 16, the main voice as with both on.
    {
        vm::Settings s = es;
        s.midiHarmony = false;
        const Mo22Run r = mo22Run (sig, fixed (s));
        check (mo22Events (r, 16) == 0, "midi outputs: harmony off: %d events on the harmony channel", mo22Events (r, 16));
        check (mo22NoteOns (r, 15) == mo22NoteOns (both, 15), "midi outputs: harmony off: %d main note-ons, %d with both on",
               mo22NoteOns (r, 15), mo22NoteOns (both, 15));
        check (r.stuck == 0, "midi outputs: harmony off: %d stuck notes", r.stuck);
    }
    // Both off (decision 9: only the audio harmonizer): no MIDI note at all, the sound unchanged.
    {
        vm::Settings s = es;
        s.midiMain = s.midiHarmony = false;
        const Mo22Run r = mo22Run (sig, fixed (s));
        check (mo22NoteOns (r, 15) + mo22NoteOns (r, 16) == 0 && mo22Events (r, 15) + mo22Events (r, 16) == 0,
               "midi outputs: both off: %d events", mo22Events (r, 15) + mo22Events (r, 16));
        check (std::abs (r.audioRms - both.audioRms) < 1.0e-6 && r.audioRms > 1.0e-4,
               "midi outputs: both off: the audio harmonizer changed (%.6f, %.6f with MIDI)", r.audioRms, both.audioRms);
    }

    // Switched off in the middle of a note: its notes end at once, nothing stuck; back on: the bend it
    // missed comes first, its notes return with the next note.
    {
        const double off = 0.6, on = 1.7;   // inside the first note; on the bent end of the slide
        check (mo22Sounding (both, 15, off) == 1 && mo22Sounding (both, 16, off) >= 2, "midi outputs: the test note does not sound at %.1f s", off);
        for (int which = 0; which < 2; ++which)
        {
            const int channel = which == 0 ? 15 : 16;
            const Mo22Run r = mo22Run (sig, [es, which, off, on] (double t)
            {
                vm::Settings s = es;
                (which == 0 ? s.midiMain : s.midiHarmony) = ! (t >= off && t < on);
                return s;
            });
            const double block = 64.0 / fs;
            check (mo22Sounding (r, channel, off + block) == 0, "midi outputs: channel %d switched off: %d notes still sound",
                   channel, mo22Sounding (r, channel, off + block));
            check (mo22Events (r, channel, off + block, on) == 0, "midi outputs: channel %d sends while switched off", channel);
            check (mo22Sounding (r, which == 0 ? 16 : 15, off + block) == mo22Sounding (both, which == 0 ? 16 : 15, off + block),
                   "midi outputs: switching channel %d off touched the other output", channel);
            check (mo22NoteOns (r, channel, on) == mo22NoteOns (both, channel, on),
                   "midi outputs: channel %d: %d note-ons after switching on, %d with both on", channel,
                   mo22NoteOns (r, channel, on), mo22NoteOns (both, channel, on));
            if (which == 0)
                check (mo22Sounding (r, 15, on + block) == 0, "midi outputs: the main voice resumed in the middle of a note");
            check (r.stuck == 0, "midi outputs: channel %d switched: %d stuck notes", channel, r.stuck);
            if (which == 0)
            {
                // the first thing on the main channel is the bend the engine last sent before
                const long long start = ((long long) (on * fs) + 63) / 64 * 64;
                int first = -1, wanted = 8192;
                for (const TimedEvent& te : r.events)
                    if (te.sample >= start && (te.event.bytes[0] & 0x0F) == 14)
                    {
                        first = (te.event.bytes[0] & 0xF0) == 0xE0 ? (te.event.bytes[1] | (te.event.bytes[2] << 7)) : -2;
                        break;
                    }
                for (const TimedEvent& te : both.events)
                    if (te.sample < start && te.event.bytes[0] == 0xEE)
                        wanted = te.event.bytes[1] | (te.event.bytes[2] << 7);
                check (first == wanted && std::abs (wanted - 8192) > 2000, "midi outputs: main back on: first bend %d, expected %d", first, wanted);
            }
        }
    }

    // The harmony on the main channel: the switches split it by note.
    {
        vm::Settings s = es;
        s.triadChannel = 15;
        const Mo22Run all = mo22Run (sig, fixed (s));
        s.midiMain = false;
        const Mo22Run harmonyOnly = mo22Run (sig, fixed (s));
        s.midiMain = true;
        s.midiHarmony = false;
        const Mo22Run mainOnly = mo22Run (sig, fixed (s));
        const int a = mo22NoteOns (all, 15), h = mo22NoteOns (harmonyOnly, 15), m = mo22NoteOns (mainOnly, 15);
        check (h > 0 && m > 0 && h + m == a, "midi outputs: shared channel: %d harmony + %d main note-ons, %d with both", h, m, a);
        check (mo22Sounding (harmonyOnly, 15, 0.6) == mo22Sounding (all, 15, 0.6) - 1 && mo22Sounding (mainOnly, 15, 0.6) == 1,
               "midi outputs: shared channel: wrong notes at 0.6 s");
        check (harmonyOnly.stuck == 0 && mainOnly.stuck == 0, "midi outputs: shared channel: stuck notes");
    }

    // MPE: the main voice uses the member channels, the harmony keeps its own.
    {
        vm::Settings s = es;
        s.mpe = true;
        s.midiMain = false;
        const Mo22Run r = mo22Run (sig, fixed (s));
        int mainEvents = 0;
        for (int ch = 1; ch <= 15; ++ch)
            mainEvents += mo22NoteOns (r, ch);
        check (mainEvents == 0 && mo22NoteOns (r, 16) > 0, "midi outputs: mpe, main off: %d main note-ons, %d harmony",
               mainEvents, mo22NoteOns (r, 16));
        check (r.stuck == 0, "midi outputs: mpe: %d stuck notes", r.stuck);
    }
}
