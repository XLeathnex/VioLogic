// One run of the automatic calibration (2.1, "Einmessen"): the state machine
// behind the wizard, the capture thread that cuts the input into takes, and the
// analysis and export jobs.
//
//     intro -> silence -> take(i) <-> stepDone -> ... -> analysing -> result (A/B) -> saved
//
// "Abbrechen" from any state ends the draft, stops the capture and frees the
// takes; nothing is written before "Speichern". Everything the session needs
// from the app goes through CalibrationHost (implemented by MainComponent).
//
// Message thread, apart from the capture thread inside.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "AudioHost.h"
#include "Calibration.h"
#include "CalibrationReport.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/** The values "Auf alle Presets anwenden" replaced, per preset, for "Zuruecksetzen". */
struct PresetUndo
{
    struct Entry
    {
        int slot = 0;
        juce::NamedValueSet previous;   ///< PresetStore::patch's `previous`
    };

    std::vector<Entry> entries;
    bool empty() const noexcept   { return entries.empty(); }
};

/** What the calibration needs from the app. MainComponent implements it. */
class CalibrationHost
{
public:
    virtual ~CalibrationHost() = default;

    // --- what the wizard starts from
    virtual const vm::Settings& savedEngine() const = 0;   ///< the engine settings as saved (= live; the wizard is modal)
    virtual float savedDeadZone() const = 0;
    virtual bool  cameraDelivering() const = 0;            ///< switched on and frames arriving
    virtual juce::String profileName() const = 0;          ///< the active instrument profile
    virtual int   presetSlot() const = 0;                  ///< 0 = none loaded
    virtual juce::String presetLabel() const = 0;          ///< "003 - Ballade" (with an en dash)
    virtual AudioHost& audio() = 0;
    virtual juce::String audioDescription() const = 0;     ///< device, input channel, rate, buffer, output device

    // --- remembered by the app (AppSettings::calibrationMode, lastCalibration)
    virtual int  calibrationMode() const = 0;              ///< 0 Normalmodus, 1 Profimodus
    virtual void setCalibrationMode (int) = 0;
    virtual juce::String lastCalibration() const = 0;      ///< JSON of the last saved calibration, empty = none
    virtual void setLastCalibration (const juce::String& json) = 0;

    // --- while the wizard is open
    /** Blocks MIDI program changes, the calibrated remote params, preset and profile changes by
        MIDI and camera. */
    virtual void setCalibrating (bool) = 0;
    /** Live, never to disk: the engine, the controls and an open or docked camera panel
        (CameraPanel::setDeadZone) show these values; saveSettings() keeps writing the saved ones. */
    virtual void showDraft (const vm::calib::DetectionValues&, const vm::calib::SoundValues&) = 0;
    /** The live values back to the saved ones. */
    virtual void endDraft() = 0;
    /** The live state (the draft shown) becomes the saved one: the first step of "Speichern",
        before the presets, saveDetection and saveSound (critique 2.7). */
    virtual void commitDraft() = 0;

    // --- saving (message thread); each returns false and leaves everything as it was on failure
    /** Into the active profile (2.2: with the level per string) and the settings file (old keys). */
    virtual bool saveDetection (const vm::calib::DetectionValues&) = 0;
    /** The current preset (PresetStore::patch; 2.2: not the level per string, the Geigen-Preset keeps
        it) and the settings file. */
    virtual bool saveSound (const vm::calib::SoundValues&) = 0;
    /** Every preset (critique 2.11): with `measuredVoices` > 0 the level is adapted to each preset's
        voice count and clamped to -24 .. +6; with 0 the values are copied as they are (the
        harmonizer window). The old values go into `undo`. */
    virtual bool applySoundToAllPresets (const vm::calib::SoundValues&, int measuredVoices, PresetUndo& undo) = 0;
    virtual bool undoPresets (const PresetUndo&) = 0;
};

class CalibrationSession final
{
public:
    enum class State { intro, silence, take, stepDone, analysing, result, saved, closed };
    enum class Mode { normal = 0, professional = 1 };
    enum class TakeState { open, current, done, skipped };
    /** Canned pages for the layout checks (--show-calibration, -step, -result). */
    enum class Demo { intro, step, result };

    explicit CalibrationSession (CalibrationHost&);
    /** Disarms the capture, joins the threads, cancels the analysis and ends the draft if nothing
        was saved. MainComponent destroys the session before the audio callback goes. */
    ~CalibrationSession();

    /** Something the wizard shows changed (state, progress, the analysis). */
    std::function<void()> onChange;
    /** The window should close: after abort(), or "Fertig" after saving. */
    std::function<void()> onClose;

    State state() const noexcept   { return current; }

    // --- intro
    void setMode (Mode);
    Mode mode() const noexcept     { return chosenMode; }
    /** 4 .. 7 strings (the intro's switch); the protocol follows. */
    void setStrings (int count);
    const vm::calib::Instrument& instrument() const noexcept   { return strings; }
    /** The count came from the factory "Tiefster Ton" (7 strings): the intro asks. */
    bool stringsFromFactoryValue() const noexcept;
    /** Why "Start" is disabled (no input, the device does not run); empty if it can start. */
    juce::String startProblem() const;
    void start();

    // --- steps
    const std::vector<vm::calib::TakeId>& protocol() const noexcept   { return takes; }
    /** Index into protocol(), -1 before the start. */
    int currentTake() const noexcept;
    TakeState takeState (int index) const noexcept;
    /** Of the current take. */
    vm::calib::Progress progress() const;
    /** The amber line under the progress: the take's hint or a device restart; empty if none. */
    juce::String hint() const;
    /** "Weiter": every string of the current step is done or skipped. */
    bool canGoOn() const noexcept;
    void next();
    void repeatCurrent();
    void skipCurrent();
    /** "Diese Saite neu aufnehmen": a take that is done, again. */
    void redo (int takeIndex);

    // --- 2.2: the sound examples (played once at the start of each step, before it records)
    /** The intro's switch "Hoerbeispiele" (on by default). */
    void setExamples (bool on);
    bool examples() const noexcept         { return examplesOn; }
    /** An example plays; the take records once it has ended. */
    bool examplePlaying() const noexcept   { return examplePending >= 0; }
    /** "Beispiel anhoeren": the current take's example again; the take then records from the start. */
    void replayExample();
    /** The current take has an example. */
    bool hasExample() const;
    /** The last step of the protocol: 7, or 8 with the Profimodus double stops. */
    int stepCount() const noexcept;

    // --- analysis
    float analysisProgress() const noexcept;    ///< 0..1
    int   analysisPhase() const noexcept;       ///< 0 detection, 1 harmonizer, 2 report

    // --- result
    /** Null until the analysis has ended. */
    const vm::calib::Result* result() const noexcept;
    /** "Vorher | Nachher": live A/B through CalibrationHost::showDraft. */
    void showSide (bool after);
    bool showingAfter() const noexcept;
    /** "Speichern" (critique 2.7 order); `allPresets`: the latch "Auf alle Presets anwenden". */
    bool save (bool allPresets);
    /** "Zuruecksetzen": before saving the same as showSide (false); after saving it reverts the save. */
    bool revert();
    bool isSaved() const noexcept;
    /** Profimodus: "Diagnose-Ordner behalten" (default off, critique 2.13). */
    void setKeepReport (bool);
    bool keepReport() const noexcept;
    /** The diagnosis folder, empty while it is not written (yet). */
    juce::String reportFolder() const;

    /** "Abbrechen" on any page before saving: the draft goes, nothing stays. */
    void abort();
    /** The window's close button and ESC: abort() before saving, "Fertig" after. */
    void close();

    // --- from the main window
    /** Once per timer tick, the snapshot MainComponent took (one takeMeters() per tick, critique 2.6). */
    void liveMeters (const AudioHost::Meters&);
    const AudioHost::Meters& meters() const noexcept   { return lastMeters; }
    /** Every camera frame while a take runs (PadTracker::lastOffset, flickHeld). */
    void cameraSample (double timeSec, bool valid, float dx, float dy, bool flick);

    // --- layout checks
    void showDemo (Demo);

private:
    friend class CalibrationWizard;   // reads the state below that the public getters do not carry

    class CaptureThread;

    /** What the message thread wants recorded: a protocol index (-1 = nothing) and a serial that
        changes with every request, so "Wiederholen" of the same take is a new request. */
    struct Request { int take = -1; int serial = 0; };
    /** A take the capture thread finished, for the message thread. */
    struct Finished { int index = -1; int serial = 0; vm::calib::Take take; };

    /** The session's 30 Hz poll; a member, so the session itself stays a plain class. */
    struct Ticker final : public juce::Timer
    {
        std::function<void()> tick;
        void timerCallback() override   { if (tick) tick(); }
    };

    // message thread
    void poll();
    void requestTake (int index);
    void requestWithExample (int index);   // 2.2
    void cancelExample();                  // 2.2
    void collectTakes();
    void followFlow();
    void dropCamera (int takeIndex);
    void startAnalysis();
    void analysisEnded();
    void startExport();
    void writeDecision (const std::string& decision);
    void showValues (bool after);
    void stopCapture();
    void shutdown (bool discard);
    void closeLater();
    int  shownStep() const noexcept;   ///< the step on the page: the current take's, else the one reached
    juce::String lastCalibrationJson (bool allPresets) const;
    vm::calib::ExportInfo exportInfo() const;
    void cannedResult();

    // capture thread
    void captureTick();
    void handleBlock (const vm::calib::BlockStamp&, const float* samples, size_t count, bool firstOfBlock);
    void beginTake (int index, int serial, bool afterRestart);
    void finishTake();
    float noiseFloorOf (const vm::calib::Take&) const;

    CalibrationHost& host;
    State current = State::intro;
    Mode chosenMode = Mode::normal;
    vm::calib::Instrument strings;
    std::vector<vm::calib::TakeId> takes;
    AudioHost::Meters lastMeters;

    // --- message thread
    Ticker ticker;
    vm::calib::detail::TakeFlow flow;
    std::vector<vm::calib::Take> recorded;             ///< per protocol index, once finished or skipped
    std::vector<vm::calib::CameraSample> camera;
    vm::Settings before;                               ///< what is saved, taken at start()
    float deadZoneBefore = 0.06f;
    bool  cameraAtStart = false;
    double lastCameraSeen = -1.0;                      ///< ms counter of the last frame with the scroll, -1 never
    bool  stringsChosen = false, started = false, calibrating = false, draftShown = false, afterShown = true;
    bool  saved = false, keep = false, appliedToAll = false, demo = false, finished = false;
    int   requestSerial = 0, serialCounter = 0;
    PresetUndo undo;
    juce::String lastCalibrationBefore, saveProblem;
    vm::calib::Progress demoProgress;
    std::shared_ptr<int> alive { std::make_shared<int> (0) };   // for closeLater()

    // --- 2.2: the sound examples (message thread)
    bool   examplesOn = true;
    int    examplePending = -1;                        ///< the take that records once the example has ended
    double exampleUntil = 0.0;                         ///< ms counter
    bool   exampleMuted = false;                       ///< 2.2: an example was due, but no output is open
    std::vector<float> exampleBuffer;                  ///< rendered here, copied by AudioHost::playOneShot

    // --- analysis and report
    std::unique_ptr<vm::calib::Inputs> inputs;
    std::unique_ptr<vm::calib::Result> analysed, finalResult;
    vm::calib::Analyzer::Control control;
    std::thread analysisThread, exportThread;
    std::atomic<bool> analysisDone { false }, exportDone { false };
    std::atomic<float> exportProgress { 0.0f };
    vm::calib::ExportInfo info;
    std::string exportPath, exportError;               // written by the export job before exportDone
    bool exportFallback = false, exportStarted = false;
    std::string decisionWanted = "pending", decisionWritten = "pending";

    // --- capture: set before the thread starts, then the capture thread's own
    AudioHost* audioHost = nullptr;
    AudioHost::Capture* rings = nullptr;
    uint32_t generation = 0;
    std::atomic<double> liveRate { 0.0 };
    std::unique_ptr<CaptureThread> captureThread;
    vm::calib::LiveCounter counter;
    vm::calib::Take recording;
    bool   isRecording = false, professionalCapture = false;
    int    recIndex = -1, recSerial = 0, activeSerial = 0;
    double doneAt = -1.0;
    long long expectedNext = -1;
    uint32_t knownDevice = 0;
    uint64_t lostAtStart = 0;
    float  captureNoise = -120.0f;
    std::vector<float> scratch, history;               // history: the last 200 ms, a ring for the preroll
    size_t historyPos = 0, historyFill = 0;
    std::vector<vm::Engine::TraceRow> hopScratch;

    // --- shared between the capture thread and the message thread
    mutable std::mutex lock;
    Request request;                                   // guarded
    std::vector<Finished> finishedTakes;               // guarded
    vm::calib::Progress shownProgress;                 // guarded
    int   progressSerial = -1;                         // guarded: the request shownProgress belongs to
    float noiseFloor = -120.0f;                        // guarded: N0 from the quiet take
    bool  deviceRestarted = false, gaps = false;       // guarded: hints for the current take

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CalibrationSession)
};
