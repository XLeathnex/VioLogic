// The MIDI input of the chord keyboard (see ChordInput.h).
#include "ChordInput.h"

#include "AudioHost.h"

#include <algorithm>

ChordInput::ChordInput (AudioHost& h) : host (h)
{
    // Message thread. The keyboard's Mac may join the network session after the start or drop
    // out mid-gig; the wanted name stays, so the port reopens when it returns.
    deviceListConnection = juce::MidiDeviceListConnection::make ([this]
    {
        if (input != nullptr)
        {
            const auto id = input->getIdentifier();
            const auto devices = juce::MidiInput::getAvailableDevices();
            const bool present = std::any_of (devices.begin(), devices.end(),
                                              [&id] (const juce::MidiDeviceInfo& d) { return d.identifier == id; });
            if (! present)
                closeInput();   // its keys are released; a latched chord stays
        }

        tryOpen();
        sendChangeMessage();
    });
}

ChordInput::~ChordInput()
{
    deviceListConnection.reset();
    if (input != nullptr)
    {
        input->stop();   // no MIDI callback after this
        input.reset();
    }
    cancelPendingUpdate();
}

//==============================================================================
void ChordInput::closeInput()
{
    if (input == nullptr)
        return;

    input->stop();
    input.reset();
    host.requestChordKeysUp();   // a key held on the device that went away must not stay down
}

void ChordInput::setExcludedName (const juce::String& ownOutputName)
{
    if (excluded == ownOutputName)
        return;

    excluded = ownOutputName;

    if (input != nullptr && excluded.isNotEmpty() && input->getName() == excluded)
        closeInput();

    sendChangeMessage();
}

juce::StringArray ChordInput::availableInputs() const
{
    juce::StringArray names;

    for (const auto& device : juce::MidiInput::getAvailableDevices())
        if (device.name != excluded)
            names.addIfNotAlreadyThere (device.name);

    return names;
}

void ChordInput::setInput (const juce::String& name)
{
    wanted = name;

    if (input != nullptr && input->getName() != name)
        closeInput();

    tryOpen();
    sendChangeMessage();
}

bool ChordInput::isInputOpen() const
{
    return input != nullptr;
}

void ChordInput::tryOpen()
{
    // Our own output fed back into us would play the harmony from our own notes.
    if (wanted.isEmpty() || wanted == excluded)
        return;

    if (input != nullptr)
    {
        if (input->getName() == wanted)
            return;
        closeInput();   // one producer for the chord queue: the old port is closed first
    }

    // Matched by name: identifiers differ between machines and reboots.
    for (const auto& device : juce::MidiInput::getAvailableDevices())
    {
        if (device.name != wanted)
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
void ChordInput::learnNextKey (std::function<void (int)> callback)
{
    learnCallback = std::move (callback);
    learnedNote.store (-1);
    learning.store (learnCallback != nullptr);
}

void ChordInput::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    // MIDI thread: no locks, no allocation, no device calls.
    const int size = message.getRawDataSize();
    const auto* data = message.getRawData();
    if (size < 1)
        return;

    if (size == 1 && data[0] == 0xFF)
    {
        host.pushChordMidi (data, 1);   // system reset: every key up
        received.fetch_add (1);
        return;
    }

    if (size < 3)
        return;

    const int status = data[0] & 0xF0;
    const int number = data[1] & 0x7F;
    const bool note = status == 0x90 || status == 0x80;
    const bool controller = status == 0xB0 && (number == 64 || number == 120 || number == 121 || number == 123);
    if (! note && ! controller)
        return;   // every channel counts, but only these messages make a chord

    host.pushChordMidi (data, 3);
    received.fetch_add (1);

    if (status == 0x90 && (data[2] & 0x7F) > 0 && learning.exchange (false))
    {
        learnedNote.store (number);
        triggerAsyncUpdate();
    }
}

void ChordInput::handleAsyncUpdate()
{
    const int note = learnedNote.exchange (-1);
    if (note < 0 || learnCallback == nullptr)
        return;

    auto callback = std::move (learnCallback);
    learnCallback = nullptr;
    callback (note);
}
