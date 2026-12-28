// The main window: the emblem and the presets across the top, the live display below them,
// the settings in columns (in the order the signal takes), one status line at
// the bottom.
//
// Adding a control: create it in the constructor, add it to a column with
// addItem(), read and write it in pushSettings() / applySettingsToControls().
// The layout follows by itself. An engine setting is stored (settings file and
// presets) by one line in core/SettingsText.cpp; to make it controllable by MIDI
// as well, add one entry in Params.cpp.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "AudioHost.h"
#include "AudioPanel.h"
#include "AutoScalePanel.h"   // 2.4
#include "CalibrationSession.h"
#include "CalibrationWizard.h"
#include "CameraSettings.h"
#include "CameraTracker.h"
#include "ChordInput.h"
#include "ChordPanel.h"
#include "FreezeBadge.h"
#include "IntonationView.h"   // 2.4
#include "MidiRemote.h"
#include "PadHud.h"
#include "PerformanceView.h"
#include "PresetBar.h"
#include "PresetStore.h"
#include "ProfileBar.h"
#include "ProfileStore.h"
#include "SettingsStore.h"
#include "SplashOverlay.h"
#include "TrackingPanel.h"
#include "UpdateManager.h"
#include "VoicingPanel.h"
#include "Widgets.h"
#include "WindowLayout.h"

#include "ChordFreeze.h"   // 2.3

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class CameraPanel;

/** UTF-8 text literal to juce::String (the sources contain German text). */
inline juce::String U (const char* utf8) { return juce::String::fromUTF8 (utf8); }

/** Two controls in one row: one of them with a fixed width. */
class SplitRow final : public juce::Component
{
public:
    void set (juce::Component& leftControl, juce::Component& rightControl, int fixedWidth, bool fixedIsRight = false)
    {
        left = &leftControl;
        right = &rightControl;
        width = fixedWidth;
        rightFixed = fixedIsRight;
        addAndMakeVisible (leftControl);
        addAndMakeVisible (rightControl);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (left == nullptr || right == nullptr)
            return;

        if (rightFixed)
        {
            right->setBounds (r.removeFromRight (width));
            r.removeFromRight (6);
            left->setBounds (r);
        }
        else
        {
            left->setBounds (r.removeFromLeft (width));
            r.removeFromLeft (6);
            right->setBounds (r);
        }
    }

private:
    juce::Component* left = nullptr;
    juce::Component* right = nullptr;
    int width = 60;
    bool rightFixed = false;
};

/** Two controls in one slot, one of them shown (2.1: "Harmonie-Modus" with Feste Tonart or
    with Externe Chords). */
class SwapRow final : public juce::Component
{
public:
    void set (juce::Component& firstControl, juce::Component& secondControl)
    {
        first = &firstControl;
        second = &secondControl;
        addChildComponent (firstControl);
        addChildComponent (secondControl);
        show (shown);
    }

    void show (int index)
    {
        shown = index;
        if (first != nullptr)  first->setVisible (index == 0);
        if (second != nullptr) second->setVisible (index == 1);
    }

    int shownIndex() const noexcept   { return shown; }

    void resized() override
    {
        if (first != nullptr)  first->setBounds (getLocalBounds());
        if (second != nullptr) second->setBounds (getLocalBounds());
    }

private:
    juce::Component* first = nullptr;
    juce::Component* second = nullptr;
    int shown = 0;
};

// 2.2: the names over a SplitRow whose right control has a fixed width ("Saiten" | "Tiefster Ton").
// The right name is a label of its own, so it can be dimmed alone and the layout check measures it.
class PairName final : public juce::Label
{
public:
    PairName()
    {
        second.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (second);
    }

    /** Call after the label is set up: the right name takes its font, colour and the right width. */
    void setSecond (const juce::String& text, int rightWidth)
    {
        width = rightWidth;
        textColour = findColour (juce::Label::textColourId);
        second.setText (text, juce::dontSendNotification);
        second.setFont (getFont());
        second.setColour (juce::Label::textColourId, textColour);
        second.setJustificationType (juce::Justification::centredLeft);
        second.setBorderSize ({ 0, 0, 0, 0 });
        setBorderSize ({ 0, 0, 0, rightWidth + 6 });   // the left name ends where the gap of the row begins
        resized();
    }

    void setSecondAlpha (float alpha)   { second.setAlpha (alpha); }
    void setFirstAlpha (float alpha)    { setColour (juce::Label::textColourId, textColour.withMultipliedAlpha (alpha)); }

    void resized() override
    {
        juce::Label::resized();
        second.setBounds (getLocalBounds().removeFromRight (width));
    }

private:
    juce::Label second;
    juce::Colour textColour;
    int width = 80;
};

class MainComponent final : public juce::Component,
                            private juce::Timer,
                            private juce::ChangeListener,
                            private CalibrationHost          // the calibration wizard's access to the app (2.1)
{
public:
    struct Options
    {
        bool openAudio = true;          ///< false: no audio input, no MIDI ports (layout checks)
        bool demo = false;              ///< play a built-in melody into the displays
        bool showSettingsAtStart = false;
        int  settingsPage = 0;          ///< page of the settings window opened at start
        bool showVoicingAtStart = false; ///< open the free-voicing panel (layout checks)
        int  showPanelAtStart = 0;       ///< 1: tracking filters, 2: audio harmonizer, 3: camera, 4-6: calibration intro, step, result (layout checks)
        int  showMenuAtStart = 0;        ///< 1: open the list of scales, 2: the list of voicings (layout checks)
        juce::String notice;            ///< shown in the status line at start

        // 2.1, layout checks
        juce::File settingsFolder;       ///< not empty: the settings file and the presets live here, not in the user's folder
        bool dock = false;               ///< in fullscreen the camera panel is docked (--dock)
        int  page = 0;                   ///< paged fullscreen columns: the page shown first (--page)
        int  cameraTab = -1;             ///< the camera window opens on this tab (--camera-tab), -1 = the stored one
    };

    explicit MainComponent (const Options&);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    /** Window position, so the window opens where it was left. */
    bool savedWindowPosition (juce::Point<int>& topLeft) const;
    void rememberWindowPosition (juce::Point<int> topLeft);

    // --- 2.1: fullscreen, through WindowRoot (it computes the plan and the transform)
    /** Before every plan: the window is in fullscreen (or not). On a change this decides the dock
        and moves the camera panel. */
    void prepareFullscreen (bool fullscreen);
    /** The camera panel should be docked in fullscreen. */
    bool wantsDock() const noexcept;
    /** The plan to lay out from; the bounds are WindowRoot's to set. */
    void setPlan (const layout::Plan&);
    const layout::Plan& currentPlan() const noexcept   { return plan; }

    /** Into or out of fullscreen (the button, Ctrl + Cmd + F, ESC, the start-up restore). */
    void setFullscreen (bool on);
    /** Ctrl + Cmd + F. */
    static bool isFullscreenKey (const juce::KeyPress&);

    /** "--selftest" (2.1): the calibration's host on a main view whose settings and presets live in a
        temporary folder - a draft never reaches the disk, "Speichern" writes the after values into
        the file and the profile (critique 2.7), the presets get the sound and get it back, and the
        calibrated MIDI params are locked (critique 2.15). Empty if all pass, else one line per failure. */
    static juce::StringArray calibrationSelfTest();

    /** "--selftest" (2.2): the camera assignments in the Sound-Presets on a main view in a temporary
        folder - a preset brings its own, a 2.1 preset keeps the live ones, a changed gesture marks
        the preset as changed, saving writes the current ones. Empty if all pass, else one line per failure. */
    static juce::StringArray presetCameraSelfTest();

    /** "--selftest" (2.6): pedal mappings and the Hold / Step selector, without MIDI hardware. */
    static juce::StringArray freezeSelfTest (const juce::File& folder);

private:
    struct Item
    {
        juce::Label* name = nullptr;
        juce::Label* value = nullptr;     ///< shown right-aligned next to the name, may be null
        juce::Component* control = nullptr;
    };

    struct Column
    {
        juce::String title;
        std::vector<Item> items;
        juce::Rectangle<int> bounds;
    };

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    void addColumn (const juce::String& title);
    void addItem (juce::Label& name, juce::Component& control, juce::Label* value = nullptr);
    void setupName (juce::Label&, const juce::String& text);
    void setupValue (juce::Label&);
    void setupSlider (juce::Slider&, double low, double high, double step);
    void setupBox (juce::ComboBox&, const juce::String& tooltip);
    void setupSegments (juce::TextButton* buttons, ButtonRow& row, int radioGroup,
                        const juce::StringArray& names, const juce::StringArray& tips);
    void setupLatch (juce::TextButton&, const juce::String& text, const juce::String& tooltip);
    static int selectedSegment (const juce::TextButton* buttons, int count);

    // the window's parts, top to bottom (resized() and paint() run through them)
    void layoutHeader (juce::Rectangle<int>);
    void layoutStatus (juce::Rectangle<int>);
    void layoutDock();
    void layoutDisplay (juce::Rectangle<int>);
    void placeOverlays();       // the pad display and the freeze badge over the display (they follow the camera)
    void layoutColumns (juce::Rectangle<int>);
    void paintHeader (juce::Graphics&);
    void paintColumns (juce::Graphics&);
    void paintStatus (juce::Graphics&);

    /** A callout pointing at a control: on the desktop while the window is a window (2.0, it may
        reach beyond it); every callout of the main window opens through here. */
    void launchCallout (std::unique_ptr<juce::Component> content, juce::Component& anchor);

    void applySettingsToControls();
    void applyIntonation();     // 2.4: the intonation display's switch and reference from the settings
    void pushSettings();        // controls -> engine and settings file
    void saveSettings();        // the only way to disk: every save of the settings file goes through here
    AppSettings forDisk() const;      // what is written: the settings (a calibration draft never, 2.1)
    float diskDeadZone() const;       // the camera dead zone as it is written
    void updateValueLabels();
    void refreshVoicingLabel(); // "Enger Dreiklang FV" while the voices differ from the preset's
    void initialiseAudio();     // audio in, MIDI ports, update check: after the window (and the start animation) is up
    void setMode (int index);
    void remoteControl (int paramIndex, bool isNote, int value);
    std::optional<double> feedbackState (int paramIndex) const;   // 2.2: what the MIDI status feedback sends (MidiRemote::stateOf)
    void allNotesOff();
    void showSettings();
    void showVoicingPanel();
    void showTrackingPanel();
    void showChordPanel();                  // the "..." of Harmonie-Quelle (2.1)
    ChordPanel::Values chordPanelValues() const;
    void showChord (const AudioHost::Meters&, LiveFrame&);   // the chord in force: value label, display, open callout
    // 2.4: Auto-Scale, the "..." of Harmonie-Quelle while it is chosen; the key found as the value label
    void showAutoScalePanel();
    AutoScalePanel::Values autoScalePanelValues() const;
    juce::String showAutoScale (const AudioHost::Meters&);   // the value text; updates the open callout
    void toggleScaleLock();
    void showAudioPanel (AudioPanel::Page pageToShow = AudioPanel::Page::sound);
    static AudioPanel* audioPanelIn (juce::Component* dialogContent);   // 2.4: directly or in its fit holder
    float audioPanelFit() const;
    AudioPanel::Values audioPanelValues() const;
    void showCamera();
    CameraPanel& ensureCameraPanel();          // the one instance, with its callbacks (window or dock)
    void dockCameraPanel();                    // fullscreen: the panel moves from its window into this component
    void undockCameraPanel (bool toWindow);    // ...and back into a window, or it ends
    void showDock (bool show);                 // "Kamera" and the panel's x in fullscreen (the camera keeps running)
    void replan();                             // WindowRoot computes the plan again (the dock was shown or hidden)
    void showPage (int index);                 // paged fullscreen columns: 0 or 1
    juce::String audioOutputInfo (bool& isProblem) const;
    // --- 2.1: the harmonizer output (device and channel pair, chosen in the harmonizer window)
    void applyHarmonizerOutput (const juce::String& device, int pair);   // the user's choice: stored, opened now
    void reconcileAudio();                     // the wanted input and output against what is there and open
    void protectMonitor();                     // selected or open BlackHole: direct monitor off
    void reconcileLater();                     // after a change message of the device manager (async, once)
    AudioPanel::Output harmonizerOutput() const;   // what the harmonizer window shows
    void refreshAudioPanelOutput();
    int  outputChannelCount (const juce::String& device) const;   // 0 = unknown
    void prepareAudioState (juce::XmlElement& state);   // before the first open: a missing output is not opened
    void askApplySoundToAllPresets();          // "Auf alle Presets anwenden ..." of the harmonizer window
    void useSmallBuffer();
    void applyLowestLatency();
    vm::Settings hostSettings() const;   // what the engine gets: the settings plus what the camera adds
    void applyCameraSettings (const CameraSettings&);
    void updateCameraStatus();
    void cameraStateChanged();
    void cameraFrame (const juce::Image& preview, const cam::Pose&);
    void cameraAction (int action);
    void cameraZero (bool centre);           // 2.1: "Nullpunkt setzen" / "Totzone mittig setzen" (button, MIDI, keys N / M)
    bool cameraShortcut (const juce::KeyPress&);   // N, M; true if used
    void cameraFlick (cam::PadTracker::Flick);    // the scroll flick: Chord Freeze on (up) or off (down)
    // --- 2.3: Chord Freeze with two modes on "Harmonie halten", from every source
    void chordFreezePress();
    void chordFreezeRelease();
    void chordFreezeTap();                     // a nod of the head: press and release
    void chordFreezeStepMode (bool on);        // select Hold or Step
    void refreshFreezeButton();
    juce::String freezeStateText() const;      // the performance view's line under "Harmonie halten"
    // --- 2.3: MIDI an/aus (both MIDI outputs) and own voicings
    bool midiOutputsOn() const;
    void setMidiOutputs (bool on);
    void rebuildVoicingMenu();
    bool voicingMenuCommand();                 // an own voicing or a command chosen in the menu: true if handled
    int  currentOwnVoicing() const;            // the own voicing the settings play now, or -1
    void selectOwnVoicing (int index, bool openPanel);
    void askSaveOwnVoicing();
    void askRenameOwnVoicing();
    void askDeleteOwnVoicing();
    void storeOwnVoicings();
    CameraTracker::Tracking trackingFor (const CameraSettings&) const;
    void sendPadValue (int slot, int target, int value);
    static juce::String padTargetName (int target);
    void refreshUpdateButton();
    AudioHost::Meters demoMeters();
    void updateStatus (const AudioHost::Meters&);

    // --- 2.1: instrument profiles (the detection values of one violin; presets leave them alone)
    void applyProfileValues (const vm::ProfileValues&);   // engine, camera dead zone, controls, open windows; saves
    void selectProfile (int id);       // nothing while calibrating or when it is already the active one
    void stepProfile (int delta);      // MIDI triggers, with a notice
    void createProfile (const juce::String& name, bool factoryValues);
    void renameProfile (int id, const juce::String& name);
    void removeProfile (int id);
    void adoptOutsideValues();         // the values another version wrote into the plain keys
    void refreshProfileBar();
    /** A line in the status line for a while (after the problems, before the update text). Asked
        for during the start animation, it counts from the animation's end. */
    void showNotice (const juce::String& text, int seconds = 6);

    // --- 2.1: the automatic calibration ("Einmessen")
    class CalibrationWindow;                       // a DialogWindow whose close button and ESC ask the session
    void showCalibration (int demo = -1);          // -1 a real run; 0/1/2 = CalibrationSession::Demo (layout checks)
    void closeCalibration();
    void setLiveDeadZone (float);                  // the camera dead zone live, not saved (a draft)
    void refreshPresetImage();                     // presetImage from the preset file, and the modified mark
    void applyPresetCamera (const juce::var&);     // 2.2: a Sound-Preset's camera assignments (void: the live ones stay)
    bool presetChanged() const;                    // 2.2: the settings or the camera assignments differ from the preset

    // CalibrationHost
    const vm::Settings& savedEngine() const override   { return settings.engine; }
    float savedDeadZone() const override                { return cameraSettings.pad.deadZone; }
    bool  cameraDelivering() const override             { return cameraSettings.enabled && cameraHasPicture; }
    juce::String profileName() const override;
    int   presetSlot() const override                   { return presetBar->currentSlot(); }
    juce::String presetLabel() const override;
    AudioHost& audio() override                         { return host; }
    juce::String audioDescription() const override;
    int   calibrationMode() const override              { return settings.calibrationMode; }
    void  setCalibrationMode (int) override;
    juce::String lastCalibration() const override      { return settings.lastCalibration; }
    void  setLastCalibration (const juce::String&) override;
    void  setCalibrating (bool) override;
    void  showDraft (const vm::calib::DetectionValues&, const vm::calib::SoundValues&) override;
    void  endDraft() override;
    void  commitDraft() override;
    bool  saveDetection (const vm::calib::DetectionValues&) override;
    bool  saveSound (const vm::calib::SoundValues&) override;
    bool  applySoundToAllPresets (const vm::calib::SoundValues&, int measuredVoices, PresetUndo&) override;
    bool  undoPresets (const PresetUndo&) override;

    juce::ApplicationProperties appProperties;
    std::unique_ptr<juce::PropertiesFile> ownSettingsFile;   // Options::settingsFolder (layout checks); else appProperties
    std::unique_ptr<SettingsStore> store;
    AppSettings settings;

    AudioHost host;
    juce::AudioDeviceManager deviceManager;
    MidiRemote remote;
    ChordInput chordInput { host };   // the chord keyboard (2.1, Externe Chords)
    UpdateManager updates;
    juce::TooltipWindow tooltips { this, 700 };
    juce::Component::SafePointer<juce::DialogWindow> settingsDialog;

    // presets
    std::unique_ptr<PresetStore> presets;
    std::unique_ptr<PresetBar> presetBar;
    juce::String presetImage;        // the settings as the current preset holds them
    juce::String presetCameraImage;  // 2.2: and its camera assignments (the live ones for a preset without)
    juce::TextButton calibrateButton, audioButton, cameraButton;   // at the right of the presets

    // the calibration (2.1): alive while its window is open
    std::unique_ptr<CalibrationSession> calibration;
    juce::Component::SafePointer<juce::DialogWindow> calibrationDialog;
    std::optional<vm::Settings> draftSaved;        // the saved engine while a draft is shown (critique 2.7)
    float draftSavedDeadZone = 0.06f;
    bool  calibrationOpenedOutput = false;         // 2.2: the default output was opened only for the calibration's sound examples
    bool  calibrating = false;                     // the wizard is open: presets, profiles and the calibrated params are locked

    // camera control: the violin scroll as a two-axis pad, and head gestures
    CameraTracker camera;
    CameraSettings cameraSettings;
    cam::PadTracker pad;
    cam::GestureDetector gestures;
    std::unique_ptr<CameraPanel> cameraPanel;   // alive while the camera control is shown; the window only shows it
    juce::Component::SafePointer<juce::DialogWindow> cameraDialog;
    bool  movingPanel = false;       // the panel changes place (window <-> main window): closing its window does not end it
    bool  fullscreenNow = false;     // prepareFullscreen's state
    bool  dockWanted = false;        // fullscreen: the camera panel is docked at the right
    bool  cameraBackToWindow = false;   // the camera window was open when fullscreen began: it opens again after
    juce::Point<int> windowPosBeforeFullscreen;   // the window's place before our fullscreen (2.1.1)
    bool hasWindowPosBeforeFullscreen = false;
    juce::Point<int> cameraWindowPos;   // where the camera window was last (this session)
    bool  hasCameraWindowPos = false;
    float cameraMix = 1.0f;          // 0..1 from an axis of the pad, for the target "Harmonie-Mix"
    int   padSent[AudioHost::kControllerSlots] = { -1, -1 };   // the last value each axis sent, -1 = none yet
    bool  cameraHasPicture = false;  // a frame arrived since the camera was switched on
    double lastGestureSec = -1.0;    // the time of the last frame the head gestures saw (they run at 2.0's rate)
    int   bowChangesSeen = 0;        // the camera's changes of bow since it was switched on (pose.bow.changes)
    unsigned bowStrokesNow = 0, bowStrokesAtStart = 0;   // the audio's new strokes (cumulative meter), and where they stood at switch-on

    /** Keys in the camera's own window (N, M, Ctrl + Cmd + F): its controls never take the focus,
        so the window gets them. */
    struct ShortcutKeys final : public juce::KeyListener
    {
        std::function<bool (const juce::KeyPress&)> onKey;
        bool keyPressed (const juce::KeyPress& key, juce::Component*) override   { return onKey != nullptr && onKey (key); }
    };
    ShortcutKeys cameraKeys;

    juce::Component::SafePointer<juce::DialogWindow> audioDialog;   // the audio harmonizer's window
    juce::Component::SafePointer<VoicingPanel> voicingPanel;        // the open voicing matrix, if any
    juce::Component::SafePointer<SmartVoicingPanel> smartPanel;
    int voicingPanelType = -1;                                      // ...and the voicing it was opened for
    juce::Component::SafePointer<TrackingPanel> trackingPanel;      // the open tracking filter callout, if any

    LiveDisplay display;
    IconButton fullscreenButton;     // header right (2.1)
    PadHud padHud;                   // over the display while the pad moves values
    FreezeBadge freezeBadge;         // over the display while the harmony is frozen (2.1)
    IntonationMeter tuneMeter;       // 2.4: over the display's tuning band, under the note
    juce::TextButton masterButton;   // these three sit on the display, under the note
    juce::TextButton freezeSoloButton, freezeHarmonyButton, freezeModeButton;
    // 2.3
    juce::TextButton midiButton;     // "MIDI an/aus" beside the master switch
    double freezeStateAtPress = 0.0; // the MIDI status of the button while it is down (feedbackState)
    vm::ChordFreeze pedalFreeze;    // a MIDI release never rearms the mouse or vice versa
    MidiRemote::Binding freezeSwitchFrom;   // 2.3: the binding that state came from (another one starts afresh)
    vm::ChordFreeze chordFreeze;     // the two modes of "Harmonie halten"
    struct PressListener;            // the freeze button's press and release
    std::unique_ptr<PressListener> freezePressListener;
    std::vector<OwnVoicing> ownVoicings;   // "Eigene Voicings", app-wide (settings file)
    int selectedOwn = -1;                  // the own voicing chosen last (currentOwnVoicing)
    bool displaySkipped = false;           // frames not pushed to the display (window minimised)

    // input
    ProfileStore profiles;           // the instrument profiles (2.1), stored in the settings file
    ProfileBar profileBar;
    juce::Label profileTitle;     // "Instrument", the name above the profile bar
    std::optional<vm::ProfileValues> outsideValues;   // what another version left in the plain keys (the profile won)
    juce::String outsideVersion;
    LevelMeter levelMeter;
    juce::Label meterName, meterValue, gainName, gainValue, gateName, gateValue, gateOffName, gateOffValue;
    juce::Slider gainSlider, gateSlider, gateOffSlider;

    // detection
    juce::Label responseName, lowestName, tuningName, tuningValue, octaveName, articulationName;
    juce::TextButton responseButtons[4], articulationButtons[3];   // 2.3: response has "Ganz sicher"
    ButtonRow responseRow, articulationRow;
    juce::ComboBox lowestBox;
    juce::Slider tuningSlider;
    juce::TextButton octaveButton;

    // pitch
    juce::Label modeName, bendRangeName, smoothingName, smoothingValue, hallName, artifactName;
    juce::TextButton modeButtons[3];
    ButtonRow modeRow;
    juce::ComboBox bendRangeBox;
    juce::Slider smoothingSlider;
    juce::TextButton hallButton, artifactButton;

    // key
    juce::Label keyName, filterName, holdName;
    juce::ComboBox rootBox, scaleBox;
    SplitRow keyRow;
    juce::TextButton filterButtons[2], holdButtons[2];
    ButtonRow filterRow, holdRow;
    // 2.1: where the harmony comes from, and the pentatonic filter
    juce::Label sourceName, sourceValue, pentaName;
    juce::ComboBox sourceBox;
    juce::TextButton sourceMoreButton, pentaButtons[2];
    SplitRow sourceRow;
    ButtonRow pentaRow;
    juce::Component::SafePointer<ChordPanel> chordPanel;   // the open chord callout, if any
    bool chordLearning = false;      // "Lernen" waits for a key of the chord keyboard
    // 2.4: Auto-Scale's callout, and a click on the key found (the value of Harmonie-Quelle) locks it
    juce::Component::SafePointer<AutoScalePanel> autoScalePanel;
    struct ClickTarget final : juce::MouseListener
    {
        std::function<void()> onClick;
        void mouseUp (const juce::MouseEvent& e) override   { if (onClick && e.mouseWasClicked()) onClick(); }
    };
    ClickTarget sourceValueClick;

    // harmony
    juce::Label triadName, voicingName, harmonyModeName, triadChannelName, offsetName, offsetValue;
    juce::Slider offsetSlider;
    juce::TextButton triadButtons[2], harmonyModeButtons[2], voicingEditButton;
    ButtonRow triadRow, harmonyModeRow;
    juce::ComboBox voicingBox, triadChannelBox;
    SplitRow voicingRow;
    juce::ComboBox chordModeBox;     // 2.1: Harmonie-Modus with Externe Chords
    SwapRow harmonyModeSlot;         // ...in place of Diatonisch | Chromatisch

    // MIDI
    juce::Label channelName, dynamicsName, targetName, dynSmoothingName, dynSmoothingValue, velocityName, velocityValue;
    SwapRow dynamicsSlot;   // 2.3: Dynamik-Glättung | Anschlagstärke in one slot
    juce::ComboBox channelBox, dynamicsBox, targetBox;
    juce::Slider dynSmoothingSlider, velocitySlider;

    // 2.2: Saiten | Tiefster Ton, Harmonie | Grundton, Glissando-Sperre | Double (Beta), MIDI-Kanal | Harmonie-Kanal
    juce::TextButton stringsButtons[4], rootButtons[2], glissButtons[2], doubleButtons[2];
    ButtonRow stringsRow, rootRow, glissRow, doubleRow;
    SplitRow stringsLowestRow, harmonyRootRow, glissDoubleRow, channelsRow;
    PairName stringsName, harmonyRootName, glissDoubleName, channelsName;
    juce::String octaveTip;          // the tooltip of the tracking filter button while it is not locked
    juce::Label doubleChannelName;   // 2.3: Double-String: the second note's channel
    juce::ComboBox doubleChannelBox;

    // status line
    juce::TextButton settingsButton, updateButton, panicButton;
    juce::TextButton diagnosisButton;   // 2.3: "Diagnose speichern ..." (the last 10 minutes)
    juce::String statusText;
    bool statusIsProblem = false;
    juce::String noticeText;         // showNotice(): shown until noticeUntil (ms counter), 0 = not yet started
    juce::uint32 noticeUntil = 0;
    int noticeSeconds = 0;
    bool splashDone = false;         // the start animation has ended

    std::vector<Column> columns;
    ButtonRow pageRow;               // paged fullscreen columns: the switch between the two halves
    juce::TextButton pageButtons[2];
    int page = 0;                    // the half shown, for the session
    layout::Plan plan;               // the window, or fullscreen (2.1, WindowRoot)
    juce::Rectangle<int> dockArea;   // where a docked camera panel goes (fullscreen, 2.1); empty in the window
    int displayBottom = 0;           // the hairline under the live display

    std::unique_ptr<SplashOverlay> splash;   // the start animation, until audio and MIDI are up

    // --- 2.2: the performance view over the main window (header button, MIDI action, ESC)
    void showPerformance (bool show);
    void setupPerformance();                           // its switches, wired to the MIDI control's paths
    void updatePerformance (const AudioHost::Meters&, const LiveFrame&);
    bool gestureOn (bool nod) const;                   // a head gesture of the camera is switched on
    PerformanceView performance;
    IconButton performanceButton;                    // header, left of the fullscreen button
    int performanceTicks = 0;

    Options options;
    juce::String wantedInput;        // the audio input the user chose (in the settings window), not JUCE's fallback
    bool reconcileQueued = false, reconciling = false;
    bool harmonizerWasOn = false;    // pushSettings(): the harmonizer was switched on since the last push
    juce::String lastReconcile;      // the decision applied last and the devices it was made for: not again
    juce::String audioInitError, outputError;
    bool midiPortOk = false, loading = false, audioReady = false;
    int silentTicks = 0, clipTicks = 0;
    // 2.2: UI rates - ticks of the main timer, and whether the camera makes its preview picture
    unsigned uiTicks = 0;
    bool cameraPreviewOn = true;
    int lastBufferSize = 0;          // to notice a change made in the settings window
    float lastLevelDb = -120.0f;
    double demoTime = 0.0;
    unsigned int demoMessages = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
