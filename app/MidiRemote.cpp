#include "MidiRemote.h"

#include "Params.h"

#include <algorithm>

namespace
{
    void closeInput (std::unique_ptr<juce::MidiInput>& input)
    {
        if (input != nullptr)
        {
            input->stop();
            input.reset();
        }
    }

    bool isNumber (const juce::var& v)
    {
        return v.isInt() || v.isInt64() || v.isDouble();
    }

    // Clamped as double first: casting a huge double to int is undefined.
    int clampedInt (const juce::var& v, int low, int high, int fallback)
    {
        if (! isNumber (v))
            return fallback;
        return (int) juce::jlimit ((double) low, (double) high, (double) v);
    }

    // 2.2: about 30 looks a second: a pedal's LED follows at once, and 50 or so bound
    // parameters cost nothing at this rate.
    constexpr int kFeedbackHz = 30;

    double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

    juce::String describe (const vm::feedback::Message& m)
    {
        const int status = m.data[0] & 0xf0;
        const auto channel = ", Kanal " + juce::String ((m.data[0] & 0x0f) + 1);

        if (status == 0xc0)
            return "Program Change " + juce::String ((int) m.data[1]) + channel;
        if (status == 0x90)
            return "Note " + juce::String ((int) m.data[1]) + " an" + channel + ", Anschlag " + juce::String ((int) m.data[2]);
        if (status == 0x80)
            return "Note " + juce::String ((int) m.data[1]) + " aus" + channel;
        return "CC " + juce::String ((int) m.data[1]) + channel + ", Wert " + juce::String ((int) m.data[2]);
    }

    MidiRemote::Binding sanitised (MidiRemote::Binding b)
    {
        using Type = MidiRemote::Binding::Type;
        if (b.type != Type::Controller && b.type != Type::Note)
            b.type = Type::Off;
        b.channel = juce::jlimit (0, 16, b.channel);
        b.number = juce::jlimit (0, 127, b.number);
        return b;
    }
}

MidiRemote::MidiRemote()
{
    bindings.resize (params::all().size());
    heardChannel.assign (bindings.size(), 1);   // 2.2
    buttonDownMs.assign (bindings.size(), -1.0);   // 2.3

    // Called on the message thread. The pedal may be plugged in after start or
    // unplugged mid-gig; the wanted name stays, so it reopens when it returns.
    deviceListConnection = juce::MidiDeviceListConnection::make ([this]
    {
        if (input != nullptr)
        {
            const auto id = input->getIdentifier();
            const auto devices = juce::MidiInput::getAvailableDevices();
            const bool present = std::any_of (devices.begin(), devices.end(),
                                              [&id] (const juce::MidiDeviceInfo& d) { return d.identifier == id; });
            if (! present)
                closeInput (input);
        }

        // 2.2: the same for the feedback's output (our own virtual port stays)
        if (output != nullptr && ! outputIsVirtual)
        {
            const auto id = output->getIdentifier();
            const auto devices = juce::MidiOutput::getAvailableDevices();
            const bool present = std::any_of (devices.begin(), devices.end(),
                                              [&id] (const juce::MidiDeviceInfo& d) { return d.identifier == id; });
            if (! present)
                closeOutput();
        }

        tryOpen();
        tryOpenOutput();
        sendChangeMessage();
    });
}

MidiRemote::~MidiRemote()
{
    deviceListConnection.reset();
    stopTimer();
    closeOutput();
    closeInput (input);   // no more MIDI callbacks after this
    cancelPendingUpdate();
}

//==============================================================================
void MidiRemote::setExcludedName (const juce::String& ownOutputName)
{
    if (excluded == ownOutputName)
        return;

    excluded = ownOutputName;

    if (input != nullptr && excluded.isNotEmpty() && input->getName() == excluded)
        closeInput (input);

    sendChangeMessage();
}

juce::StringArray MidiRemote::availableInputs() const
{
    juce::StringArray names;

    for (const auto& device : juce::MidiInput::getAvailableDevices())
        if (! isOwnPort (device.name))
            names.addIfNotAlreadyThere (device.name);

    return names;
}

bool MidiRemote::isOwnPort (const juce::String& name) const
{
    // Our note output and (2.2) our status output: either fed back into us would be a loop.
    return name == excluded || name == statusPortName();
}

void MidiRemote::setInput (const juce::String& name)
{
    wantedInput = name;

    if (input != nullptr && input->getName() != name)
        closeInput (input);

    tryOpen();
    sendChangeMessage();
}

void MidiRemote::tryOpen()
{
    // Our own output fed back into us would be an endless loop.
    if (wantedInput.isEmpty() || isOwnPort (wantedInput))
        return;

    if (input != nullptr)
    {
        if (input->getName() == wantedInput)
            return;
        closeInput (input);
    }

    // Matched by name: identifiers differ between machines and reboots.
    for (const auto& device : juce::MidiInput::getAvailableDevices())
    {
        if (device.name != wantedInput)
            continue;

        input = juce::MidiInput::openDevice (device.identifier, this);

        if (input != nullptr)
        {
            input->start();
            return;
        }
    }
}

//==============================================================================
MidiRemote::Binding MidiRemote::binding (int paramIndex) const
{
    if (! juce::isPositiveAndBelow (paramIndex, (int) bindings.size()))
        return {};
    return bindings[(size_t) paramIndex];
}

void MidiRemote::setBinding (int paramIndex, const Binding& newBinding)
{
    if (! juce::isPositiveAndBelow (paramIndex, (int) bindings.size()))
        return;

    const auto b = sanitised (newBinding);
    if (bindings[(size_t) paramIndex] == b)
        return;

    bindings[(size_t) paramIndex] = b;
    buttonDownMs[(size_t) paramIndex] = -1.0;   // 2.3
    sendChangeMessage();
}

// 2.3: "Freeze Harmonie" (on/off, the id of 2.2) and "Harmonie halten (Taster)" write the same switch
// in opposite ways: on one pedal together they cancel out (the button looks dead). Learning one of
// them on a control takes that control from the other (a hand edit in the table does not: it
// commits every field on its way).
void MidiRemote::clearFreezeTwin (size_t index)
{
    const auto& all = params::all();
    if (index >= all.size() || index >= bindings.size())
        return;
    const juce::String twinId = all[index].id == "freezeHarmony" ? "freezeHarmonyButton"
                              : (all[index].id == "freezeHarmonyButton" ? "freezeHarmony" : juce::String());
    if (twinId.isEmpty())
        return;
    const int twin = params::indexOf (twinId);
    if (! juce::isPositiveAndBelow (twin, (int) bindings.size()))
        return;
    const auto& b = bindings[index];
    auto& other = bindings[(size_t) twin];
    if (b.type != Binding::Type::Off && other.type == b.type && other.number == b.number
        && (other.channel == 0 || b.channel == 0 || other.channel == b.channel))
        other = Binding();
}

juce::String MidiRemote::toJson() const
{
    const auto& all = params::all();
    juce::Array<juce::var> list;

    for (size_t i = 0; i < bindings.size() && i < all.size(); ++i)
    {
        const auto& b = bindings[i];
        if (b.type == Binding::Type::Off)
            continue;

        juce::DynamicObject::Ptr entry = new juce::DynamicObject();
        entry->setProperty ("id", all[i].id);
        entry->setProperty ("type", b.type == Binding::Type::Note ? "note" : "cc");
        entry->setProperty ("channel", b.channel);
        entry->setProperty ("number", b.number);
        list.add (juce::var (entry.get()));
    }

    for (const auto& entry : foreign)
        list.add (entry);

    return juce::JSON::toString (juce::var (list), true);
}

void MidiRemote::fromJson (const juce::String& json)
{
    for (auto& b : bindings)
        b = Binding();
    foreign.clear();

    const auto parsed = juce::JSON::parse (json);
    const auto* list = parsed.getArray();
    if (list == nullptr)
        return;

    for (const auto& entry : *list)
    {
        if (! entry.isObject())
            continue;

        // Unknown ids come from newer or older versions (1.5's "bodyKeep", 2.0's
        // "dropVoicing"): kept as they are and written back, so switching versions
        // does not lose them.
        const int index = params::indexOf (entry["id"].toString());
        if (! juce::isPositiveAndBelow (index, (int) bindings.size()))
        {
            if (entry["id"].toString().isNotEmpty())
                foreign.add (entry);
            continue;
        }

        Binding b;
        const auto type = entry["type"].toString();
        if (type == "cc")         b.type = Binding::Type::Controller;
        else if (type == "note")  b.type = Binding::Type::Note;
        else                      continue;

        if (! isNumber (entry["number"]))
            continue;

        b.channel = clampedInt (entry["channel"], 0, 16, 0);
        b.number = clampedInt (entry["number"], 0, 127, 0);
        bindings[(size_t) index] = b;
    }
}

//==============================================================================
void MidiRemote::startLearn (int paramIndex)
{
    if (! juce::isPositiveAndBelow (paramIndex, (int) bindings.size()))
        return;

    // A second click on the waiting row is the way out of learn.
    learning = (learning == paramIndex) ? -1 : paramIndex;
    sendChangeMessage();
}

void MidiRemote::cancelLearn()
{
    if (learning < 0)
        return;

    learning = -1;
    sendChangeMessage();
}

void MidiRemote::setProgramChannel (int channel)
{
    channel = juce::jlimit (-1, 16, channel);

    if (programChan == channel)
        return;

    programChan = channel;
    sendChangeMessage();
}

//==============================================================================
void MidiRemote::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    // MIDI thread: no locks, no allocation, no device calls.
    const bool isProgram = message.isProgramChange();
    const bool isNoteOff = message.isNoteOff();   // 2.3: also a note-on with velocity 0; only for buttons (Param::momentary)

    if (! (message.isController() || message.isNoteOn() || isNoteOff || isProgram))   // isNoteOn() is false for velocity 0
        return;

    // A program change has one data byte, the others two.
    if (message.getRawDataSize() < (isProgram ? 2 : 3))
        return;

    const auto* data = message.getRawData();

    int start1, size1, start2, size2;
    fifo.prepareToWrite (1, start1, size1, start2, size2);

    if (size1 < 1)
        return;   // queue full: dropping beats blocking the MIDI thread

    auto& slot = queue[(size_t) start1];
    slot.status = isNoteOff ? (uint8_t) (0x80 | (data[0] & 0x0f)) : data[0];   // 2.3: one form for both kinds of note-off
    slot.number = (uint8_t) (data[1] & 0x7f);
    slot.value  = isProgram || isNoteOff ? (uint8_t) 0 : (uint8_t) (data[2] & 0x7f);
    slot.arrivedMs = nowMs();   // 2.3: a clock read, safe here; the echo's age without the message thread's delay
    fifo.finishedWrite (1);

    triggerAsyncUpdate();
}

void MidiRemote::handleAsyncUpdate()
{
    for (;;)
    {
        int start1, size1, start2, size2;
        fifo.prepareToRead (1, start1, size1, start2, size2);

        if (size1 < 1)
            break;

        const auto m = queue[(size_t) start1];
        fifo.finishedRead (1);

        const bool isProgram = (m.status & 0xf0) == 0xc0;
        const bool isNote = (m.status & 0xf0) == 0x90;
        const bool isNoteOff = (m.status & 0xf0) == 0x80;   // 2.3
        const int channel = (m.status & 0x0f) + 1;

        // 2.2: our own feedback coming straight back (one port for both ways, a host's MIDI
        // thru) is neither a command nor something to learn.
        {
            vm::feedback::Message incoming;
            incoming.size = isProgram ? 2 : 3;
            incoming.data[0] = m.status;
            incoming.data[1] = m.number;
            incoming.data[2] = isProgram ? (uint8_t) 0 : m.value;
            // 2.3: on a button (Harmonie halten) the player's next press or release may come soon after
            // our status for it, byte for byte the same: there only what comes back at once is an echo.
            // Its age is taken when it arrived, not when the message thread got to it. While the button
            // is down, nothing sent before its press is the echo of its release (a controller that does
            // not echo leaves our last status in the guard; a quick tap must not end up held).
            const int button = isProgram ? -1 : buttonFor (isNote || isNoteOff ? Binding::Type::Note : Binding::Type::Controller,
                                                           channel, m.number);
            const bool strict = ! isNote && ! isNoteOff && m.number == 25;
            const bool release = isNoteOff || (! isNote && (strict ? m.value == 0 : m.value < 64));
            const double downSince = button >= 0 && release ? buttonDownMs[(size_t) button] : -1.0;
            if (echo.isEcho (incoming, m.arrivedMs, button >= 0 ? vm::feedback::EchoGuard::kButtonWindowMs
                                                                : vm::feedback::EchoGuard::kWindowMs,
                             downSince >= 0.0 ? downSince : -1.0e300))
                continue;

            if (button >= 0 && release)
                buttonDownMs[(size_t) button] = -1.0;
            else if (button >= 0 && (! strict || m.value == 127) && learning < 0 && buttonDownMs[(size_t) button] < 0.0)
                buttonDownMs[(size_t) button] = m.arrivedMs;
        }

        if (isProgram)
        {
            lastText = "Program Change " + juce::String ((int) m.number) + ", Kanal " + juce::String (channel);

            // Never learned, never a binding: it only switches presets.
            if (programChan >= 0 && (programChan == 0 || programChan == channel) && onProgramChange)
            {
                diff.programReceived ((int) m.number);   // 2.2: the host knows; not sent back
                onProgramChange ((int) m.number);
            }

            continue;
        }

        // 2.3: a note-off is the release of a button (Harmonie halten); never learned, nothing for the others
        if (isNoteOff)
        {
            lastText = "Note " + juce::String ((int) m.number) + " aus, Kanal " + juce::String (channel);
            releaseButtons (Binding::Type::Note, channel, m.number, 0);
            continue;
        }

        lastText = juce::String (isNote ? "Note " : "CC ") + juce::String ((int) m.number)
                 + ", Kanal " + juce::String (channel)
                 + (isNote ? ", Anschlag " : ", Wert ") + juce::String ((int) m.value);

        const auto type = isNote ? Binding::Type::Note : Binding::Type::Controller;

        if (juce::isPositiveAndBelow (learning, (int) bindings.size()))
        {
            // Only assigned, not applied: learning must never change a setting.
            auto& b = bindings[(size_t) learning];
            b.type = type;
            b.channel = channel;
            b.number = m.number;
            buttonDownMs[(size_t) learning] = -1.0;   // 2.3
            clearFreezeTwin ((size_t) learning);   // 2.3
            learning = -1;
            sendChangeMessage();
            continue;
        }

        // Several parameters may share one controller: all of them follow it.
        for (size_t i = 0; i < bindings.size(); ++i)
        {
            const auto& b = bindings[i];
            if (b.type == type && b.number == m.number && (b.channel == 0 || b.channel == channel) && onParam)
            {
                heardChannel[i] = channel;   // 2.2: the feedback of a binding on every channel goes here
                onParam ((int) i, isNote, m.value);
            }
        }
    }
}

// 2.3: the button (Param::momentary) whose binding listens to this control, or -1
int MidiRemote::buttonFor (Binding::Type type, int channel, int number) const
{
    const auto& all = params::all();
    for (size_t i = 0; i < bindings.size() && i < all.size(); ++i)
    {
        const auto& b = bindings[i];
        if (all[i].momentary && b.type == type && b.number == number && (b.channel == 0 || b.channel == channel))
            return (int) i;
    }
    return -1;
}

// 2.3: a release (note-off, controller below 64) for the buttons (Param::momentary) bound to it
void MidiRemote::releaseButtons (Binding::Type type, int channel, int number, int value)
{
    const auto& all = params::all();
    for (size_t i = 0; i < bindings.size() && i < all.size(); ++i)
    {
        const auto& b = bindings[i];
        if (all[i].momentary && b.type == type && b.number == number && (b.channel == 0 || b.channel == channel) && onParam)
            onParam ((int) i, type == Binding::Type::Note, type == Binding::Type::Note ? 0 : value);
    }
}

//==============================================================================
// 2.2: status feedback
juce::String MidiRemote::statusPortName()
{
    return "VioLogic Status";
}

juce::StringArray MidiRemote::availableOutputs() const
{
    juce::StringArray names;

    for (const auto& device : juce::MidiOutput::getAvailableDevices())
        if (device.name != statusPortName())
            names.addIfNotAlreadyThere (device.name);

    return names;
}

void MidiRemote::setFeedbackOutput (const juce::String& name)
{
    wantedOutput = name;

    if (output != nullptr)
    {
        const bool wantVirtual = name == statusPortName();
        if (name.isEmpty() || wantVirtual != outputIsVirtual || (! wantVirtual && output->getName() != name))
            closeOutput();
    }

    tryOpenOutput();
    sendChangeMessage();
}

void MidiRemote::closeOutput()
{
    stopTimer();
    output.reset();
    outputIsVirtual = false;
    echo.clear();
}

void MidiRemote::tryOpenOutput()
{
    if (wantedOutput.isEmpty() || output != nullptr)
        return;

    if (wantedOutput == statusPortName())
    {
        // A virtual source, like the note output: MainStage lists it as an input. Not on Windows.
        output = juce::MidiOutput::createNewDevice (statusPortName());
        outputIsVirtual = output != nullptr;
    }
    else
    {
        // Matched by name: identifiers differ between machines and reboots.
        for (const auto& device : juce::MidiOutput::getAvailableDevices())
        {
            if (device.name != wantedOutput)
                continue;

            output = juce::MidiOutput::openDevice (device.identifier);
            if (output != nullptr)
                break;
        }
    }

    if (output == nullptr)
        return;

    // Whoever listens now gets every state at once.
    diff.requestDump();
    startTimerHz (kFeedbackHz);
}

void MidiRemote::setFeedbackProgram (bool on)
{
    if (programOut == on)
        return;

    programOut = on;
    sendChangeMessage();
}

void MidiRemote::sendStatusNow()
{
    diff.requestDump (true);
    if (output != nullptr)
        timerCallback();   // at once, not at the next look
}

void MidiRemote::presetLoaded()
{
    diff.requestDump();
}

void MidiRemote::timerCallback()
{
    if (output == nullptr || ! stateOf)
        return;

    using namespace vm::feedback;
    const auto& all = params::all();
    slots.resize (bindings.size());

    for (size_t i = 0; i < bindings.size() && i < all.size(); ++i)
    {
        const auto& b = bindings[i];
        auto& slot = slots[i];
        slot = Slot();

        if (b.type == Binding::Type::Off)
            continue;

        slot.type = b.type == Binding::Type::Note ? Type::Note : Type::Controller;
        slot.channel = b.channel > 0 ? b.channel : heardChannel[i];
        slot.number = b.number;

        const auto state = stateOf ((int) i);
        if (! state.has_value())
            continue;

        const auto& p = all[i];
        const auto kind = p.kind == Param::Kind::Choice ? Kind::Choice
                        : p.kind == Param::Kind::Range  ? Kind::Range
                                                        : Kind::Toggle;   // an action with a state (on / off) too
        slot.value = midiValue (kind, *state, p.low, p.high);
    }

    const int preset = activePreset ? activePreset() : 0;
    const int program = preset >= 1 && preset <= 128 ? preset - 1 : -1;
    const int programChannel = programChan >= 1 ? programChan : 1;

    diff.collect (slots, program, programOut, programChannel, outgoing);

    if (outgoing.empty())
        return;

    const double now = nowMs();
    for (const auto& m : outgoing)
    {
        output->sendMessageNow (juce::MidiMessage (m.data, m.size));
        echo.sent (m, now);
    }
    sentText = describe (outgoing.back());
}
