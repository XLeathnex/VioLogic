// Status feedback (2.2): the states of the MIDI-bound parameters go back out as
// MIDI, on the controller or note the user learned for them, so a host
// (MainStage) or a controller with LEDs stays in step with VioLogic whatever
// changed a state: a click, a camera gesture, a MIDI message, a preset.
//
// A diff, not events: the app hands in the current state of every parameter
// about 30 times a second, and only what differs from what was last sent goes
// out. Plain C++, no JUCE; message thread only.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace vm::feedback
{
    /** How a state becomes a MIDI value (see midiValue). */
    enum class Kind { Toggle, Choice, Range };

    /** Where a state is sent: the binding of the parameter. */
    enum class Type { Off, Controller, Note };

    struct Slot
    {
        Type type = Type::Off;
        int  channel = 1;    ///< 1..16
        int  number = 0;     ///< controller or note number, 0..127
        int  value = -1;     ///< the state as a MIDI value 0..127, -1 = nothing to send (an action without a state)

        bool sameTarget (const Slot& o) const noexcept { return type == o.type && channel == o.channel && number == o.number; }
    };

    struct Message
    {
        uint8_t data[3] {};
        int     size = 0;   ///< 2 for a program change, else 3

        bool operator== (const Message& o) const noexcept
        {
            return size == o.size && data[0] == o.data[0] && data[1] == o.data[1] && (size < 3 || data[2] == o.data[2]);
        }
        bool operator!= (const Message& o) const noexcept { return ! (*this == o); }
    };

    /** The MIDI value 0..127 of a state, so that the input side (params::applyMidi)
        reads it back as the same state:
          Toggle  off 0, on 127 (on from 0.5);
          Choice  option `value` of low..high: 0 for the first, 127 for the last, the
                  others spread between (each inside the range that selects it);
          Range   low..high spread over 0..127. */
    int midiValue (Kind, double value, double low, double high) noexcept;

    /** The message for a slot: a controller with the value; for a note, a note-on with
        the value as velocity (127 for a toggle that is on) or a note-off for 0. */
    Message messageFor (const Slot&) noexcept;

    /** Program change, channel 1..16, program 0..127. */
    Message programChange (int channel, int program) noexcept;

    class StatusDiff
    {
    public:
        /** Everything again at the next collect(): a preset was loaded or the output
            was opened. withProgram also sends the active preset as a program change
            ("Status jetzt senden"; not on a preset load, where it goes out as a change). */
        void requestDump (bool withProgram = false) noexcept;

        /** A program change came in and is loading that preset: the change it causes is
            not sent back (the host already knows, and would be switched again). */
        void programReceived (int program) noexcept;

        /** The messages for every slot whose value or target differs from what was last
            sent for it (all of them after requestDump), in slot order, into `out` (cleared
            first). `program` is the active preset as a program 0..127, -1 = none; it goes
            out on `programChannel` (1..16) when it changes, if programOut is on. */
        void collect (const std::vector<Slot>& slots, int program, bool programOut, int programChannel,
                      std::vector<Message>& out);

    private:
        std::vector<Slot> sent;   // per parameter: target and value as last sent (value -1: none)
        bool dump = true;         // the first collect sends everything
        bool dumpProgram = false;
        int  seenProgram = -2;    // the active program at the last collect, -2 = not seen yet
        int  receivedProgram = -1;
    };

    /** Our own messages coming straight back on the input (a loop through one port,
        a host's MIDI thru) must not be taken for commands: a note toggle would flip
        back, a note choice would cycle for ever, a program change reload the preset.
        Each sent message excuses one identical incoming message within kWindowMs. */
    class EchoGuard
    {
    public:
        static constexpr double kWindowMs = 150.0;
        static constexpr double kButtonWindowMs = 60.0;   ///< 2.3: for a button (Param::momentary), see isEcho
        static constexpr double kPressLoopMs = 20.0;      ///< 2.3: an echo older than its button's press, see isEcho

        void sent (const Message&, double nowMs) noexcept;

        /** True if `m` equals a message sent within the window (that one is used up). 2.3: a
            shorter `windowMs` for a button's messages: a loop through a host comes back within
            one of its buffers (a few to some 40 ms), a player's next press or release on it can come
            within the long window. Both times as the message was sent and as it arrived.
            2.3: entries sent before `sentAfterMs` (the press of a button held down, for its release)
            count only within kPressLoopMs: a loop may bring a status sent just before the press back
            just after it, but no player presses and releases that quickly; an older one is a status
            a controller without echo never used up, and the release is the player's. */
        bool isEcho (const Message& m, double nowMs, double windowMs = kWindowMs, double sentAfterMs = -1.0e300) noexcept;

        void clear() noexcept;

    private:
        struct Entry { Message m; double time = 0.0; bool live = false; };
        static constexpr int kSize = 256;
        std::array<Entry, kSize> ring {};
        int head = 0;
    };
}
