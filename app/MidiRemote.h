// Remote control: a MIDI input port, one binding per parameter and MIDI learn.
// 2.2: and the way back, status feedback: the state of every bound parameter
// goes out on its own controller or note whenever it changes.
//
// Threads: the port delivers messages on a MIDI thread. They go through a
// lock-free queue to the message thread, where bindings are matched and
// onParam is called. Everything public here is for the message thread only;
// the feedback is sent from a timer on the message thread too.
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>

#include "StatusFeedback.h"

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class MidiRemote final : public juce::ChangeBroadcaster,   // bindings, port or learn state changed
                         private juce::MidiInputCallback,
                         private juce::AsyncUpdater,
                         private juce::Timer                // 2.2: the feedback's look at the states
{
public:
    struct Binding
    {
        enum class Type { Off = 0, Controller = 1, Note = 2 };
        Type type = Type::Off;
        int channel = 0;   ///< 0 = every channel, else 1..16
        int number = 0;    ///< controller or note number, 0..127

        bool operator== (const Binding& o) const noexcept { return type == o.type && channel == o.channel && number == o.number; }
        bool operator!= (const Binding& o) const noexcept { return ! (*this == o); }
    };

    MidiRemote();
    ~MidiRemote() override;

    //--- input port
    /** Our own virtual output must not be offered as an input: that would be a loop. */
    void setExcludedName (const juce::String& ownOutputName);
    juce::StringArray availableInputs() const;
    /** Opens the port with this name; an empty name closes the input. The name
        is remembered either way, so the port is opened as soon as it appears. */
    void setInput (const juce::String& name);
    juce::String inputName() const   { return wantedInput; }
    bool isInputOpen() const         { return input != nullptr; }

    //--- bindings: one per parameter, same order as params::all()
    Binding binding (int paramIndex) const;
    void setBinding (int paramIndex, const Binding&);
    /** For the settings file. Parameters are stored by id, so the list may grow or change order. */
    juce::String toJson() const;
    void fromJson (const juce::String&);

    //--- learn: the next controller or note-on becomes the binding of that parameter
    void startLearn (int paramIndex);
    void cancelLearn();
    int learningIndex() const noexcept { return learning; }

    //--- program change: switches presets; never a binding
    /** Which channel's program changes are passed on: -1 = none, 0 = every channel, 1..16. */
    void setProgramChannel (int channel);
    int  programChannel() const noexcept   { return programChan; }

    /** The last message received, for the table ("CC 64, Kanal 1, Wert 127"); empty before the first. */
    juce::String lastMessageText() const { return lastText; }

    /** Message thread: a bound controller (value 0..127) or note-on (velocity) arrived; 2.3: for a
        button (Param::momentary) also its note-off, as a note with value 0. */
    std::function<void (int paramIndex, bool isNote, int value)> onParam;

    /** Message thread: a program change arrived on the chosen channel, program 0..127. */
    std::function<void (int program)> onProgramChange;

    //--- 2.2: status feedback (see core/StatusFeedback.h)
    /** Our own virtual output for the feedback: other programs see it as an input. */
    static juce::String statusPortName();
    /** The outputs of other programs and devices (never our own virtual port). */
    juce::StringArray availableOutputs() const;
    /** Empty = off; statusPortName() = our own virtual port; else an output by name. Like the
        input, a port that is not there is remembered and opened as soon as it appears. Every
        bound state goes out as soon as the output is open. */
    void setFeedbackOutput (const juce::String& name);
    juce::String feedbackOutputName() const   { return wantedOutput; }
    bool isFeedbackOpen() const               { return output != nullptr; }

    /** A preset change also goes out as a program change (preset 001 = program 0), on the
        channel of the program change input, or channel 1 when that is off or every channel. */
    void setFeedbackProgram (bool on);
    bool feedbackProgram() const noexcept     { return programOut; }

    /** "Status jetzt senden": every bound state and, if on, the preset, at the next look. */
    void sendStatusNow();
    /** A preset was loaded: every bound state again at the next look (also those that did
        not change, so a host that was switched meanwhile is back in step). */
    void presetLoaded();

    /** The last message sent, for the panel ("CC 20, Kanal 1, Wert 127"); empty before the first. */
    juce::String lastSentText() const         { return sentText; }

    /** Message thread: the state of a parameter in its own units (Param::get), or nothing for
        an action without a state. Asked only for bound parameters; without it nothing is sent. */
    std::function<std::optional<double> (int paramIndex)> stateOf;

    /** Message thread: the active preset 1..128, 0 = none (for the program change). */
    std::function<int()> activePreset;

private:
    struct Message
    {
        uint8_t status = 0, number = 0, value = 0;   // status with channel; value is 0 for a program change
        double  arrivedMs = 0.0;                     // 2.3: when it came in (MIDI thread), for the echo guard
    };

    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void handleAsyncUpdate() override;
    void tryOpen();
    void releaseButtons (Binding::Type, int channel, int number, int value);   // 2.3
    int  buttonFor (Binding::Type, int channel, int number) const;             // 2.3: a momentary param, or -1
    void clearFreezeTwin (size_t index);                                       // 2.3

    // 2.2: feedback
    void timerCallback() override;
    void tryOpenOutput();
    void closeOutput();
    bool isOwnPort (const juce::String& name) const;

    juce::String wantedInput, excluded, lastText;
    std::unique_ptr<juce::MidiInput> input;
    juce::MidiDeviceListConnection deviceListConnection;
    std::vector<Binding> bindings;
    juce::Array<juce::var> foreign;   // stored bindings of parameters this version does not have: kept for the versions that do
    int learning = -1;
    int programChan = 0;

    // 2.2: feedback
    juce::String wantedOutput, sentText;
    std::unique_ptr<juce::MidiOutput> output;
    bool outputIsVirtual = false;
    bool programOut = false;
    std::vector<int> heardChannel;   // per parameter: the channel its messages came on, for a binding on every channel
    std::vector<double> buttonDownMs;   // 2.3: per button (Param::momentary): when its press came in, -1 while up
    vm::feedback::StatusDiff diff;
    vm::feedback::EchoGuard echo;
    std::vector<vm::feedback::Slot> slots;
    std::vector<vm::feedback::Message> outgoing;

    // MIDI thread -> message thread
    static constexpr int kQueueSize = 256;
    juce::AbstractFifo fifo { kQueueSize };
    std::array<Message, kQueueSize> queue {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiRemote)
};
