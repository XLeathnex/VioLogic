// The settings window, four pages: audio input, remote control by MIDI, versions, (2.3) diagnosis.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "DiagnosisPage.h"   // 2.3
#include "MappingPanel.h"
#include "MidiRemote.h"
#include "UpdateManager.h"
#include "Widgets.h"

class SettingsPanel final : public juce::Component,
                            private juce::ChangeListener,
                            private juce::Timer
{
public:
    SettingsPanel (juce::AudioDeviceManager& deviceManager, UpdateManager& updateManager, MidiRemote& remote, int page = 0,
                   DiagnosisRecorder* diagnosis = nullptr, juce::Component* vmp = nullptr);   // 2.3: the "Diagnose" page (null: none)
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
    void placeOutputHint();
    void childBoundsChanged (juce::Component*) override;

    UpdateManager& updates;
    static constexpr int kPages = 5;   // 2.3: + Diagnose
    juce::TextButton pageButtons[kPages];
    ButtonRow pageRow;
    std::unique_ptr<juce::Component> outputPage;
    int page = 0;

    juce::AudioDeviceSelectorComponent selector;
    juce::Label outputHint;   ///< the harmony output is chosen in the harmonizer window (2.1)
    MappingPanel mapping;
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
