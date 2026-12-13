// 2.2: the performance view ("Performance-Ansicht"): a calm stage view over the main window.
// At the top, large: the note(s), the chord all sounding notes form and the chord of the
// keyboard. Below: big switches (their state and their clicks belong to the main window, so
// they always agree with it), then the CPU load and the latency.
//
// Nothing here runs on the audio thread: AudioHost counts the callback's time in a few atomics,
// this view takes differences of them about ten times a second.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "AudioHost.h"
#include "IntonationView.h"   // 2.4
#include "Widgets.h"

#include <functional>
#include <memory>
#include <vector>

class PerformanceView final : public juce::Component
{
public:
    /** One big switch. Its state and its click come from the main window. */
    struct Switch
    {
        juce::String name, tooltip;
        std::function<bool()> isOn;      ///< null: a command (Alle Noten aus)
        std::function<void()> click;
        std::function<bool()> isEnabled; ///< null: always
    };

    /** 2.3: a switch that acts on its press and release instead of the click (Harmonie halten: short
        press, 4 s hold), with its own line under the name ("an" / "aus" if null). */
    struct Hold
    {
        std::function<void()> press, release;
        std::function<juce::String()> stateText;
    };

    /** The chord keyboard's chord ("Externe Chords"). */
    struct ExternalChord
    {
        bool used = false;               ///< the harmony source is Externe Chords
        juce::String symbol;             ///< empty: none yet
        juce::String state;              ///< how the keyboard is connected, in words
        bool problem = false;
        juce::String autoScale;          ///< 2.4: with Auto-Scale the key found ("D-Dur, 82 %" with a middle dot), else empty
    };

    /** The device as the driver reports it (message thread). */
    struct Driver
    {
        bool   running = false;
        double sampleRate = 0.0;
        int    inputLatency = -1, outputLatency = -1;   ///< samples, -1 = unknown
        int    xruns = -1;                              ///< the driver's own count, -1 = unknown
    };

    /** The DSP latency of VioLogic itself (not the driver's), in ms. */
    struct DspLatency
    {
        float detectionMs = 0.0f;        ///< from a note's start to its MIDI note-on, about
        float harmonizerMs = 0.0f;       ///< the audio harmonizer's own delay (its earliest voice)
        float harmonizerMaxMs = 0.0f;    ///< 2.2: ... its latest voice (ensemble decoupling: 8..22 ms at 1)
    };

    /** An estimate from the settings and the played note (the same numbers the engine uses:
        window and confirmation of the pitch detection, the harmonizer's read margin). */
    static DspLatency dspLatency (const vm::Settings&, float note, double sampleRate);

    PerformanceView();
    ~PerformanceView() override;

    void setSwitches (std::vector<Switch>);
    /** 2.3: after setSwitches, for the switch with this name. */
    void setHold (const juce::String& name, Hold);
    /** Reads the switches' states again (after a change from anywhere). */
    void refreshSwitches();

    /** 30 times a second: what the live display gets, and the settings. */
    void update (const LiveFrame&, const vm::Settings&, const ExternalChord&);
    /** About 10 times a second: the load and the driver's figures. */
    void measure (const AudioHost::Load&, const Driver&, bool cameraOn, double cameraSec = 0.0);   ///< 2.2: CameraTracker::cpuSeconds()

    /** "Zur Hauptansicht". */
    std::function<void()> onClose;

    /** 2.4: the intonation display under the note (its switch and reference come from the main
        window, which also takes its click menu's choices: intonation().onShown / onReference). */
    void setIntonation (bool shown, vm::Intonation::Reference);
    IntonationMeter& intonation() noexcept   { return tuneMeter; }

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kSwitchColumns = 5;

private:
    class BigSwitch;
    struct SystemLoad;

    struct Areas
    {
        juce::Rectangle<int> note, played, external, switches, cpu, latency;
        juce::Rectangle<int> tune;   // 2.4: the intonation display (switched off: the note's detail line)
    };
    Areas areas() const;

    void paintNote (juce::Graphics&, juce::Rectangle<int>);
    void paintPlayed (juce::Graphics&, juce::Rectangle<int>);
    void paintExternal (juce::Graphics&, juce::Rectangle<int>);
    void paintCpu (juce::Graphics&, juce::Rectangle<int>);
    void paintLatency (juce::Graphics&, juce::Rectangle<int>);

    std::vector<std::unique_ptr<BigSwitch>> switches;
    juce::TextButton closeButton;
    IntonationMeter tuneMeter;   // 2.4

    // what is shown
    LiveFrame frame;
    vm::Settings engine;
    ExternalChord external;
    float shownCents = 0.0f;

    // the figures (percent of one processor core, -1 = unknown)
    std::unique_ptr<SystemLoad> system;
    AudioHost::Load lastLoad;
    double lastLoadWall = 0.0;
    bool   hasLoad = false;
    float  ownCpu = -1.0f, othersCpu = -1.0f, trackingCpu = -1.0f, harmonizerCpu = -1.0f, restCpu = -1.0f;
    float  peakLoad = -1.0f;
    float  cameraCpu = -1.0f;      // 2.2: the camera's queue
    double lastCameraSec = 0.0;
    unsigned dropouts = 0;
    Driver driver;
    bool   camera = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PerformanceView)
};
