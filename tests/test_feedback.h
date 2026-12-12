// ViolinMIDI - tests for the MIDI status feedback of 2.2 (core/StatusFeedback):
// the MIDI value of a state, the messages, the diff that sends only what changed,
// the full dump on a preset load, the program change and the echo guard.
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// StatusFeedback.h is included at its top.
#pragma once

namespace fb = vm::feedback;

/** What params::applyMidi makes of a controller value (app/Params.cpp, kept in step by hand). */
inline int fbChoiceFromController (int value, int count)    { return std::min (count - 1, value * count / 128); }
inline double fbRangeFromController (int value, double low, double high) { return low + (high - low) * value / 127.0; }

inline fb::Slot fbSlot (fb::Type type, int channel, int number, int value)
{
    fb::Slot s;
    s.type = type;
    s.channel = channel;
    s.number = number;
    s.value = value;
    return s;
}

inline bool fbHas (const std::vector<fb::Message>& out, uint8_t status, uint8_t number, uint8_t value)
{
    for (const auto& m : out)
        if (m.size == 3 && m.data[0] == status && m.data[1] == number && m.data[2] == value)
            return true;
    return false;
}

inline int fbPrograms (const std::vector<fb::Message>& out, int* program = nullptr)
{
    int n = 0;
    for (const auto& m : out)
        if (m.size == 2 && (m.data[0] & 0xf0) == 0xc0)
        {
            ++n;
            if (program != nullptr)
                *program = m.data[1];
        }
    return n;
}

//==============================================================================
inline void feedbackValues()
{
    // toggles: 0 / 127, and the input reads them back (on from 64)
    check (fb::midiValue (fb::Kind::Toggle, 0.0, 0.0, 1.0) == 0, "toggle off is 0");
    check (fb::midiValue (fb::Kind::Toggle, 1.0, 0.0, 1.0) == 127, "toggle on is 127");

    // choices: first 0, last 127, and every option maps back to itself
    for (int count = 1; count <= 128; ++count)
    {
        for (int index = 0; index < count; ++index)
        {
            const int v = fb::midiValue (fb::Kind::Choice, index, 0.0, count - 1);
            check (v >= 0 && v <= 127, "choice %d/%d: value %d out of range", index, count, v);
            check (fbChoiceFromController (v, count) == index, "choice %d of %d: sent %d reads back as %d",
                   index, count, v, fbChoiceFromController (v, count));
        }
        if (count >= 2)
        {
            check (fb::midiValue (fb::Kind::Choice, 0, 0.0, count - 1) == 0, "choice of %d: first option is 0", count);
            check (fb::midiValue (fb::Kind::Choice, count - 1, 0.0, count - 1) == 127, "choice of %d: last option is 127", count);
        }
    }
    // a choice with an offset (low > 0) and a value out of range
    check (fb::midiValue (fb::Kind::Choice, 5.0, 1.0, 16.0) == fb::midiValue (fb::Kind::Choice, 4.0, 0.0, 15.0), "choice: offset");
    check (fb::midiValue (fb::Kind::Choice, 99.0, 0.0, 3.0) == 127, "choice: above the last option");

    // ranges: the ends, the middle, and every controller value maps back to itself
    check (fb::midiValue (fb::Kind::Range, -60.0, -60.0, 6.0) == 0, "range: low is 0");
    check (fb::midiValue (fb::Kind::Range, 6.0, -60.0, 6.0) == 127, "range: high is 127");
    check (fb::midiValue (fb::Kind::Range, -100.0, -60.0, 6.0) == 0, "range: below low is 0");
    check (fb::midiValue (fb::Kind::Range, 1.0e9, -60.0, 6.0) == 127, "range: above high is 127");
    check (fb::midiValue (fb::Kind::Range, 0.5, 0.0, 1.0) == 64, "range: the middle is 64");
    check (fb::midiValue (fb::Kind::Range, 3.0, 3.0, 3.0) == 0, "range: empty range");
    check (fb::midiValue (fb::Kind::Range, std::nan (""), 0.0, 1.0) == 0, "range: NaN");
    for (int v = 0; v <= 127; ++v)
    {
        const double value = fbRangeFromController (v, -24.0, 12.0);
        check (fb::midiValue (fb::Kind::Range, value, -24.0, 12.0) == v, "range: controller %d reads back as %d",
               v, fb::midiValue (fb::Kind::Range, value, -24.0, 12.0));
    }
}

inline void feedbackMessages()
{
    const auto cc = fb::messageFor (fbSlot (fb::Type::Controller, 3, 20, 127));
    check (cc.size == 3 && cc.data[0] == 0xb2 && cc.data[1] == 20 && cc.data[2] == 127, "controller on channel 3");

    const auto on = fb::messageFor (fbSlot (fb::Type::Note, 1, 60, 127));
    check (on.size == 3 && on.data[0] == 0x90 && on.data[1] == 60 && on.data[2] == 127, "note-bound toggle on: note-on 127");

    const auto off = fb::messageFor (fbSlot (fb::Type::Note, 16, 60, 0));
    check (off.size == 3 && off.data[0] == 0x8f && off.data[1] == 60 && off.data[2] == 0, "note-bound toggle off: note-off on channel 16");

    const auto clamped = fb::messageFor (fbSlot (fb::Type::Controller, 0, 300, 200));
    check (clamped.data[0] == 0xb0 && clamped.data[1] == 127 && clamped.data[2] == 127, "out-of-range fields are clamped");

    const auto pc = fb::programChange (2, 4);
    check (pc.size == 2 && pc.data[0] == 0xc1 && pc.data[1] == 4, "program change");
    check (pc != cc && pc == fb::programChange (2, 4), "message comparison");
}

inline void feedbackOnlyChanges()
{
    fb::StatusDiff diff;
    std::vector<fb::Message> out;

    std::vector<fb::Slot> slots (6);
    slots[0] = fbSlot (fb::Type::Controller, 1, 20, 127);   // a toggle, on
    slots[1] = fbSlot (fb::Type::Note, 1, 36, 0);           // a note-bound toggle, off
    slots[2] = fbSlot (fb::Type::Controller, 2, 7, 64);     // a range
    slots[3] = fbSlot (fb::Type::Off, 1, 0, 127);           // not bound: never sent
    slots[4] = fbSlot (fb::Type::Controller, 1, 21, -1);    // bound action without a state: never sent
    slots[5] = fbSlot (fb::Type::Controller, 1, 22, 0);

    // the first look sends every bound state (the output was just opened)
    diff.collect (slots, -1, false, 1, out);
    check (out.size() == 4, "first collect: %d messages, expected 4", (int) out.size());
    check (fbHas (out, 0xb0, 20, 127) && fbHas (out, 0x80, 36, 0) && fbHas (out, 0xb1, 7, 64) && fbHas (out, 0xb0, 22, 0),
           "first collect: every bound state");

    // nothing changed: nothing sent
    for (int i = 0; i < 5; ++i)
    {
        diff.collect (slots, -1, false, 1, out);
        check (out.empty(), "unchanged states: %d messages", (int) out.size());
    }

    // one state changes: exactly that one
    slots[1].value = 127;
    diff.collect (slots, -1, false, 1, out);
    check (out.size() == 1 && fbHas (out, 0x90, 36, 127), "note toggle on: one note-on 127");
    diff.collect (slots, -1, false, 1, out);
    check (out.empty(), "sent once only");

    slots[2].value = 65;
    slots[0].value = 0;
    diff.collect (slots, -1, false, 1, out);
    check (out.size() == 2 && fbHas (out, 0xb0, 20, 0) && fbHas (out, 0xb1, 7, 65), "two changes: two messages in slot order");
    check (out.size() == 2 && out[0].data[1] == 20, "slot order");

    // a change and its return within one look: nothing (the diff sees states, not events)
    slots[5].value = 127;
    slots[5].value = 0;
    diff.collect (slots, -1, false, 1, out);
    check (out.empty(), "a change undone before the look is not sent");

    // learned again on another controller: the state goes out there at once
    slots[2].number = 8;
    diff.collect (slots, -1, false, 1, out);
    check (out.size() == 1 && fbHas (out, 0xb1, 8, 65), "new binding: state sent on the new controller");

    // unbound, changed meanwhile, bound again: sent when it is back
    slots[0].type = fb::Type::Off;
    diff.collect (slots, -1, false, 1, out);
    check (out.empty(), "unbound: nothing");
    slots[0].value = 127;
    diff.collect (slots, -1, false, 1, out);
    check (out.empty(), "unbound and changed: nothing");
    slots[0].type = fb::Type::Controller;
    diff.collect (slots, -1, false, 1, out);
    check (out.size() == 1 && fbHas (out, 0xb0, 20, 127), "bound again: sent");

    // an action that gets a state later (e.g. wired by the app) goes out then
    slots[4].value = 127;
    diff.collect (slots, -1, false, 1, out);
    check (out.size() == 1 && fbHas (out, 0xb0, 21, 127), "a state that appears is sent");
}

inline void feedbackDumpOnPresetLoad()
{
    fb::StatusDiff diff;
    std::vector<fb::Message> out;

    std::vector<fb::Slot> slots (3);
    slots[0] = fbSlot (fb::Type::Controller, 1, 20, 127);
    slots[1] = fbSlot (fb::Type::Note, 1, 36, 127);
    slots[2] = fbSlot (fb::Type::Controller, 1, 22, 30);

    // the app starts with preset 5: the states go out, the program does not (it would switch the host)
    diff.collect (slots, 4, true, 1, out);
    check (out.size() == 3 && fbPrograms (out) == 0, "start: states, no program change (%d messages)", (int) out.size());
    diff.collect (slots, 4, true, 1, out);
    check (out.empty(), "start: then quiet");

    // a preset is loaded with the same states as before: everything again, and its program
    diff.requestDump();
    int program = -1;
    diff.collect (slots, 6, true, 1, out);
    check (out.size() == 4 && fbPrograms (out, &program) == 1 && program == 6, "preset load: all states and program 6");
    check (fbHas (out, 0xb0, 20, 127) && fbHas (out, 0x90, 36, 127) && fbHas (out, 0xb0, 22, 30), "preset load: every state");
    diff.collect (slots, 6, true, 1, out);
    check (out.empty(), "preset load: sent once");

    // the same preset loaded again: the states, but no program change
    diff.requestDump();
    diff.collect (slots, 6, true, 1, out);
    check (out.size() == 3 && fbPrograms (out) == 0, "same preset again: no program change");

    // program change off: never a program change
    diff.collect (slots, 7, false, 1, out);
    check (fbPrograms (out) == 0, "program out off: none");

    // on its channel
    diff.collect (slots, 8, true, 10, out);
    check (out.size() == 1 && out[0].size == 2 && out[0].data[0] == 0xc9 && out[0].data[1] == 8, "program change on channel 10");

    // a program change that came in: the preset change it causes is not sent back, the states are
    diff.programReceived (2);
    diff.requestDump();
    slots[2].value = 90;
    diff.collect (slots, 2, true, 1, out);
    check (out.size() == 3 && fbPrograms (out) == 0, "program received: states only (%d messages)", (int) out.size());

    // ... and a program change that did not load anything does not hold back a later change
    diff.programReceived (40);
    diff.collect (slots, 2, true, 1, out);
    check (out.empty(), "program received, nothing loaded: nothing");
    diff.collect (slots, 40, true, 1, out);
    check (fbPrograms (out, &program) == 1 && program == 40, "a later change to that preset by hand is sent");

    // "Status jetzt senden": states and the program, even unchanged
    diff.requestDump (true);
    diff.collect (slots, 40, true, 1, out);
    check (out.size() == 4 && fbPrograms (out, &program) == 1 && program == 40, "send now: states and program");

    // no preset active: no program change, also not on a dump
    diff.collect (slots, -1, true, 1, out);
    diff.requestDump (true);
    diff.collect (slots, -1, true, 1, out);
    check (fbPrograms (out) == 0 && out.size() == 3, "no preset: no program change");
}

inline void feedbackEchoGuard()
{
    fb::EchoGuard guard;
    const auto cc = fb::messageFor (fbSlot (fb::Type::Controller, 1, 20, 127));
    const auto note = fb::messageFor (fbSlot (fb::Type::Note, 1, 36, 127));
    const auto pc = fb::programChange (1, 5);

    guard.sent (cc, 1000.0);
    guard.sent (note, 1000.0);
    guard.sent (pc, 1000.0);

    check (! guard.isEcho (fb::messageFor (fbSlot (fb::Type::Controller, 1, 20, 0)), 1001.0), "another value is no echo");
    check (! guard.isEcho (fb::messageFor (fbSlot (fb::Type::Controller, 2, 20, 127)), 1001.0), "another channel is no echo");
    check (guard.isEcho (note, 1005.0), "the note coming straight back is an echo");
    check (! guard.isEcho (note, 1006.0), "each sent message excuses one echo only");
    check (guard.isEcho (pc, 1100.0), "program change echo");
    check (! guard.isEcho (cc, 1000.0 + fb::EchoGuard::kWindowMs + 1.0), "after the window it is a command again");

    // 2.3: a button's messages use the short window; an entry too old for it stays for the long one
    {
        fb::EchoGuard g;
        const auto off = fb::messageFor (fbSlot (fb::Type::Controller, 1, 64, 0));
        g.sent (off, 2000.0);
        check (! g.isEcho (off, 2080.0, fb::EchoGuard::kButtonWindowMs), "a button's release 80 ms after our status is the player's");
        check (g.isEcho (off, 2090.0), "the same entry still excuses an echo in the long window");
        g.sent (off, 3000.0);
        check (g.isEcho (off, 3004.0, fb::EchoGuard::kButtonWindowMs), "what comes straight back on a button is an echo");
        g.sent (off, 4000.0);
        check (g.isEcho (off, 4045.0, fb::EchoGuard::kButtonWindowMs), "an echo through a host's buffer (45 ms) is still one");

        // a message that arrived just before we sent (handled after it) leaves the entry alone
        const auto on = fb::messageFor (fbSlot (fb::Type::Note, 1, 60, 127));
        const auto pedal = fb::messageFor (fbSlot (fb::Type::Controller, 1, 11, 90));
        g.sent (on, 5000.0);
        check (! g.isEcho (pedal, 4999.6), "a message from before the send is no echo");
        check (g.isEcho (on, 5005.0), "the echo of what we sent after it is still recognised");

        // a button held down: its release is never the echo of our status from before the press
        // (a controller without echo leaves it in the guard), but still that of one sent while it is held
        g.sent (off, 6000.0);
        check (! g.isEcho (off, 6050.0, fb::EchoGuard::kButtonWindowMs, 6030.0), "a quick tap's release is the player's");
        g.sent (off, 7000.0);
        check (g.isEcho (off, 7004.0, fb::EchoGuard::kButtonWindowMs, 6990.0), "a status sent while it is held still echoes");
        g.sent (off, 8000.0);
        check (g.isEcho (off, 8005.0, fb::EchoGuard::kButtonWindowMs, 8002.0),
               "a loop's echo of a status sent just before the press is still one");
    }

    // a full dump of many states, all coming back
    for (int i = 0; i < 100; ++i)
        guard.sent (fb::messageFor (fbSlot (fb::Type::Controller, 1, i, 127)), 2000.0);
    int echoes = 0;
    for (int i = 0; i < 100; ++i)
        echoes += guard.isEcho (fb::messageFor (fbSlot (fb::Type::Controller, 1, i, 127)), 2010.0) ? 1 : 0;
    check (echoes == 100, "dump: %d of 100 echoes recognised", echoes);

    guard.sent (cc, 3000.0);
    guard.clear();
    check (! guard.isEcho (cc, 3001.0), "cleared");

    // a loop through one port: the diff and the guard together settle at once
    fb::StatusDiff diff;
    std::vector<fb::Message> out;
    std::vector<fb::Slot> slots { fbSlot (fb::Type::Note, 1, 36, 0) };
    diff.collect (slots, -1, false, 1, out);
    bool on = false;                       // the note-bound toggle
    on = ! on;                             // the foot switch
    slots[0].value = on ? 127 : 0;
    diff.collect (slots, -1, false, 1, out);
    for (const auto& m : out)
        guard.sent (m, 4000.0);
    for (const auto& m : out)              // everything comes back at once
        if (! guard.isEcho (m, 4002.0) && m.data[0] == 0x90)
            on = ! on;                     // what the input would do with a note-on
    check (on, "loop: the echo does not flip the toggle back");
}
