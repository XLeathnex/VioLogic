// 2.3: the diagnosis recording ("Diagnose-Aufnahme (10 min)"), the app's side of core/DiagRing.h:
// switches the rings on and off, sizes them for the device's rate, hands the audio thread the
// recorder, and saves a snapshot to a folder ("Diagnose speichern ...") in the background.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "DiagRing.h"

#include <atomic>
#include <functional>
#include <memory>
#include <thread>

class DiagnosisRecorder final : private juce::AsyncUpdater
{
public:
    DiagnosisRecorder();
    ~DiagnosisRecorder() override;

    //==========================================================================
    // Message thread

    /** On: the rings are allocated (about 185 MB at 48 kHz, as soon as the device's rate is known)
        and recording starts; off: they are freed (an export that runs keeps its copy until done). */
    void setEnabled (bool on);
    bool isEnabled() const noexcept               { return enabled; }
    /** The app stores the switch (setEnabled calls it). */
    std::function<void (bool)> onSwitched;
    /** AudioHost: hand this settings version to the audio thread with the settings in force. */
    std::function<void (uint32_t)> onVersion;

    /** AudioHost::setSettings: the version the audio thread stamps on its hop rows with these settings. */
    uint32_t noteSettings (const vm::Settings&) noexcept;
    /** AudioHost::openMidiPort, for info.json. */
    void setMidiPortName (const juce::String& name)   { midiPort = name; }

    /** AudioHost::audioDeviceAboutToStart (no callback runs then). A new rate or hop size makes a
        new recording; the same goes on (a device start is marked on the timecode). */
    void deviceStarting (double sampleRate, int hopSamples, int bufferSize, const juce::String& inputName,
                         const juce::String& outputName);

    bool isRecording() const noexcept             { return live.load() != nullptr; }
    /** What an export would hold now. */
    double recordedSeconds() const;
    size_t memoryBytes() const;
    /** One line for the settings page. */
    juce::String statusText() const;

    /** Asks for the parent folder (the last one, at first the Desktop, as the calibration), then
        writes "VioLogic Diagnose <date time>" there in the background. */
    void save (juce::Component* near);
    bool isSaving() const noexcept                { return saving.load(); }

    //==========================================================================
    // Audio thread, once per callback: enter() first (null while off), leave() at its end.
    vm::diag::Recorder* enter() noexcept;
    void leave() noexcept                         { inside.store (false); }
    /** A device start to mark on the timecode: its buffer size, or -1. Once. */
    int takeStart() noexcept                      { return pendingStart.exchange (-1); }

private:
    void handleAsyncUpdate() override;
    void allocate();
    void retire();
    void startExport (const juce::File& parent);

    bool enabled = false;
    double rate = 0.0;
    int hopSamples = 0, bufferSize = 0;
    juce::String inputName, outputName, midiPort;
    bool allocationFailed = false;

    std::shared_ptr<vm::diag::Recorder> owner;           // message thread (an export holds a copy)
    std::atomic<vm::diag::Recorder*> live { nullptr };   // what the audio thread uses
    std::atomic<bool> inside { false };                  // the audio thread is between enter() and leave()
    std::atomic<int> pendingStart { -1 };
    vm::diag::SettingsLog log;
    vm::Settings lastSettings;                           // handed over last (also while off)
    uint32_t lastVersion = 0;

    // the export
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastParent;
    std::thread exporter;
    std::atomic<bool> saving { false };
    std::atomic<float> progress { 0.0f };
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DiagnosisRecorder)
};
