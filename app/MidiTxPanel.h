#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "MidiTxMonitor.h"

#include <vector>

class AudioHost;
struct AppSettings;

/** Session-only outgoing MIDI observation. No input, data export or settings writes. */
class MidiTxPanel final : public juce::Component, private juce::Timer, private juce::ListBoxModel
{
public:
    MidiTxPanel (AudioHost&, const AppSettings&);
    ~MidiTxPanel() override;

    void resized() override;
    void paint (juce::Graphics&) override;
    void visibilityChanged() override;

private:
    void timerCallback() override;
    void refreshStatus();
    void setCapture (bool on);
    void clearRows();
    void refreshRows();
    int getNumRows() override;
    juce::String getNameForRow (int) override;
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;

    AudioHost& host;
    const AppSettings& config;
    std::vector<vm::tx::Row> history, filtered;
    juce::Label title, intro, normal, bridge, filterLabel, logState, privacy;
    juce::ToggleButton capture, follow;
    juce::ComboBox filter;
    juce::TextButton clear;
    juce::ListBox list;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiTxPanel)
};
