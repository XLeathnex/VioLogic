#include "StatusFeedback.h"

#include <algorithm>
#include <cmath>

namespace vm::feedback
{

int midiValue (Kind kind, double value, double low, double high) noexcept
{
    if (! std::isfinite (value))
        return 0;

    switch (kind)
    {
        case Kind::Toggle:
            return value >= 0.5 ? 127 : 0;

        case Kind::Choice:
        {
            // params::applyMidi picks option value * count / 128: the smallest value at or
            // above i * 127 / (count - 1) lies inside option i's range for every count up to 128.
            const int count = std::max (1, (int) std::lround (high - low) + 1);
            if (count < 2)
                return 0;
            const int index = std::clamp ((int) std::lround (value - low), 0, count - 1);
            return std::min (127, (index * 127 + count - 2) / (count - 1));
        }

        case Kind::Range:
        {
            if (! (high > low))
                return 0;
            const double share = std::clamp ((value - low) / (high - low), 0.0, 1.0);
            return (int) std::lround (share * 127.0);
        }
    }
    return 0;
}

Message messageFor (const Slot& s) noexcept
{
    Message m;
    const auto channel = (uint8_t) (std::clamp (s.channel, 1, 16) - 1);
    const auto number = (uint8_t) std::clamp (s.number, 0, 127);
    const auto value = (uint8_t) std::clamp (s.value, 0, 127);

    m.size = 3;
    m.data[1] = number;

    if (s.type == Type::Note)
    {
        // A note-on with velocity 0 is a note-off to most receivers, but not to all LEDs.
        m.data[0] = (uint8_t) ((value > 0 ? 0x90 : 0x80) | channel);
        m.data[2] = value;
    }
    else
    {
        m.data[0] = (uint8_t) (0xb0 | channel);
        m.data[2] = value;
    }
    return m;
}

Message programChange (int channel, int program) noexcept
{
    Message m;
    m.size = 2;
    m.data[0] = (uint8_t) (0xc0 | (std::clamp (channel, 1, 16) - 1));
    m.data[1] = (uint8_t) std::clamp (program, 0, 127);
    return m;
}

//==============================================================================
void StatusDiff::requestDump (bool withProgram) noexcept
{
    dump = true;
    dumpProgram = dumpProgram || withProgram;
}

void StatusDiff::programReceived (int program) noexcept
{
    receivedProgram = program;
}

void StatusDiff::collect (const std::vector<Slot>& slots, int program, bool programOut, int programChannel,
                          std::vector<Message>& out)
{
    out.clear();

    if (sent.size() != slots.size())
        sent.resize (slots.size());

    for (size_t i = 0; i < slots.size(); ++i)
    {
        const Slot& now = slots[i];
        Slot& last = sent[i];

        if (now.type == Type::Off || now.value < 0)
        {
            last = now;   // nothing to send; a binding or state that comes back goes out then
            continue;
        }

        if (dump || ! last.sameTarget (now) || last.value != now.value)
        {
            out.push_back (messageFor (now));
            last = now;
        }
    }
    dump = false;

    // The preset: on a change only, not at the first look (starting the app must not switch
    // the host's patch), and not when the change came in as a program change itself.
    bool sendProgram = dumpProgram;
    if (program != seenProgram)
    {
        sendProgram = sendProgram || (seenProgram != -2 && program != receivedProgram);
        seenProgram = program;
    }

    if (sendProgram && programOut && program >= 0)
        out.push_back (programChange (programChannel, program));

    dumpProgram = false;
    receivedProgram = -1;
}

//==============================================================================
void EchoGuard::sent (const Message& m, double nowMs) noexcept
{
    ring[(size_t) head] = { m, nowMs, true };
    head = (head + 1) % kSize;
}

bool EchoGuard::isEcho (const Message& m, double nowMs, double windowMs, double sentAfterMs) noexcept
{
    for (auto& e : ring)
    {
        if (! e.live)
            continue;

        const double age = nowMs - e.time;
        if (age > kWindowMs)
        {
            e.live = false;
            continue;
        }
        // 2.3: `nowMs` is when the message arrived: one that came in before we sent this entry (and is
        // handled after it) is not its echo, and the entry stays for the echo still on its way
        if (age < 0.0)
            continue;
        if (age > windowMs || (e.time < sentAfterMs && age > kPressLoopMs))
            continue;   // 2.3: too old for this message, still in time for another

        if (e.m == m)
        {
            e.live = false;
            return true;
        }
    }
    return false;
}

void EchoGuard::clear() noexcept
{
    for (auto& e : ring)
        e.live = false;
    head = 0;
}

}
