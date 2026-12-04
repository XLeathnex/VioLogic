// The MIDI remote page of the settings window: which port the foot controller
// is on, and which controller or note moves which parameter. 2.2: where the
// states go back out (status feedback).
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "MidiRemote.h"
#include "Widgets.h"

#include <memory>
#include <vector>

class MappingPanel final : public juce::Component,
                           private juce::ChangeListener,
                           private juce::Timer
{
public:
    explicit MappingPanel (MidiRemote&);
    ~MappingPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Row;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void rebuildInputList();
    void refreshRows();
    void refreshLastMessage();
    void refreshProgramBox();
    void rebuildOutputList();   // 2.2
    void refreshFeedback();     // 2.2: switch, button and the line under the output

    MidiRemote& remote;

    juce::Label inputLabel, lastLabel, programLabel;
    juce::ComboBox inputBox, programBox;   // programBox: item id = channel + 2 (1 = off, 2 = every channel)
    juce::StringArray inputNames;   // port behind each list entry, "" = no input
    bool listedMissing = false;     // the last entry is a port that is not plugged in

    // 2.2: status feedback
    juce::Label outputLabel, sentLabel, programOutLabel;
    juce::ComboBox outputBox;
    juce::StringArray outputNames;  // port behind each list entry, "" = off
    bool outputListedMissing = false;
    juce::TextButton programOutOff { "Aus" }, programOutOn { "An" }, sendNowButton;
    ButtonRow programOutRow;

    // Declared before the viewport, so the viewport lets go of them first.
    juce::Component content;
    std::vector<std::unique_ptr<Row>> rows;
    juce::Viewport viewport;

    int separatorY = 0;
    int feedbackSeparatorY = 0;   // 2.2: between the input and the feedback
    juce::Rectangle<int> headerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MappingPanel)
};
