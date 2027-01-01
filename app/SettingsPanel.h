// Settings: audio, MIDI control, versions, diagnosis, VMP and outgoing MIDI monitoring.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "DiagnosisPage.h"   // 2.3
#include "MappingPanel.h"
#include "BusPanel.h"
#include "MidiRemote.h"
#include "UpdateManager.h"
#include "Widgets.h"

class SettingsPanel final : public juce::Component,
                            private juce::ChangeListener,
                            private juce::Timer
{
public:
    SettingsPanel (juce::AudioDeviceManager& deviceManager, UpdateManager& updateManager, MidiRemote& remote, int page = 0,
                   DiagnosisRecorder* diagnosis = nullptr, juce::Component* vmp = nullptr,
                   juce::Component* midiMonitor = nullptr, BusPanel* buses = nullptr,
                   juce::ComboBox* soloChannel = nullptr, juce::ComboBox* chordsChannel = nullptr);
    ~SettingsPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void rebuildList();
    void selectionChanged();
    void refreshStatus();
    void showPage (int index);
    void explainDeviceControls();
    void refreshButtons();


    UpdateManager& updates;
    static constexpr int kPages = 6;
    juce::TextButton pageButtons[kPages];
    ButtonRow pageRow;
    std::unique_ptr<juce::Component> outputPage, monitorPage;
    int page = 0;

    juce::AudioDeviceSelectorComponent selector;
    std::unique_ptr<BusPanel> router;
    juce::Viewport devices;
    MappingPanel mapping;
    // The main editor owns both choices, including their MIDI bindings.
    juce::ComboBox* channels[2];
    juce::Label channelNames[2];
    std::unique_ptr<DiagnosisPage> diagnosisPage;   // 2.3

    juce::Label runningLabel, statusLabel;
    juce::ComboBox versionBox;
    juce::TextEditor notes;
    juce::TextButton useButton, checkButton;

    juce::StringArray itemVersions; // version behind each list entry
    juce::StringArray itemNotes;

    // A window of its own: the main window's tooltips do not reach in here.
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsPanel)
};
