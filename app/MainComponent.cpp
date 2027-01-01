#include "MainComponent.h"

#include "AudioPanel.h"
#include "Brand.h"
#include "Studio.h"
#include "Language.h"
#include "CameraPanel.h"
#include "Chord.h"
#include "DescribedMenu.h"
#include "Params.h"
#include "Scale.h"
#include "SettingsFields.h"
#include "SettingsPanel.h"
#include "VmpPanel.h"
#include "MidiTxPanel.h"
#include "Theme.h"
#include "TrackingPanel.h"
#include "OutputRouting.h"
#include "ProfileStore.h"
#include "Updater.h"
#include "VoicingPanel.h"
#include "WindowRoot.h"

#include <cmath>
#include <cstring>
#include <utility>

using namespace brand;

namespace
{
    constexpr int kWidth = layout::kWidth, kHeight = layout::kHeight;
    constexpr int kHeaderHeight = layout::kHeaderHeight;
    constexpr int kStatusHeight = layout::kStatusHeight;
    constexpr int kMargin = 24;
    constexpr int kTitleHeight = 18, kTitleGap = 12, kNameHeight = 16, kNameGap = 6, kControlHeight = 24, kItemGap = 12;
    constexpr int kItemsPerColumn = 5;
    constexpr int kColumnsBand = 20 + kTitleHeight + kTitleGap + kItemsPerColumn * (kNameHeight + kNameGap + kControlHeight + kItemGap);
    static_assert (kColumnsBand == layout::kColumnsBand, "the columns band of the window plan");
    static_assert (kHeaderHeight + layout::kDisplayHeight + kColumnsBand + kStatusHeight == kHeight, "the window is header, display, columns and status line");
    constexpr int kFullscreenButtonSize = 30;
    constexpr int kTimerHz = 30;
    constexpr int kMpeItem = 17;
    constexpr int kLowerZoneItem = 19, kLowerZoneYItem = 20;
    constexpr int kMidiOffItem = 18;   // 2.2: "Aus" in both channel boxes (Settings::midiMain / midiHarmony off)
    constexpr int kDoubleOnMainItem = 19;   // 2.3: "Hauptkanal" in the Double-String channel box (Settings::doubleChannel 0)
    // 2.3: the voicing menu after the types (ids 1 .. 13): its commands and the own voicings
    constexpr int kSmartVoicingItem = 89, kVoicingSaveItem = 90, kVoicingRenameItem = 91, kVoicingDeleteItem = 92;
    constexpr int kOwnVoicingFirst = 101;
    constexpr int kEmblemSize = 30, kBrandGap = 8, kBrandWidth = 104;   // the emblem and word mark at the left of the header
    constexpr float kWordMarkHeight = 17.0f;

    /** What the tracking filter callout shows for these settings. */
    TrackingPanel::Values trackingValues (const vm::Settings& e)
    {
        TrackingPanel::Values values;
        values.attackOn = e.octaveAttackGuard;
        values.attackMs = e.octaveAttackMs;
        values.sustainOn = e.octaveSustainGuard;
        values.sustainMs = e.octaveSustainMs;
        values.jumpOn = e.jumpGuard;
        values.jumpInterval = e.jumpIntervalSemis;
        values.jumpWindowMs = e.jumpWindowMs;
        values.jumpLockMs = e.jumpLockMs;
        values.bridgeMs = e.bridgeMs;
        values.freezeGraceMs = e.freezeGraceMs;
        values.bleedOn = e.bleedSuppression;   // 2.3
        values.bleedStrength = e.bleedStrength;   // 2.4
        values.bleedWindowMs = e.bleedWindowMs;
        values.bleedRetrigger = e.bleedRetrigger;
        return values;
    }

    bool sameTracking (const TrackingPanel::Values& a, const TrackingPanel::Values& b)
    {
        return a.attackOn == b.attackOn && juce::approximatelyEqual (a.attackMs, b.attackMs)
            && a.sustainOn == b.sustainOn && juce::approximatelyEqual (a.sustainMs, b.sustainMs)
            && a.jumpOn == b.jumpOn && a.jumpInterval == b.jumpInterval
            && juce::approximatelyEqual (a.jumpWindowMs, b.jumpWindowMs) && juce::approximatelyEqual (a.jumpLockMs, b.jumpLockMs)
            && juce::approximatelyEqual (a.bridgeMs, b.bridgeMs)
            && juce::approximatelyEqual (a.freezeGraceMs, b.freezeGraceMs)
            && a.bleedOn == b.bleedOn   // 2.3
            && juce::approximatelyEqual (a.bleedStrength, b.bleedStrength)   // 2.4
            && juce::approximatelyEqual (a.bleedWindowMs, b.bleedWindowMs) && a.bleedRetrigger == b.bleedRetrigger;
    }

    juce::String decimalComma (double value, int places)
    {
        return juce::String (value, places).replaceCharacter ('.', ',');
    }

    juce::String signedDb (double value)
    {
        return (value < 0.0 ? U ("\xe2\x88\x92") : juce::String()) + decimalComma (std::abs (value), 1) + " dB";
    }

    juce::String milliseconds (double value)
    {
        return juce::String (juce::roundToInt (value)) + " ms";
    }

    /** The settings a preset holds, as text: two of these compare equal exactly
        when a preset would not change anything (2.1: without the instrument profile and the
        wiring, which a preset load leaves alone). */
    juce::String image (const vm::Settings& e)
    {
        return juce::JSON::toString (fields::toVar (e, fields::Part::presetImage), true);
    }

    /** 2.2: the camera assignments a Sound-Preset holds, as text (CameraSettings::assignmentsToVar). */
    juce::String image (const CameraSettings& c)
    {
        return juce::JSON::toString (c.assignmentsToVar(), true);
    }

    /** 2.2: the live camera with a preset's assignments; a preset without them (void) leaves it as it is. */
    CameraSettings withPresetCamera (CameraSettings live, const juce::var& camera)
    {
        live.applyAssignments (camera);
        return live;
    }

    juce::String quoted (const juce::String& text)
    {
        return U ("\xe2\x80\x9e") + text + U ("\xe2\x80\x9c");
    }

    /** " Gehoert zum Geigen-Preset." after the tooltip of a profile value. */
    juce::String profileTip (const juce::String& tip)
    {
        return tip + U (" Geh\xc3\xb6rt zum Geigen-Preset.");
    }

    // 2.2: why the jump guard is locked while Double-String is on
    juce::String jumpLockedTip()
    {
        return U ("Gesperrt: Die Double-String-Erkennung (Beta) ist an, so lange ist der Sprungschutz aus. "
                  "Ausschalten stellt ihn wie im Geigen-Preset wieder her.");
    }

    // 2.2: why the harmony settings that Double-String overrides are locked (DoubleString::restrict)
    juce::String doubleStringLockedTip()
    {
        return U ("Gesperrt: Die Double-String-Erkennung (Beta) ist an. So lange erklingen als Harmonie nur Oktav-Stimmen "
                  "(\xe2\x88\x92" "24, \xe2\x88\x92" "12, +12, +24) und der gespielte Ton selbst, aus der festen Tonart; Harmonie-Modus, "
                  "Externe Chords und die anderen Voicings gelten wieder, wenn sie aus ist.");
    }

    // 2.2: why the glissando lock is locked while Double-String is on
    juce::String glissLockedTip()
    {
        return U ("Gesperrt: Die Double-String-Erkennung (Beta) ist an, so lange ist die Glissando-Sperre aus: Die Oktaven folgen "
                  "beiden T\xc3\xb6nen, MIDI und Audio. Ausschalten stellt sie wieder her.");
    }

    /** 2.2: a control locked by Double-String says why in its tooltip; unlocked it gets its own back. */
    void lockTip (juce::Component& c, bool locked, const juce::String& why = {})
    {
        if (auto* client = dynamic_cast<juce::SettableTooltipClient*> (&c))
        {
            auto& props = c.getProperties();
            if (! props.contains ("ownTip"))
                props.set ("ownTip", client->getTooltip());
            const auto own = props["ownTip"].toString();
            client->setTooltip (locked ? (why.isNotEmpty() ? why : doubleStringLockedTip()) + U ("\n\n") + own : own);
        }
    }

    struct Described { int index; const char* name; const char* description; };

    // In the order of the menu; `index` is what the engine and the files use.
    const Described kScaleMenu[] = {
        { 0,  "Dur (Ionisch)",              "Klassischer Pop, Folk, Singer-Songwriter, fr\xc3\xb6hliche Hymnen." },
        { 5,  "Nat\xc3\xbcrliches Moll (\xc3\x84olisch)", "Melancholische Balladen, Rock, Pop, dramatische St\xc3\xbc" "cke." },
        { 1,  "Dorisch",                    "Irish Folk / Celtic (Jigs, Reels, traditionelle Tunes), Folk-Rock, Modal Jazz, mystische Passagen." },
        { 4,  "Mixolydisch",                "Classic Rock, Blues-Rock, Celtic-Rock, treibende Folk-Grooves (Dur-Charakter mit kleiner Septime)." },
        { 7,  "Harmonisch Moll",            "Dramatischer Prog-Rock, Neoklassik, osteurop\xc3\xa4ischer und Balkan-Einschlag, spannungsgeladene Soli." },
        { 8,  "Melodisch Moll",             "Jazz, Fusion, moderne progressive Linien." },
        { 2,  "Phrygisch",                  "D\xc3\xbcsterer Prog-Metal, spanische und mystische Klangfarben." },
        { 9,  "Phrygisch Dominant",         "Flamenco, orientalische und mediterrane Klangfarben." },
        { 10, "Dur-Pentatonik",             "Country, Folk, eing\xc3\xa4ngige Pop-Melodien (ohne Reibungst\xc3\xb6ne)." },
        { 11, "Moll-Pentatonik",            "Blues, Rock, Solospiel \xc3\xbc" "ber fast alle Akkordfolgen." },
        { 12, "Blues-Skala",                "Blues, Classic Rock, expressive Slides und Bendings." },
        { 3,  "Lydisch",                    "Hell und schwebend (Dur mit erh\xc3\xb6hter Quarte): Filmmusik, Fusion, tr\xc3\xa4umerische Passagen." },
        { 6,  "Lokrisch",                   "Instabil und d\xc3\xbcster (verminderte Quinte): selten, f\xc3\xbcr Spannung und Metal." }
    };

    // The closed box shows the name; the steps stand in front of the description.
    // "Total Free Voicing" comes first (spec 2.0); `index` keeps the files' numbering.
    const Described kVoicingMenu[] = {
        { 12, "Total Free Voicing",     "Frei von \xe2\x88\x92" "24 bis +24 Halbt\xc3\xb6nen: bis zu 10 eigene Harmoniestimmen in der Matrix kombinieren und im Preset speichern." },
        { 0,  "Enger Dreiklang",        "1 \xe2\x80\x93 3 \xe2\x80\x93 5 \xc2\xb7 Kompakter, klassischer Chor- oder Streichersatz (diatonisch Dur/Moll je nach Tonstufe); funktioniert gut in mittleren bis hohen Lagen." },
        { 1,  "Vierklang / Septakkord", "1 \xe2\x80\x93 3 \xe2\x80\x93 5 \xe2\x80\x93 7 \xc2\xb7 Voller, jazzig-warmer 4-stimmiger Akkord (inkl. Septime); erzeugt automatisch Major-7-, Moll-7- und Dominant-7-Akkorde passend zur Tonart." },
        { 2,  "Open / Drop-2",          "1 \xe2\x80\x93 5 \xe2\x80\x93 10 \xc2\xb7 Sehr weiter, luftiger und monumentaler Klang; ideal f\xc3\xbcr schwebende Ambient-Pads und breite Synth-Teppiche ohne Frequenz-Mulm." },
        { 3,  "Power-Voicing",          "1 \xe2\x80\x93 5 \xe2\x80\x93 8 \xc2\xb7 Kraftvoll, neutral und durchsetzungsf\xc3\xa4hig ohne Dur/Moll-Festlegung; ideal f\xc3\xbcr verzerrte Sounds und Prog-Rock." },
        { 4,  "Quart-Voicing",          "1 \xe2\x80\x93 4 \xe2\x80\x93 7 \xc2\xb7 Schwebend, offen und modern (Modal Jazz / Filmscore); erzeugt geheimnisvolle, nicht-aufgel\xc3\xb6ste Spannungen." },
        { 5,  "Terz-Duett",             "1 \xe2\x80\x93 3 \xc2\xb7 Zweistimmige, warme und gesangliche Begleitung." },
        { 6,  "Sexten-Duett",           "1 \xe2\x80\x93 6 \xc2\xb7 Zweistimmige, offene, folkige und klassisch-melodische Begleitung." },
        { 7,  "Sub-Oktave",             "Oktave \xe2\x88\x92" "12 \xc2\xb7 Doppelt die Melodie eine Oktave tiefer f\xc3\xbcr ein warmes, fettes Bass-Fundament." },
        { 8,  "Doppel-Sub",             "Oktave \xe2\x88\x92" "12 / \xe2\x88\x92" "24 \xc2\xb7 Massiver, extrem tiefer Sub-Bass-Teppich \xc3\xbc" "ber zwei Oktaven nach unten." },
        { 9,  "Oktav-Klammer",          "Oktave \xe2\x88\x92" "12 / +12 \xc2\xb7 Rahmt den gespielten Ton gleichzeitig nach unten und oben ein \xe2\x80\x93 sehr breit und orchestraler Orgel-Charakter." },
        { 10, "Hohe Oktave",            "Oktave +12 \xc2\xb7 Doppelt die Melodie eine Oktave h\xc3\xb6her f\xc3\xbcr brillante Pr\xc3\xa4senz und Durchsetzungskraft." },
        { 11, "Shimmer-Oktaven",        "Oktave +12 / +24 \xc2\xb7 Glitzernde, strahlende H\xc3\xb6henstaffelung \xc3\xbc" "ber zwei Oktaven nach oben f\xc3\xbcr sph\xc3\xa4rische Leads und Pads." }
    };

    /** The voicing's name as the menu shows it. */
    juce::String voicingTitle (int index)
    {
        for (const auto& entry : kVoicingMenu)
            if (entry.index == index)
                return U (entry.name);
        return {};
    }
}

//==============================================================================
// 2.3: the press and release of "Harmonie halten" (Chord Freeze, see chordFreezePress)
struct MainComponent::PressListener final : public juce::MouseListener
{
    explicit PressListener (MainComponent& o) : owner (o) {}
    void mouseDown (const juce::MouseEvent&) override { owner.chordFreezePress(); }
    void mouseUp (const juce::MouseEvent&) override   { owner.chordFreezeRelease(); }
    MainComponent& owner;
};

//==============================================================================
MainComponent::MainComponent (const Options& o) : options (o)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);

    // One settings file for every version, from before and after the rename.
    juce::PropertiesFile::Options fileOptions;
    fileOptions.applicationName = kLegacyName;
    fileOptions.filenameSuffix = "settings";
    fileOptions.osxLibrarySubFolder = "Application Support";
    fileOptions.millisecondsBeforeSaving = 500;
    juce::PropertiesFile* settingsFile = nullptr;
    if (options.settingsFolder != juce::File())
    {
        // layout checks: a file of their own, the user's are never touched
        ownSettingsFile = std::make_unique<juce::PropertiesFile> (options.settingsFolder.getChildFile ("ViolinMIDI.settings"), fileOptions);
        settingsFile = ownSettingsFile.get();
    }
    else
    {
        appProperties.setStorageParameters (fileOptions);
        settingsFile = appProperties.getUserSettings();
    }
    store = std::make_unique<SettingsStore> (*settingsFile);
    settings = store->load();
    if (juce::JUCEApplicationBase::getCommandLineParameterArray().contains ("--english")) settings.english = true;
    lang::english (settings.english);

    // --- presets: readable files next to the settings file
    presets = std::make_unique<PresetStore> (settingsFile->getFile().getParentDirectory().getChildFile ("Presets"));
    presetBar = std::make_unique<PresetBar> (*presets);
    presetBar->currentSettings = [this] { return settings.engine; };
    presetBar->currentCamera = [this] { return cameraSettings.assignmentsToVar(); };   // 2.2
    presetBar->onLoad = [this] (const vm::Settings& loaded, const juce::var& assignments)
    {
        auto next = loaded;
        vm::keepProfile (next, settings.engine);   // presets do not change the instrument profile or the wiring (2.1)
        settings.engine = next;
        presetImage = image (next);
        applyPresetCamera (assignments);   // 2.2: before the controls, which compare with presetCameraImage
        applySettingsToControls();
        remote.presetLoaded();   // 2.2: every bound state goes out again
    };
    presetBar->onSlotChanged = [this] (int slot)
    {
        settings.presetSlot = slot;
        presetImage = image (settings.engine);
        presetCameraImage = image (cameraSettings);   // 2.2
        saveSettings();
    };
    presetBar->onFactory = [this] { applyLowestLatency(); };
    addAndMakeVisible (*presetBar);

    // 2.1: the automatic calibration (spec 6, word for word)
    calibrateButton.setButtonText (U ("Einmessen \xe2\x80\xa6"));
    calibrateButton.setTooltip (U ("F\xc3\xbchrt dich durch 7 Spielschritte (im Profimodus 8) zur Kalibrierung von Geige und Harmonizer. Der Normalmodus stellt alle "
                                   "Regler automatisch ein; der Profimodus erstellt zus\xc3\xa4tzlich eine Diagnose-Aufnahme f\xc3\xbcr die Auswertung."));
    calibrateButton.setWantsKeyboardFocus (false);
    calibrateButton.onClick = [this] { showCalibration(); };
    addAndMakeVisible (calibrateButton);

    audioButton.setButtonText (U ("Audio-Harmonizer \xe2\x80\xa6"));
    audioButton.setTooltip (U ("Spielt die Harmoniestimmen mit dem eigenen Klang der Geige \xc3\xbc" "ber den Audio-Ausgang. "
                               "Der Punkt zeigt, ob er an (gr\xc3\xbcn) oder aus (rot) ist. Ein Klick \xc3\xb6" "ffnet sein Fenster mit Kurven und Reglern."));
    audioButton.setWantsKeyboardFocus (false);
    audioButton.onClick = [this] { showAudioPanel(); };
    addAndMakeVisible (audioButton);

    cameraButton.setButtonText (U ("Kamera \xe2\x80\xa6"));
    // (its tooltip follows the window or fullscreen: setPlan)
    cameraButton.setWantsKeyboardFocus (false);
    cameraButton.onClick = [this] { showCamera(); };
    addAndMakeVisible (cameraButton);

    // 2.1: fullscreen. The icon and the tooltip follow the state (setPlan).
    fullscreenButton.setWantsKeyboardFocus (false);
    fullscreenButton.onClick = [this] { setFullscreen (! plan.fullscreen); };
    addAndMakeVisible (fullscreenButton);

    cameraSettings = CameraSettings::fromJson (settings.cameraJson);

    // --- instrument profiles (2.1): the active one's values replace the plain keys; a first start
    // makes one from them. Another version that changed the plain keys is told, the profile wins.
    {
        float zone = cameraSettings.pad.deadZone;
        const auto opened = profiles.open (settings.profilesJson, settings.engine, zone,
                                           settings.lastVersion, JUCE_APPLICATION_VERSION_STRING);
        cameraSettings.pad.deadZone = zone;
        settings.cameraJson = cameraSettings.toJson();
        if (profiles.unreadableText.isNotEmpty())
            settings.profilesUnreadable = profiles.unreadableText;

        if (opened.outside.has_value())
        {
            outsideValues = opened.outside;
            outsideVersion = opened.outsideVersion;
            auto labels = opened.outsideLabels;
            const bool more = labels.size() > 3;
            labels.removeRange (3, labels.size());
            const auto* active = profiles.list.activeProfile();
            showNotice (U ("Erkennungswerte aus Version ") + outsideVersion + U (" nicht \xc3\xbc" "bernommen (")
                            + labels.joinIntoString (", ") + (more ? U (" \xe2\x80\xa6") : juce::String())
                            + U ("): Es gilt das Geigen-Preset ")
                            + quoted (active != nullptr ? juce::String::fromUTF8 (active->name.c_str()) : juce::String())
                            + U (". \xc3\x9c" "bernehmen: \xe2\x80\x9e\xe2\x80\xa6\xe2\x80\x9c neben dem Geigen-Preset."),
                        12);
        }
    }
    camera.setBowCueSink (&host.bowCueSlot());   // the bow hand's windows go straight to the audio thread (2.1)
    camera.onFrame = [this] (const juce::Image& preview, const cam::Pose& pose) { cameraFrame (preview, pose); };
    camera.onStateChanged = [this] { cameraStateChanged(); };
    padHud.setAxisNames (padTargetName (cameraSettings.xTarget), padTargetName (cameraSettings.yTarget));

    addAndMakeVisible (display);
    display.setZoom (settings.displayZoomX, settings.displayZoomY);
    display.onZoom = [this] (int x, int y)
    {
        settings.displayZoomX = x;
        settings.displayZoomY = y;
        saveSettings();
    };
    padHud.setInterceptsMouseClicks (false, false);
    addChildComponent (padHud);        // while the camera runs (placeOverlays)
    addChildComponent (freezeBadge);   // shown while the harmony is frozen

    // 2.4: the intonation display over the display's tuning band (off: transparent, a click switches
    // it on again); the performance view has its own, with the same switch and reference
    addAndMakeVisible (tuneMeter);
    tuneMeter.onShown = [this] (bool shown)
    {
        settings.intonationShow = shown;
        applyIntonation();
        saveSettings();
    };
    tuneMeter.onReference = [this] (vm::Intonation::Reference reference)
    {
        settings.intonationReference = (int) reference;
        applyIntonation();
        saveSettings();
    };
    performance.intonation().onShown = tuneMeter.onShown;
    performance.intonation().onReference = tuneMeter.onReference;

    // keys in the camera's own window: N, M and fullscreen
    cameraKeys.onKey = [this] (const juce::KeyPress& key)
    {
        if (isFullscreenKey (key))
        {
            setFullscreen (true);   // the panel moves into the dock with it
            return true;
        }
        return cameraShortcut (key);
    };

    setupLatch (masterButton, {}, U ("Hauptschalter der Tonh\xc3\xb6henerkennung: gr\xc3\xbcn an, rot aus. Aus beendet sofort alle Noten "
                                     "und sendet nichts mehr. Leertaste."));
    setSwitchStyle (masterButton, SwitchStyle::status);
    const auto freezeTip = U ("Freeze (Halten): Friert den aktuell gespielten Ton bzw. Akkord als endlos stehenden Klangteppich (Drone) ein, "
                              "w\xc3\xa4hrend du auf der anderen Spur frei weiterspielen kannst. Klingt gerade nichts, wird der n\xc3\xa4" "chste Ton eingefroren.");
    setupLatch (freezeSoloButton, "Solo", freezeTip);
    setupLatch (freezeHarmonyButton, "Harmonie", freezeTip);
    setSwitchStyle (freezeSoloButton, SwitchStyle::latch);
    setSwitchStyle (freezeHarmonyButton, SwitchStyle::latch);
    freezeHarmonyButton.setClickingTogglesState (false);
    freezeHarmonyButton.onClick = nullptr;
    freezeHarmonyButton.setTitle ("Harmonie halten");
    freezeHarmonyButton.setTooltip (U ("Harmonie halten · Hold friert ein und gibt beim nächsten Druck frei. "
                                       "Step übernimmt bei jedem Druck den aktuellen Akkord. Bleibt es nach der Mute-Toleranz still, endet er."));
    setupLatch (freezeModeButton, "Hold", U ("Hold oder Step wählen. Der Modus gehört zum Sound-Preset. "
                                            "Für ChordsMidi „Freeze Harmonie“ auf Kanal 1, CC 25 legen. Nur 127 löst aus. Mute-Toleranz unter Tracking-Filter einstellen."));
    freezeModeButton.setClickingTogglesState (false);
    freezeModeButton.onClick = [this] { chordFreezeStepMode (! settings.engine.freezeStepMode); };
    freezePressListener = std::make_unique<PressListener> (*this);
    freezeHarmonyButton.addMouseListener (freezePressListener.get(), false);
    setupLatch (midiButton, "MIDI an", U ("Schaltet beide MIDI-Ausg\xc3\xa4nge zusammen: MIDI-Hauptstimme und MIDI-Harmonien. Aus merkt sich, "
                                          "welche an waren, An stellt genau die wieder her (beide, wenn keiner an war). Der Audio-Harmonizer "
                                          "spielt weiter. Einzeln: \xe2\x80\x9e" "Aus\xe2\x80\x9c in den Kanal-Men\xc3\xbcs oder in der Performance-Ansicht."));
    setSwitchStyle (midiButton, SwitchStyle::status);
    midiButton.setClickingTogglesState (false);
    midiButton.onClick = [this] { setMidiOutputs (! midiOutputsOn()); };

    // --- input
    addColumn ("Eingang");
    setupName (profileTitle, "Geigen-Preset");   // 2.2: the profile is the Geigen-Preset (presets are Sound-Presets)
    profileBar.onSelect = [this] (int id) { selectProfile (id); };
    profileBar.onCreate = [this] (const juce::String& name, bool factory) { createProfile (name, factory); };
    profileBar.onRename = [this] (int id, const juce::String& name) { renameProfile (id, name); };
    profileBar.onRemove = [this] (int id) { removeProfile (id); };
    profileBar.onAdopt = [this] { adoptOutsideValues(); };
    profileBar.onCalibrate = [this] { showCalibration(); };
    addAndMakeVisible (profileBar);
    addItem (profileTitle, profileBar);
    refreshProfileBar();

    setupName (meterName, "Pegel");
    setupValue (meterValue);
    levelMeter.setTooltip (U ("Der Pegel der Geige: silbern unter der In-Schwelle, rot dar\xc3\xbc" "ber, gelb bei \xc3\x9c" "bersteuerung. "
                              "Die hohe Marke ist die In-Schwelle: dar\xc3\xbc" "ber kann eine Note beginnen. Die kurze Marke ist die Out-Schwelle: darunter endet sie."));
    addAndMakeVisible (levelMeter);
    addItem (meterName, levelMeter, &meterValue);

    setupName (gainName, U ("Verst\xc3\xa4rkung"));
    setupValue (gainValue);
    setupSlider (gainSlider, -12.0, 36.0, 0.5);
    gainSlider.setDoubleClickReturnValue (true, 0.0);
    gainSlider.setTooltip (profileTip (U ("Bei kr\xc3\xa4" "ftigem Spiel soll der Pegel weit nach rechts gehen, ohne gelb zu werden (gelb hei\xc3\x9f" "t \xc3\xbc" "bersteuert). "
                                          "Rot hei\xc3\x9f" "t: \xc3\xbc" "ber der In-Schwelle, ein Ton kann beginnen. Doppelklick: 0 dB.")));
    addItem (gainName, gainSlider, &gainValue);

    setupName (gateName, "In-Schwelle");
    setupValue (gateValue);
    setupSlider (gateSlider, -70.0, -20.0, 0.5);
    gateSlider.setDoubleClickReturnValue (true, -45.0);
    gateSlider.setTooltip (profileTip (U ("Einschalt-Schwelle (In): Ab dieser Lautst\xc3\xa4rke wird ein neuer Ton ausgel\xc3\xb6st. H\xc3\xb6her stellen, um Nebenger\xc3\xa4usche und Saitenrascheln auszublenden.")));
    addItem (gateName, gateSlider, &gateValue);

    setupName (gateOffName, "Out-Schwelle");
    setupValue (gateOffValue);
    setupSlider (gateOffSlider, -80.0, -20.0, 0.5);
    gateOffSlider.setDoubleClickReturnValue (true, -51.0);
    gateOffSlider.setTooltip (profileTip (U ("Ausschalt-Schwelle (Out): Erst wenn der Ton unter diesen Wert abf\xc3\xa4llt, wird er beendet. "
                                             "Ein niedrigerer Wert als die In-Schwelle verhindert abgehackte T\xc3\xb6ne beim leisen Streichen. Sie kann nie \xc3\xbc" "ber der In-Schwelle liegen.")));
    addItem (gateOffName, gateOffSlider, &gateOffValue);

    // --- detection
    addColumn ("Erkennung");
    setupName (responseName, "Ansprache");
    // 2.3: the 4th segment "Ganz sicher" (short "Ganz": four labels share the column)
    setupSegments (responseButtons, responseRow, 2, { "Schnell", "Normal", "Sicher", "Ganz" },
                   { U ("K\xc3\xbcrzeste Verz\xc3\xb6gerung."),
                     U ("Ausgewogen."),
                     U ("Wartet, bis die Tonh\xc3\xb6he eindeutig ist. Hilft auf den tiefen Saiten."),
                     U ("Ganz sicher: Ein Ton (MIDI und Audio-Harmonizer) beginnt erst, wenn die Tonh\xc3\xb6he mit sehr hoher "
                        "Sicherheit stabil erkannt ist. Bei Zweifel (Bogenwechsel, Rauschen, Oktav-Unsicherheit) bleiben die "
                        "Harmoniestimmen still, statt falsch zu klingen; MIDI wechselt nie auf eine unsichere Tonh\xc3\xb6he. "
                        "Etwas mehr Verz\xc3\xb6gerung als \xe2\x80\x9eSicher\xe2\x80\x9c.") });
    addItem (responseName, responseRow);

    // 2.2: the string count sets the lowest note (and shows the count that a lowest note needs)
    setupName (stringsName, "Saiten");
    stringsName.setSecond (U ("Tiefster Ton"), 80);
    {
        juce::StringArray tips;
        for (int strings = 4; strings <= 7; ++strings)
            tips.add (profileTip (U ("Geige mit ") + juce::String (strings) + U (" Saiten: stellt den tiefsten Ton auf ")
                                  + noteName (vm::lowestNoteForStrings (strings)) + U (", die tiefste leere Saite. "
                                  "Die Kurven im Audio-Harmonizer beginnen dort und zeigen eine Marke je Saite.")));
        setupSegments (stringsButtons, stringsRow, 21, { "4", "5", "6", "7" }, tips);
        for (int i = 0; i < 4; ++i)
            stringsButtons[i].onClick = [this, i]
            {
                if (! stringsButtons[i].getToggleState())
                    return;
                lowestBox.setSelectedId (vm::lowestNoteForStrings (i + 4), juce::dontSendNotification);
                pushSettings();
            };
    }
    for (int n = vm::kAbsLowestNote; n <= 60; ++n)
        lowestBox.addItem (noteName (n), n);
    setupBox (lowestBox, profileTip (U ("T\xc3\xb6ne darunter werden ignoriert. H\xc3\xb6her gesetzt braucht die Erkennung weniger Rechenzeit. "
                                        "Die Saitenzahl links stellt ihn auf die tiefste leere Saite.")));
    stringsLowestRow.set (stringsRow, lowestBox, 80, true);
    addAndMakeVisible (stringsLowestRow);
    addItem (stringsName, stringsLowestRow);

    setupName (tuningName, "Kammerton");
    setupValue (tuningValue);
    setupSlider (tuningSlider, 430.0, 450.0, 0.5);
    tuningSlider.setDoubleClickReturnValue (true, 440.0);
    tuningSlider.setTooltip (U ("Kammerton A: der Bezugston, nach dem die T\xc3\xb6ne den MIDI-Noten zugeordnet werden. "
                                "Auf die Stimmung der Band oder des Orchesters stellen. Doppelklick: 440 Hz."));
    addItem (tuningName, tuningSlider, &tuningValue);

    setupName (octaveName, "Tracking-Filter");
    octaveButton.setTooltip (profileTip (U ("Schutz gegen falsche T\xc3\xb6ne: Anstreich-Schutz und Oktavsprung-Sperre gegen Oktavfehler, der Sprungschutz gegen "
                                            "versehentlich angerissene Nachbarsaiten und die \xc3\x9c" "berbr\xc3\xbc" "ckung f\xc3\xbcr Bogenwechsel. Ein Klick \xc3\xb6" "ffnet die Einstellungen.")));
    octaveTip = octaveButton.getTooltip();   // 2.2: locked by Double-String, see pushSettings()
    octaveButton.setWantsKeyboardFocus (false);
    octaveButton.onClick = [this] { showTrackingPanel(); };
    addAndMakeVisible (octaveButton);
    addItem (octaveName, octaveButton);

    setupName (articulationName, "Artikulation (Pizzicato/Legato)");
    {
        const auto tip = U ("Erkennt anhand des Einschwingverhaltens, ob gezupft (Pizzicato/Spiccato) oder weich gestrichen (Legato) wird, "
                            "und passt die Anschlagst\xc3\xa4rke (Velocity) automatisch an.");
        setupSegments (articulationButtons, articulationRow, 7, { "Aus", "Sanft", "Stark" },
                       { tip + U (" Aus: Die Anschlagst\xc3\xa4rke folgt nur dem Pegel."),
                         tip + U (" Sanft: halbe Wirkung."),
                         tip + U (" Stark: Gezupftes klingt knackig (95\xe2\x80\x93" "127), Gestrichenes weich (45\xe2\x80\x93" "65).") });
    }
    addItem (articulationName, articulationRow);

    // --- pitch
    addColumn (U ("Tonh\xc3\xb6he"));
    setupName (modeName, "Bewegung");
    setupSegments (modeButtons, modeRow, 1, { "Stufenlos", U ("Gegl\xc3\xa4ttet"), U ("Halbt\xc3\xb6ne") },
                   { U ("Pitch Bend folgt der Saite genau, mit Glissando und Vibrato. Taste 1."),
                     U ("Glissando wird \xc3\xbc" "bertragen, Vibrato herausgefiltert. Taste 2."),
                     U ("Kein Pitch Bend. Jeder erreichte Halbton wird neu angeschlagen, etwa f\xc3\xbcr Klavier. Taste 3.") });
    addItem (modeName, modeRow);

    setupName (bendRangeName, "Pitch-Bend-Bereich");
    for (int i = 0; i < SettingsStore::kNumBendRanges; ++i)
    {
        const float range = SettingsStore::kBendRanges[i];
        bendRangeBox.addItem (U ("\xc2\xb1") + (range < 1.0f ? decimalComma (range, 1) : juce::String (juce::roundToInt (range)))
                                  + (std::abs (range - 1.0f) < 1.0e-6f ? U (" Halbton") : U (" Halbt\xc3\xb6ne")),
                              i + 1);
    }
    setupBox (bendRangeBox, U ("Muss mit dem Pitch-Bend-Bereich des Instruments \xc3\xbc" "bereinstimmen. Ein gr\xc3\xb6\xc3\x9f" "erer Bereich erlaubt "
                               "l\xc3\xa4ngere Glissandi ohne neuen Anschlag. Wird der Bereich \xc3\xbc" "berschritten, bleibt der Bend am Anschlag stehen. "
                               "Im MPE-Modus sind es immer \xc2\xb1" "48 Halbt\xc3\xb6ne."));
    addItem (bendRangeName, bendRangeBox);

    setupName (smoothingName, U ("Vibrato-Gl\xc3\xa4ttung"));
    setupValue (smoothingValue);
    setupSlider (smoothingSlider, 0.0, 1.0, 0.01);
    smoothingSlider.setDoubleClickReturnValue (true, 0.5);
    smoothingSlider.setTooltip (U ("Wie stark Vibrato in der Bewegung \xe2\x80\x9eGegl\xc3\xa4ttet\xe2\x80\x9c herausgefiltert wird. Doppelklick: 50 %."));
    addItem (smoothingName, smoothingSlider, &smoothingValue);

    setupName (artifactName, U ("Geräuschfilter"));
    artifactButton.setButtonText (U ("Krächz-Filter …"));
    artifactButton.setTooltip (U ("Kratzen und Rumpeln nur vor dem Audio-Harmonizer dämpfen."));
    artifactButton.setWantsKeyboardFocus (false);
    artifactButton.onClick = [this] { showAudioPanel (AudioPanel::Page::filter); };
    addAndMakeVisible (artifactButton);
    addItem (artifactName, artifactButton);

    setupName (hallName, U ("Effekte für Audio und MIDI"));
    hallButton.setButtonText (U ("Hall / Crazy-Grains …"));
    hallButton.setTooltip (U ("Hall und Crazy-Grains für Solo und Begleitstimmen. Ziele für Audio und MIDI im Sound-Preset wählen."));
    hallButton.setWantsKeyboardFocus (false);
    hallButton.onClick = [this] { showAudioPanel (AudioPanel::Page::hall); };
    addAndMakeVisible (hallButton);
    addItem (hallName, hallButton);

    // --- key
    addColumn ("Tonart");

    // 2.1: the harmony follows the key set here, or the chords of a MIDI keyboard
    const auto externalChordsTip = U ("Empf\xc3\xa4ngt live die gespielten Akkorde eines externen Keyboards \xc3\xbc" "ber macOS Network MIDI (Ethernet empfohlen). "
                                      "Wertet physisch gehaltene Tasten und das Sustain-Pedal (CC 64) gemeinsam aus.");
    setupName (sourceName, "Harmonie-Quelle");
    setupValue (sourceValue);
    addDescribedItem (sourceBox, 1, "Feste Tonart", U ("Die Harmonie folgt der eingestellten Tonart und Skala, z. B. wenn der Keyboarder Gitarre spielt."));
    addDescribedItem (sourceBox, 2, "Externe Chords", U ("Die Harmonie folgt den Akkorden, die \xc3\xbc" "ber MIDI ankommen; jeder Akkord bekommt sofort seine passende Skala."));
    addDescribedItem (sourceBox, 3, "Auto-Scale", U ("Die Harmonie folgt der Tonart, die live aus den zuletzt gespielten T\xc3\xb6nen erkannt wird, "
                                                     "auch bei Modulationen."));
    setupBox (sourceBox, externalChordsTip);
    sourceMoreButton.setButtonText (U ("\xe2\x80\xa6"));
    sourceMoreButton.setTooltip (U ("Externe Chords: MIDI-Eingang, Akkordbereich (Trenn-Note), Akkord halten, Einrasten in Hybrid B "
                                    "und was gerade erkannt wird. Auto-Scale: Confidence-Schwelle, Analysefenster und Lock Scale."));
    sourceMoreButton.setWantsKeyboardFocus (false);
    sourceMoreButton.onClick = [this]   // 2.4: the callout of the source chosen
    {
        if (settings.engine.harmonySource == vm::HarmonySource::AutoScale)
            showAutoScalePanel();
        else
            showChordPanel();
    };
    // 2.4: with Auto-Scale the value is the key found; a click on it locks or unlocks it (Lock Scale)
    sourceValue.setInterceptsMouseClicks (true, false);
    sourceValue.addMouseListener (&sourceValueClick, false);
    sourceValueClick.onClick = [this]
    {
        if (settings.engine.harmonySource == vm::HarmonySource::AutoScale)
            toggleScaleLock();
    };
    sourceRow.set (sourceBox, sourceMoreButton, 30, true);
    addAndMakeVisible (sourceRow);
    addItem (sourceName, sourceRow, &sourceValue);

    setupName (keyName, "Tonart / Skala");
    static const char* roots[] = { "C", "C\xe2\x99\xaf", "D", "D\xe2\x99\xaf", "E", "F", "F\xe2\x99\xaf", "G", "G\xe2\x99\xaf", "A", "A\xe2\x99\xaf", "B" };
    for (int i = 0; i < 12; ++i)
        rootBox.addItem (U (roots[i]), i + 1);
    for (const auto& entry : kScaleMenu)
        addDescribedItem (scaleBox, entry.index + 1, U (entry.name), U (entry.description));
    const auto startKeyTip = U (" Bei externen Chords: die Tonart, mit der die Erkennung beginnt, bis die ersten Akkorde da sind. "
                                "Bei Auto-Scale: die Start-Tonart, bis genug T\xc3\xb6ne gespielt sind. "   // 2.4
                                "Eine neue Wahl setzt die erkannte Tonart zur\xc3\xbc" "ck.");
    setupBox (rootBox, U ("Grundton der Tonart.") + startKeyTip);
    setupBox (scaleBox, U ("Die Skala. Sie bestimmt, welche T\xc3\xb6ne zur Tonart geh\xc3\xb6ren und welche Akkorde die Harmonie bildet. "
                           "In der Liste steht unter jedem Namen, wof\xc3\xbcr die Skala typisch ist.") + startKeyTip);
    keyRow.set (rootBox, scaleBox, 58);
    addAndMakeVisible (keyRow);
    addItem (keyName, keyRow);

    setupName (filterName, U ("Nur T\xc3\xb6ne der Tonart"));
    setupSegments (filterButtons, filterRow, 3, { "Aus", "An" },
                   { U ("Jeder gespielte Ton wird gesendet."),
                     U ("Nur die T\xc3\xb6ne der gew\xc3\xa4hlten Skala werden angeschlagen \xe2\x80\x93 bei externen Chords die der Skala des aktuellen Akkords, "
                        "bei Auto-Scale die der erkannten Tonart. "
                        "Ein fremder Ton beendet die Note.") });
    setSwitchStyle (filterRow, SwitchStyle::status);
    addItem (filterName, filterRow);

    setupName (pentaName, U ("Nur Pentatonik-T\xc3\xb6ne"));
    {
        const auto tip = U ("L\xc3\xa4sst nur die f\xc3\xbcnf T\xc3\xb6ne der Pentatonik durch \xe2\x80\x93 bei fester Tonart die der Skala, bei externen Chords "
                            "die zum aktuellen Akkord passende. Ein fremder Ton beendet die Note; mit \xe2\x80\x9aTon halten\xe2\x80\x98 klingt der letzte g\xc3\xbcltige weiter.");
        setupSegments (pentaButtons, pentaRow, 8, { "Aus", "An" }, { tip, tip });
    }
    setSwitchStyle (pentaRow, SwitchStyle::status);
    addItem (pentaName, pentaRow);

    setupName (holdName, "Ton halten");
    setupSegments (holdButtons, holdRow, 4, { "Aus", "An" },
                   { U ("Ein fremder Ton beendet die Note."),
                     U ("Gilt f\xc3\xbcr jeden Ton-Filter: Ein fremder Ton beendet die Note nicht \xe2\x80\x93 der letzte g\xc3\xbcltige Ton klingt weiter, "
                        "bis ein passender kommt oder der Pegel unter die Out-Schwelle f\xc3\xa4llt.") });
    setSwitchStyle (holdRow, SwitchStyle::status);
    addItem (holdName, holdRow);

    // --- harmony
    addColumn ("Harmonie");
    // 2.2: Harmonie | Grundton in Harmonien
    setupName (harmonyRootName, "Harmonie");
    harmonyRootName.setSecond ("Grundton", 86);
    setupSegments (triadButtons, triadRow, 5, { "Aus", "An" },
                   { U ("Keine Harmoniestimmen."),
                     U ("Zu jedem Ton erklingen die Stimmen des gew\xc3\xa4hlten Voicings auf dem Harmonie-Kanal. "
                        "Ob der gespielte Ton selbst mitklingt, legt \xe2\x80\x9eGrundton\xe2\x80\x9c rechts daneben fest.") });
    setSwitchStyle (triadRow, SwitchStyle::status);
    setupSegments (rootButtons, rootRow, 22, { "Aus", "An" },
                   { U ("Grundton in Harmonien aus: Auf dem Harmonie-Kanal und im Audio-Harmonizer erklingen nur die echten Intervalle, "
                        "ohne den gespielten Ton (0 Halbt\xc3\xb6ne). Gut, wenn die Geige selbst schon den Grundton tr\xc3\xa4gt."),
                     U ("Grundton in Harmonien an: Der gespielte Ton (0 Halbt\xc3\xb6ne) erklingt auf dem Harmonie-Kanal mit, im Audio-Harmonizer "
                        "klingt die Geige in den Stimmen mit \xe2\x80\x93 so wie bis Version 2.1.") });
    setSwitchStyle (rootRow, SwitchStyle::status);
    harmonyRootRow.set (triadRow, rootRow, 86, true);
    addAndMakeVisible (harmonyRootRow);
    addItem (harmonyRootName, harmonyRootRow);

    setupName (voicingName, "Voicing");
    ownVoicings = ownvoicings::fromJson (settings.ownVoicingsJson);   // 2.3
    selectedOwn = ownvoicings::indexOf (ownVoicings, settings.ownVoicingChosen);
    rebuildVoicingMenu();
    voicingBox.setTooltip (U ("Welche Stimmen die Harmonie bildet. In der Liste steht unter jedem Namen die Klangwirkung. "
                              "Nach der Wahl öffnet sich die Intervall-Matrix oder bei Smart Voicing die Akkordauswahl. "
                              "\xe2\x80\x9e" "FV\xe2\x80\x9c hinter dem Namen zeigt, dass die Harmonieart so ver\xc3\xa4ndert wurde."));
    voicingBox.onChange = [this]
    {
        if (voicingMenuCommand())   // 2.3: an own voicing or a command
            return;
        pushSettings();
        if (! loading)
            showVoicingPanel();   // every type opens its matrix (2.0)
    };
    voicingEditButton.setButtonText (U ("\xe2\x80\xa6"));
    voicingEditButton.setTooltip (U ("Öffnet die Intervall-Matrix oder die Einstellungen für Smart Voicing. Änderungen gehören zum Sound-Preset."));
    voicingEditButton.setWantsKeyboardFocus (false);
    voicingEditButton.onClick = [this] { showVoicingPanel(); };
    voicingRow.set (voicingBox, voicingEditButton, 30, true);
    addAndMakeVisible (voicingRow);
    addItem (voicingName, voicingRow);

    setupName (harmonyModeName, "Harmonie-Modus");
    setupSegments (harmonyModeButtons, harmonyModeRow, 6, { "Diatonisch", "Chromatisch" },
                   { U ("Diatonisch (Empfohlen): Passt Akkorde automatisch an die gew\xc3\xa4hlte Tonart an \xe2\x80\x93 spielt je nach Tonstufe automatisch "
                        "Dur-, Moll- oder 7er-Akkorde, sodass kein Ton schief klingt."),
                     U ("Chromatisch (Starr): Verschiebt die Akkord-Intervalle immer um exakt dieselben Halbtonschritte "
                        "(z. B. f\xc3\xbcr parallele Powerchords oder experimentelle Effekte au\xc3\x9f" "erhalb der Tonart).") });
    // 2.1: with Externe Chords the slot holds the four chord modes instead (2.2: each with its use)
    addDescribedItem (chordModeBox, 1, "Pentatonik", "Nur Pentatonik",
                      U ("Nur die f\xc3\xbcnf T\xc3\xb6ne der zum Akkord passenden Pentatonik: offen, ohne Reibung. F\xc3\xbcr Improvisation und schnelle L\xc3\xa4ufe."));
    addDescribedItem (chordModeBox, 2, "Diatonisch", U ("T\xc3\xb6ne der Tonart halten (Diatonisch)"),
                      U ("Die Stimmen bleiben in der Skala des aktuellen Akkords (\xc3\xbc" "ber Dm7 z. B. D-Dorisch). F\xc3\xbcr Melodien in der Tonart."));
    addDescribedItem (chordModeBox, 3, "Hybrid A", U ("Hybrid A \xe2\x80\x93 beim Tonanfang"),
                      U ("Akkordton gespielt: Stimmen auf Akkordt\xc3\xb6nen, sonst in der Skala. Entscheidet beim Tonanfang, kein Umspringen."));
    addDescribedItem (chordModeBox, 4, "Hybrid B", U ("Hybrid B \xe2\x80\x93 Halteton rastet ein"),
                      U ("Wie A; ein gehaltener Nicht-Akkordton springt nach etwa einer Drittelsekunde auf Akkordt\xc3\xb6ne. F\xc3\xbcr lange T\xc3\xb6ne."));
    setupBox (chordModeBox, U ("Legt fest, welchen T\xc3\xb6nen die Harmoniestimmen \xc3\xbc" "ber den Akkorden des Keyboards folgen.\n\n"
                               "Nur Pentatonik: nur die f\xc3\xbcnf T\xc3\xb6ne der zum Akkord passenden Pentatonik \xe2\x80\x93 offen und ohne "
                               "Reibungst\xc3\xb6ne. Gut f\xc3\xbcr Improvisation, schnelle L\xc3\xa4ufe und wenn nichts schief klingen darf.\n\n"
                               "T\xc3\xb6ne der Tonart halten (Diatonisch): die Stimmen bleiben streng in der Skala des aktuellen Akkords "
                               "(\xc3\xbc" "ber Dm7 z. B. D-Dorisch) und gehen mit jeder Melodienote mit. Gut f\xc3\xbcr ruhige Melodien und Satzklang.\n\n"
                               "Hybrid A \xe2\x80\x93 beim Tonanfang: Ist der gespielte Ton ein Akkordton, nehmen die Stimmen Akkordt\xc3\xb6ne; sonst laufen sie in der "
                               "Skala des Akkords mit. Entschieden wird beim Tonanfang \xe2\x80\x93 ohne Verz\xc3\xb6gerung und ohne Umspringen im Ton. "
                               "Gut f\xc3\xbcr die meisten St\xc3\xbc" "cke.\n\n"
                               "Hybrid B \xe2\x80\x93 Halteton rastet ein: wie Hybrid A; h\xc3\xa4ltst du einen Nicht-Akkordton l\xc3\xa4nger (etwa eine Drittelsekunde), "
                               "springen die Stimmen danach auf die Akkordt\xc3\xb6ne. Schnelle Durchgangst\xc3\xb6ne bleiben in der Skala. Gut f\xc3\xbcr "
                               "lange Halte- und Schlusst\xc3\xb6ne."));
    harmonyModeSlot.set (harmonyModeRow, chordModeBox);
    addAndMakeVisible (harmonyModeSlot);
    addItem (harmonyModeName, harmonyModeSlot);

    // 2.2: Glissando-Sperre | Double-String-Erkennung (Beta); the harmony channel moved to the MIDI column
    for (int channel = 1; channel <= 16; ++channel)
        triadChannelBox.addItem ("Kanal " + juce::String (channel), channel);
    triadChannelBox.addSeparator();   // 2.2: MIDI-Harmonien aus
    addDescribedItem (triadChannelBox, kLowerZoneItem, "MPE", "MPE Lower Zone",
                      U ("Jede Harmoniestimme erhält einen freien Kanal zwischen 2 und 16."));
    addDescribedItem (triadChannelBox, kMidiOffItem, "Aus", U ("Aus (keine MIDI-Harmonien)"),
                      U ("Auf dem Harmonie-Kanal geht nichts hinaus. Der Audio-Harmonizer spielt seine Stimmen weiter."));
    setupBox (triadChannelBox, U ("Auf diesem Kanal erklingt die Harmonie, zum Beispiel mit einem Pad oder Streichern. "
                                  "Aus: keine MIDI-Harmonien (MIDI-Harmonien aus), der Audio-Harmonizer spielt weiter."));

    setupName (glissDoubleName, "Glissando-Sperre");
    glissDoubleName.setSecond ("Double (Beta)", 76);
    setupSegments (glissButtons, glissRow, 23, { "Aus", "An" },
                   { U ("Glissando-Sperre aus: Die Harmonie folgt jeder Tonh\xc3\xb6hen\xc3\xa4nderung, auch beim Rutschen."),
                     U ("Glissando-Sperre an: Rutscht der Finger ohne neuen Bogenstrich (Glissando), bleibt die Harmonie auf dem zuletzt "
                        "angestrichenen Ton. Ein sauberer, schneller Fingerwechsel nimmt sie sofort mit; Vibrato folgt weiter \xc3\xbc" "ber die "
                        "Vibrato-Kopplung. Gilt f\xc3\xbcr den Harmonie-Kanal und den Audio-Harmonizer.") });
    setSwitchStyle (glissRow, SwitchStyle::status);
    setupSegments (doubleButtons, doubleRow, 24, { "Aus", "An" },
                   { U ("Double-String-Erkennung aus: ein Ton zur Zeit, wie bisher. Kostet keine Rechenzeit."),
                     U ("Double-String-Erkennung (Beta, experimentell): erkennt bis zu zwei gleichzeitig gestrichene Saiten. Solange sie an ist, "
                        "sind Sprungschutz und Glissando-Sperre aus (gesperrt) und nur Oktav-Stimmen (\xe2\x88\x92" "24, \xe2\x88\x92" "12, +12, +24) sind w\xc3\xa4hlbar. "
                        "Ausschalten stellt den Sprungschutz des Geigen-Presets wieder her.") });
    setSwitchStyle (doubleRow, SwitchStyle::status);
    glissDoubleRow.set (glissRow, doubleRow, 76, true);
    addAndMakeVisible (glissDoubleRow);
    addItem (glissDoubleName, glissDoubleRow);

    setupName (offsetName, "Harmonie-Offset");
    setupValue (offsetValue);
    setupSlider (offsetSlider, -50.0, 0.0, 1.0);
    offsetSlider.setDoubleClickReturnValue (true, 0.0);
    offsetSlider.setTooltip (U ("Senkt die Lautstärke der Begleitstimmen in MIDI und Audio. Der gespielte Ton behält seinen Pegel. "
                                "Ein Doppelklick stellt 0 % ein."));
    addItem (offsetName, offsetSlider, &offsetValue);

    // --- MIDI
    addColumn ("MIDI");
    // 2.2: MIDI-Kanal | Harmonie-Kanal in one row
    setupName (channelsName, "MIDI-Kanal");
    channelsName.setSecond ("Harmonie-Kanal", 99);
    for (int channel = 1; channel <= 16; ++channel)
        channelBox.addItem ("Kanal " + juce::String (channel), channel);
    channelBox.addSeparator();
    addDescribedItem (channelBox, kLowerZoneItem, "MPE", "MPE Lower Zone",
                      U ("Melodie und Harmonien auf eigenen Kanälen von 2 bis 16. ±48 Halbtöne und Druck aus dem Eingangspegel."));
    addDescribedItem (channelBox, kLowerZoneYItem, "MPE + Y", "MPE Lower Zone + CC 74",
                      U ("Zusätzlich steuert die Klanghelligkeit jeder Note die Y-Achse über CC 74."));
    addDescribedItem (channelBox, kMpeItem, "MPE alt", "MPE (bis 2.5)",
                      U ("Nur die Melodie wechselt den Kanal. Alle Harmonien behalten ihren festen Kanal."));
    addDescribedItem (channelBox, kMidiOffItem, "Aus", U ("Aus (keine MIDI-Hauptstimme)"),   // 2.2
                      U ("Die Hauptstimme sendet kein MIDI (Noten, Pitch Bend, Controller). Erkennung, MIDI-Harmonien und "
                         "Audio-Harmonizer laufen weiter \xe2\x80\x93 z. B. um nur den Audio-Harmonizer zu testen."));
    setupBox (channelBox, U ("Ein eigener Kanal h\xc3\xa4lt die Geige in MainStage von anderen MIDI-Ger\xc3\xa4ten getrennt. "
                             "MPE-Modus (MIDI Polyphonic Expression): Sendet jede Note auf einem eigenen MIDI-Kanal (2\xe2\x80\x93" "16) mit \xc2\xb1" "48 Halbt\xc3\xb6nen Pitch-Bend. "
                             "Verhindert Tonh\xc3\xb6henspr\xc3\xbcnge bei \xc3\xbc" "berlappenden Legato-B\xc3\xb6gen und erm\xc3\xb6glicht unabh\xc3\xa4ngiges Vibrato sowie Glissandi pro Stimme "
                             "in MPE-f\xc3\xa4higen Synthesizern. Aus: keine MIDI-Hauptstimme, alles andere l\xc3\xa4uft weiter."));
    channelsRow.set (channelBox, triadChannelBox, 99, true);   // 2.2
    addAndMakeVisible (channelsRow);
    addItem (channelsName, channelsRow);

    // 2.3: Double-String: where the second note goes (a mono patch on the main channel plays only one of two notes)
    setupName (doubleChannelName, U ("Double: 2. Ton"));
    doubleChannelBox.addItem ("Hauptkanal", kDoubleOnMainItem);
    for (int channel = 1; channel <= 16; ++channel)
        doubleChannelBox.addItem ("Kanal " + juce::String (channel), channel);
    setupBox (doubleChannelBox, U ("Double-String-Erkennung (Beta): Kanal f\xc3\xbcr den zweiten Ton eines Doppelgriffs. Hauptkanal: beide T\xc3\xb6ne "
                                   "auf dem MIDI-Kanal der Hauptstimme \xe2\x80\x93 das braucht dort einen mehrstimmigen Klang; ein einstimmiger "
                                   "(Mono/Legato) Klang spielt nur einen der beiden T\xc3\xb6ne. Ein eigener Kanal (z. B. mit einer zweiten Instanz "
                                   "des Solo-Klangs in MainStage) oder der Harmonie-Kanal macht den zweiten Ton sicher h\xc3\xb6rbar."));
    addItem (doubleChannelName, doubleChannelBox);

    setupName (dynamicsName, "Dynamik");
    dynamicsBox.addItem ("Anschlag und Verlauf", 1);
    dynamicsBox.addItem ("Nur Anschlag", 2);
    dynamicsBox.addItem (U ("Feste St\xc3\xa4rke"), 3);
    setupBox (dynamicsBox, U ("Anschlag und Verlauf: An- und Abschwellen des Bogens steuert laufend den Controller, der unter \xe2\x80\x9e" "Dynamik-Ziel\xe2\x80\x9c gew\xc3\xa4hlt ist. "
                              "Bewegen sich dabei Regler anderer Ger\xc3\xa4te mit, \xe2\x80\x9eNur Anschlag\xe2\x80\x9c w\xc3\xa4hlen."));
    addItem (dynamicsName, dynamicsBox);

    const auto dynamicsTip = U ("Dynamik-Gl\xc3\xa4ttung & Ziel-CC: Bestimmt, auf welchen MIDI-Controller der Bogendruck gesendet wird "
                                "(CC11 Lautst\xc3\xa4rke, CC1 Filter/Modwheel, CC2 Breath) und gl\xc3\xa4ttet schnelle Pegelschwankungen f\xc3\xbcr weiche "
                                "Streicher-Crescendi ohne Zittern.");
    setupName (targetName, "Dynamik-Ziel");
    targetBox.addItem ("CC11 (Expression)", 1);
    targetBox.addItem ("CC1 (Modwheel)", 2);
    targetBox.addItem ("CC2 (Breath Controller)", 3);
    targetBox.addItem ("CC1 + CC11 (Kombi)", 4);
    setupBox (targetBox, dynamicsTip);
    addItem (targetName, targetBox);

    setupName (dynSmoothingName, U ("Dynamik-Gl\xc3\xa4ttung"));
    setupValue (dynSmoothingValue);
    setupSlider (dynSmoothingSlider, 0.0, 150.0, 1.0);
    dynSmoothingSlider.setDoubleClickReturnValue (true, 0.0);
    dynSmoothingSlider.setTooltip (dynamicsTip + U (" Doppelklick: 0 ms."));

    setupName (velocityName, U ("Anschlagst\xc3\xa4rke"));
    setupValue (velocityValue);
    setupSlider (velocitySlider, 1.0, 127.0, 1.0);
    velocitySlider.setTooltip (U ("Die Anschlagst\xc3\xa4rke (Velocity) jeder Note bei \xe2\x80\x9e" "Dynamik: Feste St\xc3\xa4rke\xe2\x80\x9c, 1 bis 127."));
    // 2.3: Dynamik-Gl\xc3\xa4ttung (only with "Anschlag und Verlauf") and Anschlagst\xc3\xa4rke (only with "Feste St\xc3\xa4rke")
    // share one slot, so the column has room for "Double: 2. Ton". The slot's name and value labels are
    // dynSmoothingName/-Value; they show the velocity while "Feste St\xc3\xa4rke" is chosen.
    dynamicsSlot.set (dynSmoothingSlider, velocitySlider);
    addAndMakeVisible (dynamicsSlot);
    addItem (dynSmoothingName, dynamicsSlot, &dynSmoothingValue);
    velocityName.setVisible (false);
    velocityValue.setVisible (false);

    // --- status line
    settingsButton.setButtonText (U ("Einstellungen \xe2\x80\xa6"));
    settingsButton.setTooltip (U ("Audio-Eingang, MIDI-Steuerung, Updates und fr\xc3\xbchere Versionen."));
    settingsButton.setWantsKeyboardFocus (false);
    settingsButton.onClick = [this] { showSettings(); };
    addAndMakeVisible (settingsButton);

    // the one prominent button, and only while an update is waiting
    updateButton.setColour (juce::TextButton::buttonColourId, colour::accent);
    updateButton.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff1a1a1a));
    updateButton.setWantsKeyboardFocus (false);
    updateButton.setTooltip (U ("L\xc3\xa4" "dt die neue Version und startet die App damit neu. Die bisherige Version bleibt unter "
                                "\xe2\x80\x9e" "Einstellungen\xe2\x80\x9c w\xc3\xa4hlbar."));
    updateButton.onClick = [this]
    {
        if (updates.isDownloading())
        {
            updates.cancel();   // "Abbrechen": the running version and its state stay (2.1)
            return;
        }
        const auto version = updates.availableUpdate();
        if (version.isNotEmpty())
            updates.switchTo (version);
    };
    addChildComponent (updateButton);

    panicButton.setButtonText ("Alle Noten aus");
    panicButton.setTooltip (U ("Beendet alle Noten, auch eingefrorene, und setzt Pitch Bend und Controller zur\xc3\xbc" "ck."));
    panicButton.setWantsKeyboardFocus (false);
    panicButton.onClick = [this] { allNotesOff(); };
    addAndMakeVisible (panicButton);

    // 2.3: the diagnosis recording, saved from the main view (also while the detection is off)
    diagnosisButton.setButtonText (U ("Diagnose speichern \xe2\x80\xa6"));
    diagnosisButton.setTooltip (U ("Speichert die letzten (bis zu) 10 Minuten \xe2\x80\x93 Audio, Erkennung, MIDI und Einstellungen "
                                   "auf einer Zeitachse \xe2\x80\x93 in einen Ordner zum Weitergeben. Ein- und ausschalten: "
                                   "Einstellungen \xe2\x86\x92 Diagnose."));
    diagnosisButton.setWantsKeyboardFocus (false);
    diagnosisButton.onClick = [this] { host.diagnosis().save (this); };
    addAndMakeVisible (diagnosisButton);

    for (int i = 0; i < 4; ++i)
    {
        auto& b = lanes[i];
        addAndMakeVisible (b);
        b.setWantsKeyboardFocus (false);
        b.onClick = [this, i] { toggleLane (i); };
        const auto tone = (i % 2 == 0 ? colour::emerald : colour::problem);
        b.setColour (juce::TextButton::buttonOnColourId, colour::display.interpolatedWith (tone, 0.22f));
        b.setColour (juce::TextButton::textColourOnId, tone.brighter (0.32f));
        b.setColour (juce::TextButton::textColourOffId, colour::secondary);
    }
    for (auto* b : { &freezeSoloButton, &freezeHarmonyButton, &freezeLabel })
    {
        setSwitchStyle (*b, SwitchStyle::plain);
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff23556c));
        b->setColour (juce::TextButton::textColourOnId, juce::Colour (0xffa4e6ff));
    }
    addAndMakeVisible (freezeLabel);
    freezeLabel.onClick = [this]
    {
        settings.engine.freezeSolo = settings.engine.freezeHarmony = false;
        applySettingsToControls();
    };
    addAndMakeVisible (languageButton);
    languageButton.onClick = [this]
    {
        settings.english = ! settings.english;
        lang::english (settings.english);
        lang::translateTree (*this);
        syncLanes();
        studio->sync();
        saveSettings();
        repaint();
    };
    addAndMakeVisible (styleButton);
    styleButton.onClick = [this]
    {
        settings.classicPure = ! settings.classicPure;
        syncLanes();
        studio->sync();
        saveSettings();
    };
    page = juce::jlimit (0, 5, options.page);
    studio = std::make_unique<Studio> (*this, settingsFile->getFile().getParentDirectory());
    addAndMakeVisible (*studio);
    studio->show (page);
    applySettingsToControls();
    lang::translateTree (*this);
    setSize (kWidth, kHeight);

    // The preset of the last session is shown again, marked if the settings have moved on since.
    {
        vm::Settings fromFile = settings.engine;
        juce::var assignments;   // 2.2
        if (settings.presetSlot > 0 && presets->load (settings.presetSlot, fromFile, &assignments))
        {
            presetImage = image (fromFile);
            presetCameraImage = image (withPresetCamera (cameraSettings, assignments));
            presetBar->setCurrentSlot (settings.presetSlot);
            presetBar->setModified (presetChanged());
        }
        else
        {
            settings.presetSlot = 0;
        }
    }

    // --- remote control by MIDI
    remote.setExcludedName (settings.midiPortName);
    remote.fromJson (settings.midiMapJson);
    remote.setProgramChannel (settings.midiProgramChannel);
    remote.onParam = [this] (int index, bool isNote, int value) { remoteControl (index, isNote, value); };
    remote.onProgramChange = [this] (int program)
    {
        if (! calibrating)   // the presets are locked while the calibration runs (2.1)
            presetBar->loadSlot (program + 1);
    };
    // 2.2: status feedback (the output is opened with the other ports in initialiseAudio).
    // Before addChangeListener, so nothing is saved back before the ports are set.
    remote.stateOf = [this] (int index) { return feedbackState (index); };
    remote.activePreset = [this] { return settings.presetSlot; };
    remote.setFeedbackProgram (settings.midiFeedbackProgram);
    remote.addChangeListener (this);

    updates.onRestart = [] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); };
    updates.addChangeListener (this);
    if (options.notice.isNotEmpty())
        updates.setNotice (options.notice);

    if (options.showSettingsAtStart || options.showVoicingAtStart || options.showPanelAtStart > 0 || options.showMenuAtStart > 0)
    {
        juce::Component::SafePointer<MainComponent> safeThis (this);
        juce::Timer::callAfterDelay (600, [safeThis]
        {
            if (safeThis == nullptr)
                return;
            if (safeThis->options.showSettingsAtStart) safeThis->showSettings();
            if (safeThis->options.showVoicingAtStart)  safeThis->showVoicingPanel();
            if (safeThis->options.showPanelAtStart == 1) safeThis->showTrackingPanel();
            if (safeThis->options.showPanelAtStart == 2) safeThis->showAudioPanel();
            if (safeThis->options.showPanelAtStart == 3) safeThis->showCamera();
            if (safeThis->options.showPanelAtStart >= 4 && safeThis->options.showPanelAtStart <= 6)
                safeThis->showCalibration (safeThis->options.showPanelAtStart - 4);   // intro, step, result
            if (safeThis->options.showMenuAtStart == 1) safeThis->scaleBox.showPopup();
            if (safeThis->options.showMenuAtStart == 2) safeThis->voicingBox.showPopup();
        });
    }

    setupPerformance();   // 2.2: after every other child, so it lies over them

    startTimerHz (kTimerHz);

    // The start animation covers the window while audio and MIDI come up. They start a moment
    // after the window has been drawn, so the animation is on screen while that takes its time.
    // Opening the device holds up the message thread, so it waits until the logo stands
    // complete (onShown): the picture that stays still meanwhile is the finished one.
    splash = std::make_unique<SplashOverlay>();
    splash->setFrames (brand::splashFrames(), brand::kSplashFramesPerSecond);
    splash->setStatusText (options.openAudio ? U ("Audio und MIDI werden gestartet \xe2\x80\xa6") : U ("Vorschau ohne Audio"));
    splash->onFinished = [this]
    {
        splash = nullptr;
        splashDone = true;
        if (noticeText.isNotEmpty() && noticeUntil == 0)   // a notice asked for meanwhile starts now
            noticeUntil = juce::Time::getMillisecondCounter() + (juce::uint32) noticeSeconds * 1000u;

    };
    if (options.openAudio)
        splash->onShown = [this] { initialiseAudio(); };
    addAndMakeVisible (*splash);
    splash->setBounds (getLocalBounds());

    if (! options.openAudio)
        splash->finish();
}

void MainComponent::initialiseAudio()
{
    // 2.3: the diagnosis recording (app-wide, on by default); its rings follow the device's rate
    host.diagnosis().setEnabled (settings.diagnosisRecording);
    host.diagnosis().onSwitched = [this] (bool on)
    {
        settings.diagnosisRecording = on;
        saveSettings();
    };

    // --- MIDI out, MIDI in and audio in
    midiPortOk = host.openMidiPort (settings.midiPortName);
    remote.setInput (settings.midiInputName);
    remote.setFeedbackOutput (settings.midiFeedbackOutput);   // 2.2

    // 2.1: the chord keyboard (Externe Chords), never our own output
    chordInput.setExcludedName (settings.midiPortName);
    chordInput.setInput (settings.chordInputName);
    chordInput.addChangeListener (this);

    // 2.1: a saved output device that is not connected is not asked for. JUCE would refuse the
    // whole setup and fall back to the default input: the violin would be lost because BlackHole
    // or a second interface is missing. The output comes back by itself when it is plugged in.
    auto savedState = store->audioState();
    if (savedState != nullptr)
        prepareAudioState (*savedState);
    audioInitError = deviceManager.initialise (1, 0, savedState.get(), true);

    wantedInput = savedState != nullptr ? savedState->getStringAttribute ("audioInputDeviceName") : juce::String();
    if (wantedInput.isEmpty())
        wantedInput = deviceManager.getAudioDeviceSetup().inputDeviceName;

    // A small buffer keeps the delay short. Not only at the very first start:
    // if the saved device could not be opened, the system's default device comes
    // up with its default buffer (512 samples, 10.7 ms at 48 kHz), and that used
    // to stay. Only a size the user chose in the settings is left alone.
    if (! settings.bufferChosen && ! routing::blackHole (deviceManager.getAudioDeviceSetup().outputDeviceName.toStdString()))
        useSmallBuffer();

    // The harmonizer's output: the chosen device and pair (opened even while the harmonizer is
    // off, so a preset change on stage never restarts the device), or 2.0's default output.
    reconcileAudio();

    lastBufferSize = deviceManager.getAudioDeviceSetup().bufferSize;
    deviceManager.addAudioCallback (&host);
    deviceManager.addChangeListener (this);

    audioReady = true;
    if (splash != nullptr)
        splash->finish();

    // Only now has this version shown that it starts: with audio and MIDI open (a
    // downloaded version that fails here falls back to the last one that worked).
    // Then, in the background: a downloaded version that started well replaces the app in
    // "Programme" (2.1), and a quiet look for a newer version (nothing is installed without a
    // click; not while the notice of a version that failed to start is shown, the check would
    // replace it at once and offer that version again).
    updater::startedSuccessfully();
    updates.startUp (options.notice.isEmpty());
}

MainComponent::~MainComponent()
{
    // The calibration first: it ends a live draft, disarms the capture and joins its threads
    // while the audio callback is still there. The save below then writes the saved state.
    if (calibrationDialog != nullptr)
    {
        calibrationDialog->exitModalState (0);
        delete calibrationDialog.getComponent();
    }
    calibration = nullptr;

    stopTimer();
    camera.onFrame = nullptr;
    camera.onStateChanged = nullptr;
    camera.stop();
    splash = nullptr;
    if (cameraDialog != nullptr)
        delete cameraDialog.getComponent();
    cameraPanel = nullptr;
    if (audioDialog != nullptr)
        delete audioDialog.getComponent();
    if (settingsDialog != nullptr)
        delete settingsDialog.getComponent();

    sourceValue.removeMouseListener (&sourceValueClick);   // 2.4
    remote.onParam = nullptr;
    remote.onProgramChange = nullptr;
    remote.stateOf = nullptr;        // 2.2
    remote.activePreset = nullptr;
    remote.removeChangeListener (this);
    chordInput.removeChangeListener (this);
    chordInput.learnNextKey (nullptr);
    updates.removeChangeListener (this);
    deviceManager.removeChangeListener (this);
    deviceManager.removeAudioCallback (&host); // ends the sounding note, see AudioHost::audioDeviceStopped
    deviceManager.closeAudioDevice();

    saveSettings();
    store->flush();
}

//==============================================================================
void MainComponent::addColumn (const juce::String& title)
{
    columns.push_back ({});
    columns.back().title = title;
}

void MainComponent::addItem (juce::Label& name, juce::Component& control, juce::Label* value)
{
    jassert (! columns.empty());
    columns.back().items.push_back ({ &name, value, &control });
}

void MainComponent::setupName (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centredLeft);
    label.setFont (font (12.5f));
    label.setColour (juce::Label::textColourId, colour::secondary);
    label.setBorderSize ({ 0, 0, 0, 0 });
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);
}

void MainComponent::setupValue (juce::Label& label)
{
    label.setJustificationType (juce::Justification::centredRight);
    label.setFont (font (12.5f));
    label.setColour (juce::Label::textColourId, colour::text);
    label.setBorderSize ({ 0, 0, 0, 0 });
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);
}

void MainComponent::setupSlider (juce::Slider& slider, double low, double high, double step)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRange (low, high, step);
    slider.setMouseDragSensitivity (300);
    slider.setWantsKeyboardFocus (false);
    slider.onValueChange = [this] { pushSettings(); };
    addAndMakeVisible (slider);
}

void MainComponent::setupBox (juce::ComboBox& box, const juce::String& tooltip)
{
    box.setTooltip (tooltip);
    box.onChange = [this] { pushSettings(); };
    addAndMakeVisible (box);
}

void MainComponent::setupSegments (juce::TextButton* buttons, ButtonRow& row, int radioGroup,
                                   const juce::StringArray& names, const juce::StringArray& tips)
{
    const int count = names.size();
    for (int i = 0; i < count; ++i)
    {
        auto& b = buttons[i];
        b.setButtonText (names[i]);
        b.setTooltip (tips[i]);
        b.setClickingTogglesState (true);
        b.setRadioGroupId (radioGroup);
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < count - 1 ? juce::Button::ConnectedOnRight : 0));
        b.setWantsKeyboardFocus (false);   // the space bar belongs to the master switch
        b.onClick = [this, &b] { if (b.getToggleState()) pushSettings(); };
        row.add (b);
    }
    addAndMakeVisible (row);
}

void MainComponent::setupLatch (juce::TextButton& button, const juce::String& text, const juce::String& tooltip)
{
    button.setButtonText (text);
    button.setTooltip (tooltip);
    button.setClickingTogglesState (true);
    button.setWantsKeyboardFocus (false);
    button.onClick = [this] { pushSettings(); };
    addAndMakeVisible (button);
}

int MainComponent::selectedSegment (const juce::TextButton* buttons, int count)
{
    for (int i = 0; i < count; ++i)
        if (buttons[i].getToggleState())
            return i;
    return 0;
}

//==============================================================================
void MainComponent::applySettingsToControls()
{
    loading = true;
    const auto& e = settings.engine;
    const auto quiet = juce::dontSendNotification;

    masterButton.setToggleState (e.enabled, quiet);
    freezeSoloButton.setToggleState (e.freezeSolo, quiet);
    freezeHarmonyButton.setToggleState (e.freezeHarmony, quiet);
    modeButtons[juce::jlimit (0, 2, (int) e.bendMode)].setToggleState (true, quiet);
    responseButtons[juce::jlimit (0, 3, (int) e.response)].setToggleState (true, quiet);   // 2.3: 4 segments
    articulationButtons[juce::jlimit (0, 2, (int) e.articulation)].setToggleState (true, quiet);
    filterButtons[e.keyFilter ? 1 : 0].setToggleState (true, quiet);
    holdButtons[e.pentaSustain ? 1 : 0].setToggleState (true, quiet);
    triadButtons[e.triad ? 1 : 0].setToggleState (true, quiet);
    harmonyModeButtons[e.harmonyMode == vm::HarmonyMode::Chromatic ? 1 : 0].setToggleState (true, quiet);
    pentaButtons[e.pentaFilter ? 1 : 0].setToggleState (true, quiet);
    rootButtons[e.rootInHarmony ? 1 : 0].setToggleState (true, quiet);   // 2.2
    glissButtons[e.glissLock ? 1 : 0].setToggleState (true, quiet);
    doubleButtons[e.doubleString ? 1 : 0].setToggleState (true, quiet);
    sourceBox.setSelectedId (e.harmonySource == vm::HarmonySource::ExternalChords ? 2 : (e.harmonySource == vm::HarmonySource::AutoScale ? 3 : 1), quiet);   // 2.4
    if (auto* panel = autoScalePanel.getComponent())   // 2.4: a preset or a foot switch changed it
        panel->setValues (autoScalePanelValues());
    chordModeBox.setSelectedId (juce::jlimit (0, 3, (int) e.chordMode) + 1, quiet);

    bendRangeBox.setSelectedId (SettingsStore::bendRangeIndex (e.bendRangeSemis) + 1, quiet);
    dynamicsBox.setSelectedId ((int) e.dynamics + 1, quiet);
    targetBox.setSelectedId (juce::jlimit (0, 3, (int) e.dynamicsTarget) + 1, quiet);
    lowestBox.setSelectedId (e.lowestNote, quiet);
    channelBox.setSelectedId (! e.midiMain ? kMidiOffItem : ! e.mpe ? e.midiChannel
                              : ! e.mpeLower ? kMpeItem : e.mpeTimbre ? kLowerZoneYItem : kLowerZoneItem, quiet);
    triadChannelBox.setSelectedId (! e.midiHarmony ? kMidiOffItem : e.lowerZone() ? kLowerZoneItem : e.triadChannel, quiet);
    doubleChannelBox.setSelectedId (e.doubleChannel >= 1 && e.doubleChannel <= 16 ? e.doubleChannel : kDoubleOnMainItem, quiet);   // 2.3
    rootBox.setSelectedId (e.keyRoot + 1, quiet);
    scaleBox.setSelectedId (vm::scale::clampMode (e.scaleMode) + 1, quiet);
    voicingBox.setSelectedId (vm::scale::clampVoicing (e.voicing) + 1, quiet);

    gainSlider.setValue (e.inputGainDb, quiet);
    gateSlider.setValue (e.gateDb, quiet);
    gateOffSlider.setValue (e.gateOffDb, quiet);
    velocitySlider.setValue (e.fixedVelocity, quiet);
    tuningSlider.setValue (e.a4Hz, quiet);
    smoothingSlider.setValue (e.vibratoSmoothing, quiet);
    dynSmoothingSlider.setValue (e.dynamicsSmoothingMs, quiet);
    offsetSlider.setValue (e.harmonyOffset * 100.0f, quiet);
    applyIntonation();   // 2.4

    loading = false;
    pushSettings();
}

void MainComponent::applyIntonation()
{
    const auto reference = (vm::Intonation::Reference) juce::jlimit (0, 1, settings.intonationReference);
    tuneMeter.setShown (settings.intonationShow);
    tuneMeter.setReference (reference);
    performance.setIntonation (settings.intonationShow, reference);
}

void MainComponent::pushSettings()
{
    if (loading)
        return;

    const auto quiet = juce::dontSendNotification;
    auto& e = settings.engine;
    e.enabled  = masterButton.getToggleState();

    // Switching the detection off ends everything, frozen notes included.
    if (! e.enabled)
    {
        freezeSoloButton.setToggleState (false, quiet);
        freezeHarmonyButton.setToggleState (false, quiet);
    }
    e.freezeSolo = freezeSoloButton.getToggleState();
    e.freezeHarmony = freezeHarmonyButton.getToggleState();

    e.bendMode = (vm::BendMode) selectedSegment (modeButtons, 3);
    e.response = (vm::Response) selectedSegment (responseButtons, 4);   // 2.3: 4 segments
    e.articulation = (vm::Articulation) selectedSegment (articulationButtons, 3);
    e.keyFilter = selectedSegment (filterButtons, 2) == 1;
    e.pentatonic = false;   // the pentatonic scales are in the list of scales
    e.pentaSustain = selectedSegment (holdButtons, 2) == 1;
    e.triad = selectedSegment (triadButtons, 2) == 1;
    e.harmonyMode = selectedSegment (harmonyModeButtons, 2) == 1 ? vm::HarmonyMode::Chromatic : vm::HarmonyMode::Diatonic;
    e.pentaFilter = selectedSegment (pentaButtons, 2) == 1;
    e.rootInHarmony = selectedSegment (rootButtons, 2) == 1;   // 2.2
    e.glissLock = selectedSegment (glissButtons, 2) == 1;
    e.doubleString = selectedSegment (doubleButtons, 2) == 1;
    e.harmonySource = sourceBox.getSelectedId() == 2 ? vm::HarmonySource::ExternalChords
                    : sourceBox.getSelectedId() == 3 ? vm::HarmonySource::AutoScale : vm::HarmonySource::FixedKey;   // 2.4
    e.chordMode = (vm::ChordMode) juce::jlimit (0, 3, chordModeBox.getSelectedId() - 1);
    const bool chords = e.harmonySource == vm::HarmonySource::ExternalChords;
    harmonyModeSlot.show (chords ? 1 : 0);   // Diatonisch | Chromatisch, or the chord modes

    e.bendRangeSemis = SettingsStore::kBendRanges[juce::jlimit (0, SettingsStore::kNumBendRanges - 1, bendRangeBox.getSelectedId() - 1)];
    e.dynamics = (vm::DynamicsMode) juce::jlimit (0, 2, dynamicsBox.getSelectedId() - 1);
    e.dynamicsTarget = (vm::DynamicsTarget) juce::jlimit (0, 3, targetBox.getSelectedId() - 1);
    e.lowestNote = lowestBox.getSelectedId() > 0 ? lowestBox.getSelectedId() : 34;
    stringsButtons[vm::stringsForLowestNote (e.lowestNote) - 4].setToggleState (true, quiet);   // 2.2: the count that reaches it
    e.midiMain = channelBox.getSelectedId() != kMidiOffItem;   // 2.2: "Aus" keeps the channel and MPE
    if (e.midiMain)
    {
        const int id = channelBox.getSelectedId();
        e.mpe = id == kMpeItem || id == kLowerZoneItem || id == kLowerZoneYItem;
        if (e.mpe)
        {
            e.mpeLower = id != kMpeItem;
            e.mpeTimbre = id == kLowerZoneYItem;
        }
    }
    if (channelBox.getSelectedId() >= 1 && channelBox.getSelectedId() <= 16)
        e.midiChannel = channelBox.getSelectedId();
    e.midiHarmony = triadChannelBox.getSelectedId() != kMidiOffItem;   // 2.2
    if (e.midiHarmony && triadChannelBox.getSelectedId() != kLowerZoneItem)
        e.triadChannel = juce::jlimit (1, 16, triadChannelBox.getSelectedId());
    // Keep the fixed harmony channel while its notes use dynamic members.
    for (int channel = 1; channel <= 16; ++channel)
        triadChannelBox.setItemEnabled (channel, ! e.lowerZone());
    triadChannelBox.setItemEnabled (kLowerZoneItem, e.lowerZone());
    triadChannelBox.setSelectedId (! e.midiHarmony ? kMidiOffItem : e.lowerZone() ? kLowerZoneItem : e.triadChannel, quiet);
    {
        const int id = doubleChannelBox.getSelectedId();   // 2.3
        e.doubleChannel = id >= 1 && id <= 16 ? id : 0;
    }
    e.keyRoot = juce::jlimit (0, 11, rootBox.getSelectedId() - 1);
    e.scaleMode = vm::scale::clampMode (scaleBox.getSelectedId() - 1);

    // A newly chosen harmony type starts with its own voices; what was added to the previous one is not carried over.
    const int selectedVoicing = voicingBox.getSelectedId();   // 2.3: an own voicing plays as the Total Free Voicing
    const int voicing = selectedVoicing >= kOwnVoicingFirst ? vm::scale::kFreeVoicing
                      : selectedVoicing > vm::scale::kVoicingCount ? e.voicing : vm::scale::clampVoicing (selectedVoicing - 1);
    if (voicing != e.voicing)
    {
        e.voicingEdited = false;
        e.voicingVoices = vm::scale::presetMask (voicing);
    }
    e.voicing = voicing;

    // An open voicing matrix belongs to one type: it closes when the type changes from
    // elsewhere (foot switch, preset) and follows a change of the harmony mode.
    if (auto* openPanel = voicingPanel.getComponent())
    {
        // ...and closes when its voices were changed from elsewhere (a preset of the same type),
        // so its next click cannot write the old ones back.
        if (e.voicing != voicingPanelType || ! e.triad || vm::smartActive (e)
            || vm::scale::cleanFreeMask (vm::voicingMask (e)) != openPanel->mask())
        {
            if (auto* box = openPanel->findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
        }
        else
        {
            openPanel->setDiatonic (chords || e.harmonyMode == vm::HarmonyMode::Diatonic);   // chord modes count in the chord's scale
        }
    }

    if (auto* panel = smartPanel.getComponent())
    {
        if (e.triad && vm::smartActive (e))
            panel->setValues (e);
        else if (auto* box = panel->findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    }

    // The same for the tracking filter callout: a preset, a foot switch or a MIDI
    // controller that changes its values closes it, so it cannot write the old ones back.
    if (auto* openTracking = trackingPanel.getComponent())
        if (! sameTracking (openTracking->values(), trackingValues (e)))
            if (auto* box = openTracking->findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();

    // 2.2: Double-String locks the jump guard (overridden in hostSettings(), the setting stays) and the voicing to octaves
    if (auto* openTracking = trackingPanel.getComponent())
        openTracking->setJumpLocked (e.doubleString, jumpLockedTip());
    if (auto* openPanel = voicingPanel.getComponent())
        openPanel->setOctavesOnly (e.doubleString);
    e.inputGainDb = (float) gainSlider.getValue();
    e.fixedVelocity = juce::roundToInt (velocitySlider.getValue());
    e.a4Hz = (float) tuningSlider.getValue();
    e.vibratoSmoothing = (float) smoothingSlider.getValue();
    e.dynamicsSmoothingMs = (float) dynSmoothingSlider.getValue();
    e.harmonyOffset = (float) (offsetSlider.getValue() / 100.0);

    // Out never above In: whichever slider moves, Out gives way.
    e.gateDb = (float) gateSlider.getValue();
    if (gateOffSlider.getValue() > gateSlider.getValue())
        gateOffSlider.setValue (gateSlider.getValue(), quiet);
    e.gateOffDb = (float) gateOffSlider.getValue();

    // Switched on: the harmonizer needs somewhere to play (device changes reconcile by themselves).
    if (host.wetRequired())
        settings.dryThrough = false;
    host.vmpPort.enable (e.enabled && settings.vmp, settings.vmpContext, settings.dryThrough && ! settings.buses.enabled);
    if ((e.rendersAudio() || settings.dryThrough) && ! harmonizerWasOn)
        reconcileAudio();
    harmonizerWasOn = e.rendersAudio() || settings.dryThrough;
    host.setSettings (hostSettings());

    // controls that do nothing right now are dimmed, not hidden
    auto dim = [] (bool on, juce::Component& control, juce::Label& name, juce::Label* value = nullptr)
    {
        control.setEnabled (on);
        for (auto* child : control.getChildren())
            child->setEnabled (on);
        name.setAlpha (on ? 1.0f : 0.5f);
        if (value != nullptr)
            value->setAlpha (on ? 1.0f : 0.5f);
    };
    const bool continuous = e.dynamics == vm::DynamicsMode::Continuous;
    // 2.3: one slot for Dynamik-Gl\xc3\xa4ttung | Anschlagst\xc3\xa4rke
    const bool fixedVelocity = e.dynamics == vm::DynamicsMode::Fixed;
    dynamicsSlot.show (fixedVelocity ? 1 : 0);
    dynSmoothingName.setText (fixedVelocity ? U ("Anschlagst\xc3\xa4rke") : U ("Dynamik-Gl\xc3\xa4ttung"), juce::dontSendNotification);
    dim (fixedVelocity, velocitySlider, velocityName, &velocityValue);
    dim (e.dynamics != vm::DynamicsMode::Fixed, articulationRow, articulationName);
    dim (continuous, targetBox, targetName);
    dim (continuous || fixedVelocity, dynSmoothingSlider, dynSmoothingName, &dynSmoothingValue);   // 2.3: the slot's labels
    dim (e.bendMode != vm::BendMode::Quantized && ! e.mpe, bendRangeBox, bendRangeName);
    dim (e.bendMode == vm::BendMode::Smoothed, smoothingSlider, smoothingName, &smoothingValue);
    dim (e.keyFilter || e.pentaFilter, holdRow, holdName);   // 2.1: "Ton halten" works with every filter
    dim (e.triad, voicingRow, voicingName);
    dim (e.triad && ! e.doubleString && ! vm::smartActive (e), harmonyModeSlot, harmonyModeName);
    // 2.2: the right halves of the paired rows
    const bool harmonyOn = e.triad || e.audioHarmony;
    for (auto* row : { &rootRow, &glissRow })
    {
        row->setEnabled (harmonyOn);
        for (auto* child : row->getChildren())
            child->setEnabled (harmonyOn);
    }
    harmonyRootName.setSecondAlpha (harmonyOn ? 1.0f : 0.5f);
    glissDoubleName.setFirstAlpha (harmonyOn && ! e.doubleString ? 1.0f : 0.5f);
    for (auto& b : glissButtons)   // 2.2: Double-String turns the glissando lock off (DoubleString::restrict)
    {
        b.setEnabled (harmonyOn && ! e.doubleString);
        lockTip (b, e.doubleString, glissLockedTip());
    }
    triadChannelBox.setEnabled (e.triad);
    channelsName.setSecondAlpha (e.triad ? 1.0f : 0.5f);
    doubleChannelBox.setEnabled (e.doubleString && ! e.mpe);   // 2.3: only Double-String sends a second note
    doubleChannelName.setAlpha (e.doubleString && ! e.mpe ? 1.0f : 0.5f);
    // 2.2: Double-String: only the octave voicings, from the fixed key (DoubleString::restrict); the rest is locked
    for (const auto& entry : kVoicingMenu)
        voicingBox.setItemEnabled (entry.index + 1, ! e.doubleString || entry.index == vm::scale::kFreeVoicing
                                                        || (vm::scale::presetMask (entry.index) & ~vm::DoubleString::kOctaveBits) == 0);
    sourceBox.setEnabled (! e.doubleString);
    for (juce::Component* c : { static_cast<juce::Component*> (&voicingBox), static_cast<juce::Component*> (&sourceBox),
                                static_cast<juce::Component*> (&chordModeBox), static_cast<juce::Component*> (&harmonyModeButtons[0]),
                                static_cast<juce::Component*> (&harmonyModeButtons[1]) })
        lockTip (*c, e.doubleString);
    dim (e.triad, offsetSlider, offsetName, &offsetValue);
    voicingEditButton.setEnabled (e.triad);
    freezeSoloButton.setEnabled (e.enabled);
    freezeHarmonyButton.setEnabled (e.enabled && e.triad);

    masterButton.setButtonText (e.enabled ? "Erkennung an" : "Erkennung aus");
    midiButton.setToggleState (midiOutputsOn(), quiet);   // 2.3
    midiButton.setButtonText (midiOutputsOn() ? "MIDI an" : "MIDI aus");
    refreshFreezeButton();
    syncLanes();
    if (studio != nullptr) studio->sync();
    octaveButton.setButtonText (juce::String (e.jumpGuard ? "Sprungschutz an" : "Sprungschutz aus") + U (" \xc2\xb7 ")
                                + milliseconds (e.bridgeMs) + U (" \xe2\x80\xa6"));
    if (e.doubleString)   // 2.2
        octaveButton.setButtonText (U ("Sprungschutz gesperrt \xe2\x80\xa6"));
    octaveButton.setTooltip (e.doubleString ? octaveTip + U (" ") + jumpLockedTip() : octaveTip);
    setStatusDot (audioButton, e.audioHarmony);
    setStatusDot (cameraButton, cameraSettings.enabled);
    updateValueLabels();
    refreshVoicingLabel();

    if (presetBar->currentSlot() > 0)
        presetBar->setModified (presetChanged());   // 2.2: with the camera assignments

    // The harmonizer's window shows what a preset or a foot switch changed, too,
    // including the output line (switching it on may have just opened an output).
    if (audioDialog != nullptr)
        if (auto* panel = audioPanelIn (audioDialog->getContentComponent()))
        {
            panel->setValues (audioPanelValues());
            bool problem = false;
            const auto info = audioOutputInfo (problem);
            panel->setOutputInfo (info, problem);
        }

    // 2.4: leaving Auto-Scale releases Lock Scale (chosen again, it starts from the fixed key and follows
    // the music); the same path as the MIDI control, so its status goes out as well
    if (e.harmonySource != vm::HarmonySource::AutoScale && e.autoScaleLock)
        toggleScaleLock();

    saveSettings();
}

void MainComponent::updateValueLabels()
{
    const auto& e = settings.engine;
    const auto quiet = juce::dontSendNotification;
    gainValue.setText (signedDb (e.inputGainDb), quiet);
    gateValue.setText (signedDb (e.gateDb), quiet);
    gateOffValue.setText (signedDb (e.gateOffDb), quiet);
    velocityValue.setText (juce::String (e.fixedVelocity), quiet);
    tuningValue.setText (decimalComma (e.a4Hz, 1) + " Hz", quiet);
    smoothingValue.setText (juce::String (juce::roundToInt (e.vibratoSmoothing * 100.0f)) + " %", quiet);
    dynSmoothingValue.setText (e.dynamics == vm::DynamicsMode::Fixed ? juce::String (e.fixedVelocity)   // 2.3: shared slot
                                                                     : milliseconds (e.dynamicsSmoothingMs), quiet);
    setStatusDot (artifactButton, e.artifactGate && e.rendersAudio());
    const bool fxTarget = e.fxAudioSolo || (e.fxAudioHarmony && e.audioHarmony && e.triad)
                       || (e.fxMidiSolo && e.midiMain) || (e.fxMidiHarmony && e.midiHarmony && e.triad);
    setStatusDot (hallButton, (e.hallEnabled || e.crazyGrains) && fxTarget);
    const int percent = juce::roundToInt (e.harmonyOffset * 100.0f);
    offsetValue.setText ((percent < 0 ? U ("\xe2\x88\x92") : juce::String()) + juce::String (std::abs (percent)) + " %", quiet);
}

void MainComponent::refreshVoicingLabel()
{
    // The closed box names the type and marks one whose voices were changed ("Enger Dreiklang FV").
    const auto& e = settings.engine;
    const int current = vm::scale::clampVoicing (e.voicing);
    for (const auto& entry : kVoicingMenu)
    {
        const auto wanted = U (entry.name) + (entry.index == current && vm::voicingModified (e) ? " FV" : "");
        if (voicingBox.getItemText (voicingBox.indexOfItemId (entry.index + 1)) != wanted)
            voicingBox.changeItemText (entry.index + 1, wanted);
    }
    voicingBox.setSelectedId (current + 1, juce::dontSendNotification);   // shows a changed text of the same entry

    // 2.3: an own voicing the settings play shows its name; renaming and deleting need one
    const bool smart = vm::smartActive (e);
    voicingBox.setItemEnabled (kSmartVoicingItem, ! e.doubleString && e.harmonySource != vm::HarmonySource::ExternalChords);
    voicingBox.setItemEnabled (kVoicingSaveItem, ! smart);
    const int own = smart ? -1 : currentOwnVoicing();
    voicingBox.setItemEnabled (kVoicingRenameItem, own >= 0);
    voicingBox.setItemEnabled (kVoicingDeleteItem, own >= 0);
    if (smart)
        voicingBox.setSelectedId (kSmartVoicingItem, juce::dontSendNotification);
    else if (own >= 0)
        voicingBox.setSelectedId (kOwnVoicingFirst + own, juce::dontSendNotification);
}

void MainComponent::setMode (int index)
{
    modeButtons[juce::jlimit (0, 2, index)].setToggleState (true, juce::sendNotification);
    pushSettings();
}

void MainComponent::allNotesOff()
{
    chordFreeze.release();
    pedalFreeze.release();
    freezeSoloButton.setToggleState (false, juce::dontSendNotification);
    freezeHarmonyButton.setToggleState (false, juce::dontSendNotification);
    pushSettings();
    host.requestAllNotesOff();
}

void MainComponent::remoteControl (int paramIndex, bool isNote, int value)
{
    const auto& list = params::all();
    if (paramIndex < 0 || paramIndex >= (int) list.size())
        return;

    const auto& param = list[(size_t) paramIndex];

    // While the calibration runs, what it measures and the preset and profile changes are locked
    // (before applyMidi, which changes the settings; critique 2.15). Freeze, the master switch and
    // the rest keep working.
    if (calibrating)
    {
        static const char* const kCalibrated[] = { "gain", "gate", "gateOff", "lowestNote", "octaveAttackGuard",
                                                    "octaveSustainGuard", "jumpGuard", "bridge", "harmonyGain", "presetNext",
                                                    "presetPrevious", "profileNext", "profilePrevious" };
        for (const char* id : kCalibrated)
            if (param.id == id)
                return;
    }

    if (param.momentary)
    {
        const auto from = remote.binding (paramIndex);
        if (from != freezeSwitchFrom)
            pedalFreeze.release();
        freezeSwitchFrom = from;
        auto& e = settings.engine;
        if (! e.enabled || ! e.triad)
        {
            pedalFreeze.release();
            return;
        }

        // Keep the 2.2 latching CC mapping in Hold. A release from a
        // previous Step still belongs to that press, even after a mode change.
        if (! isNote && from.number != 25 && param.id == "freezeHarmony" && ! e.freezeStepMode && ! pedalFreeze.held())
        {
            if (params::applyMidi (param, settings, false, value))
            {
                applySettingsToControls();
                performance.refreshSwitches();
            }
            return;
        }

        const bool before = e.freezeHarmony;
        const int edge = isNote ? (value > 0 ? 127 : 0)
                               : (from.number == 25 ? value : (value >= 64 ? 127 : 0));
        if (pedalFreeze.controller (edge, e))
        {
            freezeStateAtPress = before ? 1.0 : 0.0;
            applySettingsToControls();
            performance.refreshSwitches();
        }
        return;
    }

    // 2.2: an action that switches something on and off (head gestures, performance view) follows a
    // controller like a toggle: 64..127 on, 0..63 off, nothing if it is so already. A note toggles.
    if (param.kind == Param::Kind::Trigger && ! isNote)
        if (const auto state = feedbackState (paramIndex))
        {
            if ((value >= 64) == (*state >= 0.5))
                return;
            value = 127;
        }

    if (! params::applyMidi (param, settings, isNote, value))
        return;

    if (param.kind != Param::Kind::Trigger)
        applySettingsToControls();
    else if (param.id == "presetNext")
        presetBar->step (1);
    else if (param.id == "presetPrevious")
        presetBar->step (-1);
    else if (param.id == "chordReset")
        host.requestChordReset();
    else if (param.id == "padZero")
        cameraZero (false);
    else if (param.id == "padCentre")
        cameraZero (true);
    else if (param.id == "profileNext")
        stepProfile (1);
    else if (param.id == "profilePrevious")
        stepProfile (-1);
    else if (param.id == "panic")
        allNotesOff();
    else if (param.id == "performanceView")   // 2.2
        showPerformance (! performance.isVisible());
    else if (param.id == "freezeStep")   // 2.3
        chordFreezeStepMode (! settings.engine.freezeStepMode);
    else if (param.id == "midiOutputs")   // 2.3
        setMidiOutputs (! midiOutputsOn());
    // 2.2: the head gestures on or off, as the switches in the camera window
    else if (param.id == "gestureNod" || param.id == "gestureShake")
    {
        const bool nod = param.id == "gestureNod";
        auto next = cameraSettings;
        bool& on = nod ? next.nodOn : next.shakeOn;
        on = ! on;
        applyCameraSettings (next);
        if (cameraPanel != nullptr)
            cameraPanel->setGesturesOn (next.nodOn, next.shakeOn);
        showNotice ((nod ? U ("Kopfnicken ") : U ("Kopfsch\xc3\xbctteln ")) + (on ? U ("an") : U ("aus")), 3);
    }
}

// 2.2: the state the MIDI status feedback sends for a bound parameter: its value, whatever
// set it (a click, the camera, MIDI, a preset). Actions that switch something on and off
// report that state; one-off actions (all notes off, next preset ...) have none.
std::optional<double> MainComponent::feedbackState (int paramIndex) const
{
    const auto& list = params::all();
    if (! juce::isPositiveAndBelow (paramIndex, (int) list.size()))
        return std::nullopt;

    const auto& param = list[(size_t) paramIndex];

    // Publish feedback only after the release so the echo guard cannot swallow it.
    if (param.momentary && pedalFreeze.held())
        return freezeStateAtPress;

    if (param.kind != Param::Kind::Trigger)
        return param.get (settings);

    if (param.id == "gestureNod")
        return cameraSettings.nodOn ? 1.0 : 0.0;
    if (param.id == "gestureShake")
        return cameraSettings.shakeOn ? 1.0 : 0.0;
    if (param.id == "performanceView")
        return performance.isVisible() ? 1.0 : 0.0;
    if (param.id == "freezeStep")   // 2.3
        return settings.engine.freezeStepMode ? 1.0 : 0.0;
    if (param.id == "midiOutputs")
        return midiOutputsOn() ? 1.0 : 0.0;

    return std::nullopt;
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (isFullscreenKey (key))
    {
        setFullscreen (! plan.fullscreen);
        return true;
    }

    if (cameraShortcut (key))
        return true;

    // ESC: first ends the pipette of the docked camera panel, then fullscreen (critique 2.14)
    if (key.isKeyCode (juce::KeyPress::escapeKey))
    {
        if (cameraPanel != nullptr && cameraPanel->isDocked() && cameraPanel->isPicking())
        {
            cameraPanel->cancelPipette();
            return true;
        }
        if (performance.isVisible())   // 2.2: then the performance view
        {
            showPerformance (false);
            return true;
        }
        if (plan.fullscreen)
        {
            setFullscreen (false);
            return true;
        }
        return false;
    }

    if (key.isKeyCode (juce::KeyPress::spaceKey))
    {
        masterButton.setToggleState (! masterButton.getToggleState(), juce::dontSendNotification);
        pushSettings();
        return true;
    }

    const auto c = key.getTextCharacter();
    if (c >= '1' && c <= '3')
    {
        setMode ((int) (c - '1'));
        return true;
    }
    const auto mods = key.getModifiers();
    if ((c == 'p' || c == 'P') && ! mods.isCommandDown() && ! mods.isCtrlDown() && ! mods.isAltDown())   // 2.2: the performance view
    {
        showPerformance (! performance.isVisible());
        return true;
    }
    return false;
}

bool MainComponent::savedWindowPosition (juce::Point<int>& topLeft) const
{
    if (! settings.hasWindowPosition)
        return false;

    // Only if the window would still be on a screen (a display may be gone).
    const juce::Rectangle<int> wanted (settings.windowX, settings.windowY, kWidth, kHeight);
    const auto* screen = juce::Desktop::getInstance().getDisplays().getDisplayForRect (wanted);
    if (screen == nullptr || ! screen->userBounds.toNearestInt().contains (wanted.withSize (kWidth / 2, 60)))
        return false;

    topLeft = { settings.windowX, settings.windowY };
    return true;
}

void MainComponent::rememberWindowPosition (juce::Point<int> topLeft)
{
    settings.hasWindowPosition = true;
    settings.windowX = topLeft.x;
    settings.windowY = topLeft.y;
    saveSettings();
}

//==============================================================================
void MainComponent::showSettings()
{
    if (settingsDialog != nullptr)
    {
        settingsDialog->toFront (true);
        return;
    }

    juce::DialogWindow::LaunchOptions launch;
    launch.content.setOwned (new SettingsPanel (deviceManager, updates, remote, options.settingsPage, &host.diagnosis(),
        new VmpPanel (settings, host.vmpPort, [this] { pushSettings(); }, [this] { return host.wetRequired() || settings.buses.enabled; }),
        new MidiTxPanel (host, settings),
        new BusPanel ([this] { return harmonizerOutput(); },
            [this] (const juce::String& name, int pair, const routing::Matrix& m)
            {
                settings.buses = m;
                host.setBuses (m);
                applyHarmonizerOutput (name, pair);
                pushSettings();
            })));
    options.settingsPage = 0;
    launch.dialogTitle = "Einstellungen";
    launch.dialogBackgroundColour = colour::window;
    launch.componentToCentreAround = this;   // over the main window, and scaled with it in fullscreen
    launch.escapeKeyTriggersCloseButton = true;
    launch.useNativeTitleBar = true;
    launch.resizable = false;
    settingsDialog = launch.launchAsync();
}

void MainComponent::showVoicingPanel()
{
    const auto& e = settings.engine;
    if (vm::smartActive (e))
    {
        auto editor = std::make_unique<SmartVoicingPanel> (e);
        juce::Component::SafePointer<MainComponent> owner (this);
        editor->onChange = [owner]
        {
            if (owner == nullptr || ! vm::smartActive (owner->settings.engine))
                return;
            if (auto* p = owner->smartPanel.getComponent())
            {
                p->writeTo (owner->settings.engine);
                owner->pushSettings();
            }
        };
        smartPanel = editor.get();
        launchCallout (std::move (editor), voicingRow);
        return;
    }
    const int voicing = vm::scale::clampVoicing (e.voicing);
    const bool isFree = voicing == vm::scale::kFreeVoicing;

    const int ownIndex = currentOwnVoicing();   // 2.3: an own voicing by its name
    auto panel = std::make_unique<VoicingPanel> (ownIndex >= 0 ? ownVoicings[(size_t) ownIndex].name : voicingTitle (voicing), isFree, vm::voicingMask (e), vm::scale::presetMask (voicing),
                                                 e.harmonySource == vm::HarmonySource::ExternalChords || e.harmonyMode == vm::HarmonyMode::Diatonic);
    juce::Component::SafePointer<MainComponent> safeThis (this);

    // The panel belongs to the type it was opened for; if the type changes meanwhile
    // (a foot switch, a preset), its clicks no longer apply.
    panel->onChange = [safeThis, voicing, isFree] (uint64_t mask)
    {
        if (safeThis == nullptr || safeThis->settings.engine.voicing != voicing)
            return;
        auto& engine = safeThis->settings.engine;
        if (isFree)
        {
            engine.freeVoicing = mask;
        }
        else
        {
            // Back at the type's own voices is the pure type again (no "FV", no changed preset).
            const auto own = vm::scale::presetMask (voicing);
            engine.voicingEdited = vm::scale::cleanFreeMask (mask) != own;
            engine.voicingVoices = engine.voicingEdited ? mask : own;
        }
        safeThis->pushSettings();
    };
    panel->onReset = [safeThis, voicing, isFree]
    {
        if (safeThis == nullptr || safeThis->settings.engine.voicing != voicing || isFree)
            return;
        auto& engine = safeThis->settings.engine;
        engine.voicingEdited = false;
        engine.voicingVoices = vm::scale::presetMask (voicing);
        safeThis->pushSettings();
    };
    panel->setOctavesOnly (e.doubleString);   // 2.2
    voicingPanel = panel.get();
    voicingPanelType = voicing;
    launchCallout (std::move (panel), voicingRow);
}

void MainComponent::showTrackingPanel()
{
    auto panel = std::make_unique<TrackingPanel> (trackingValues (settings.engine));
    juce::Component::SafePointer<MainComponent> safeThis (this);
    panel->onChange = [safeThis] (const TrackingPanel::Values& v)
    {
        if (safeThis == nullptr)
            return;
        auto& engine = safeThis->settings.engine;
        engine.octaveAttackGuard = v.attackOn;
        engine.octaveAttackMs = v.attackMs;
        engine.octaveSustainGuard = v.sustainOn;
        engine.octaveSustainMs = v.sustainMs;
        engine.jumpGuard = v.jumpOn;
        engine.jumpIntervalSemis = v.jumpInterval;
        engine.jumpWindowMs = v.jumpWindowMs;
        engine.jumpLockMs = v.jumpLockMs;
        engine.bridgeMs = v.bridgeMs;
        engine.freezeGraceMs = v.freezeGraceMs;
        engine.bleedSuppression = v.bleedOn;   // 2.3: Leersaiten-Daempfung (Geigen-Preset)
        engine.bleedStrength = v.bleedStrength;   // 2.4
        engine.bleedWindowMs = v.bleedWindowMs;
        engine.bleedRetrigger = v.bleedRetrigger;
        safeThis->pushSettings();
    };
    panel->setJumpLocked (settings.engine.doubleString, jumpLockedTip());   // 2.2
    trackingPanel = panel.get();
    launchCallout (std::move (panel), octaveButton);
}

//==============================================================================
// Externe Chords (2.1)

ChordPanel::Values MainComponent::chordPanelValues() const
{
    ChordPanel::Values v;
    v.input = settings.chordInputName;
    v.inputs = chordInput.availableInputs();
    v.inputOpen = chordInput.isInputOpen();
    v.sameAsRemote = settings.chordInputName.isNotEmpty() && settings.chordInputName == settings.midiInputName;
    v.split = settings.chordSplit;
    v.wholeKeyboard = settings.chordWholeKeyboard;
    v.latch = settings.chordLatch;
    v.hybridLockMs = settings.engine.hybridLockMs;   // per preset
    v.hybridB = settings.engine.chordMode == vm::ChordMode::HybridB;
    return v;
}

void MainComponent::showChordPanel()
{
    auto panel = std::make_unique<ChordPanel> (chordPanelValues());
    juce::Component::SafePointer<MainComponent> safeThis (this);

    panel->onChange = [safeThis] (const ChordPanel::Values& v)
    {
        if (safeThis == nullptr)
            return;
        auto& self = *safeThis;
        if (v.input != self.settings.chordInputName)
        {
            self.settings.chordInputName = v.input;
            self.chordInput.setInput (v.input);
        }
        self.settings.chordSplit = juce::jlimit (24, 96, v.split);
        self.settings.chordWholeKeyboard = v.wholeKeyboard;
        self.settings.chordLatch = v.latch;
        self.settings.engine.hybridLockMs = v.hybridLockMs;
        self.pushSettings();   // the engine gets the rig through hostSettings(); saves
    };
    panel->onLearn = [safeThis]
    {
        if (safeThis == nullptr)
            return;
        auto& self = *safeThis;
        if (self.chordLearning)
        {
            self.chordInput.learnNextKey (nullptr);   // clicked again: cancelled
            self.chordLearning = false;
        }
        else
        {
            self.chordLearning = true;
            self.chordInput.learnNextKey ([safeThis] (int note)
            {
                if (safeThis == nullptr)
                    return;
                auto& me = *safeThis;
                me.chordLearning = false;
                me.settings.chordSplit = juce::jlimit (24, 96, note);
                me.pushSettings();
                if (me.chordPanel != nullptr)
                {
                    me.chordPanel->setLearning (false);
                    me.chordPanel->setValues (me.chordPanelValues());
                }
            });
        }
        if (self.chordPanel != nullptr)
            self.chordPanel->setLearning (self.chordLearning);
    };
    panel->onReset = [safeThis]
    {
        if (safeThis != nullptr)
            safeThis->host.requestChordReset();
    };

    chordPanel = panel.get();
    launchCallout (std::move (panel), sourceRow);
}

//==============================================================================
// 2.4: Auto-Scale

AutoScalePanel::Values MainComponent::autoScalePanelValues() const
{
    const auto& e = settings.engine;
    AutoScalePanel::Values v;
    v.confidence = e.autoScaleConfidence;   // per preset
    v.notes = e.autoScaleNotes;
    v.lock = e.autoScaleLock;               // not stored
    v.startRoot = e.keyRoot;
    v.startMode = e.scaleMode;
    return v;
}

void MainComponent::showAutoScalePanel()
{
    auto panel = std::make_unique<AutoScalePanel> (autoScalePanelValues());
    juce::Component::SafePointer<MainComponent> safeThis (this);
    panel->onChange = [safeThis] (const AutoScalePanel::Values& v)
    {
        if (safeThis == nullptr)
            return;
        auto& self = *safeThis;
        auto& e = self.settings.engine;
        e.autoScaleConfidence = juce::jlimit (0.3f, 0.95f, v.confidence);
        e.autoScaleNotes = juce::jlimit (8, 16, v.notes);
        if (v.lock != e.autoScaleLock)
            self.toggleScaleLock();   // the path of the MIDI control: the same status goes out
        self.pushSettings();
    };
    autoScalePanel = panel.get();
    launchCallout (std::move (panel), sourceRow);
}

void MainComponent::toggleScaleLock()
{
    remoteControl (params::indexOf ("autoScaleLock"), true, 127);   // a note toggles it
}

juce::String MainComponent::showAutoScale (const AudioHost::Meters& m)
{
    const auto& e = settings.engine;
    if (auto* panel = autoScalePanel.getComponent())
    {
        AutoScalePanel::Live live;
        live.root = m.autoRoot;
        live.mode = m.autoMode;
        live.confidence = m.autoConfidence;
        live.locked = m.autoRoot >= 0 && e.autoScaleLock;
        panel->setLive (live);
    }

    const auto tip = U ("Die von Auto-Scale erkannte Tonart und wie sicher sie ist. Klick: einrasten (Lock Scale) oder l\xc3\xb6sen.");
    if (sourceValue.getTooltip() != tip)
        sourceValue.setTooltip (tip);
    if (m.autoRoot < 0)
        return e.autoScaleLock ? juce::String ("Lock") : U ("\xe2\x80\x93");

    // the longest text that fits the label: "D-Dur \xc2\xb7 82 %", "D-Dur 82 %", "D-Dur"
    const auto texts = autoscale::valueTexts (m.autoRoot, m.autoMode, m.autoConfidence, e.autoScaleLock);
    const auto f = sourceValue.getFont();
    const float room = (float) (sourceValue.getWidth() - sourceValue.getBorderSize().getLeftAndRight());
    for (const auto& t : texts)
        if (juce::GlyphArrangement::getStringWidth (f, t) <= room)
            return t;
    return texts[texts.size() - 1];
}

void MainComponent::showChord (const AudioHost::Meters& m, LiveFrame& f)
{
    const auto& e = settings.engine;
    const bool chords = e.harmonySource == vm::HarmonySource::ExternalChords;

    // the chord in force as a symbol ("Am7", "F\xe2\x99\xaf" "m7\xe2\x99\xad" "5"); empty before the first one
    std::string symbol;
    if (m.chordRoot >= 0)
    {
        vm::chord::Chord c;
        c.root = (int8_t) m.chordRoot;
        c.quality = (vm::chord::Quality) m.chordQuality;
        c.bass = (int8_t) m.chordBass;
        symbol = vm::chord::symbol (c, vm::chord::usesFlats (m.keyTonic));
    }

    // the display's note panel names it ("Harmonie Am7: ..."), cut at a character boundary if ever needed
    if (chords && ! symbol.empty())
    {
        size_t length = juce::jmin (symbol.size(), sizeof (f.chord) - 1);
        while (length > 0 && length < symbol.size() && (static_cast<unsigned char> (symbol[length]) & 0xC0) == 0x80)
            --length;
        std::memcpy (f.chord, symbol.data(), length);
        f.chord[length] = 0;
    }

    // the value of "Harmonie-Quelle": the chord, or what keeps it from coming
    juce::String text;
    bool problem = false;
    if (chords)
    {
        problem = ! options.demo && (settings.chordInputName.isEmpty() || ! chordInput.isInputOpen());   // the demo plays its own chords
        if (problem && settings.chordInputName.isEmpty())
            text = "kein MIDI";
        else if (problem)
            text = "getrennt";
        else
            text = symbol.empty() ? U ("\xe2\x80\x93") : juce::String::fromUTF8 (symbol.c_str());
    }
    if (e.harmonySource == vm::HarmonySource::AutoScale)   // 2.4: the key found
        text = showAutoScale (m);
    else if (sourceValue.getTooltip().isNotEmpty())
        sourceValue.setTooltip ({});
    if (sourceValue.getText() != text)
        sourceValue.setText (text, juce::dontSendNotification);
    const auto colourWanted = problem ? colour::problem : colour::text;
    if (sourceValue.findColour (juce::Label::textColourId) != colourWanted)
        sourceValue.setColour (juce::Label::textColourId, colourWanted);

    // the open callout: what is recognised, the held keys, the activity dot
    if (auto* panel = chordPanel.getComponent())
    {
        ChordPanel::Live live;
        live.root = m.chordRoot;
        live.quality = m.chordQuality;
        live.bass = m.chordBass;
        live.scaleRoot = m.chordScaleRoot;
        live.scaleType = m.chordScaleType;
        live.keyTonic = m.keyTonic;
        live.active = m.chordActive;
        std::copy (std::begin (m.chordKeys), std::end (m.chordKeys), live.keys);
        live.messages = chordInput.messagesReceived();
        panel->setLive (live);
    }
    else if (chordLearning)
    {
        // the callout was closed while "Lernen" waited for a key: nothing is learned (critique 2.14)
        chordInput.learnNextKey (nullptr);
        chordLearning = false;
    }
}

juce::String MainComponent::audioOutputInfo (bool& isProblem) const
{
    // Shown only until the window has the routing (with audio it gets it at once).
    isProblem = false;
    if (! options.openAudio)
        return U ("Vorschau ohne Audio.");

    if (auto* device = deviceManager.getCurrentAudioDevice(); device != nullptr && device->getActiveOutputChannels().countNumberOfSetBits() > 0)
        return U ("Ausgang: ") + deviceManager.getAudioDeviceSetup().outputDeviceName;

    isProblem = settings.engine.rendersAudio();
    return U ("Kein Audio-Ausgang. Oben ein Ausgabeger\xc3\xa4t w\xc3\xa4hlen.");
}

AudioPanel::Values MainComponent::audioPanelValues() const
{
    const auto& e = settings.engine;
    AudioPanel::Values values;
    values.effects = e;
    values.on = e.audioHarmony;
    values.formant = e.formantCurve;
    values.hiCut = e.hiCutCurve;
    values.dropVoicing = e.dropVoicing;
    values.ensemble = e.ensemble;
    values.vibratoCoupling = e.vibratoCoupling;
    values.stereoSpread = e.stereoSpread;
    values.harmonyGainDb = e.harmonyGainDb;
    values.dryKill = e.dryKill;
    // 2.2
    values.harmonyTrimDb = e.harmonyTrimDb;
    values.level = e.harmonyLevelCurve;
    values.lowestNote = e.lowestNote;
    values.pitchSmoothing = e.harmonyPitchSmoothing;   // 2.3
    values.piezoTame = e.piezoTame;                    // 2.4
    values.lowPresenceDb = e.lowPresenceDb;
    return values;
}

// 2.4: the harmonizer window grew to 772 px. On a short screen (1280 x 800 with the Dock at the
// bottom) the dialog would be cut off at the bottom, where the piezo EQ sits, so there the panel is
// shown scaled down to fit.
namespace
{
    class FitHolder : public juce::Component
    {
    public:
        FitHolder (juce::Component* inner, float scale)
        {
            content.reset (inner);
            addAndMakeVisible (*content);
            content->setTransform (juce::AffineTransform::scale (scale));
            setSize (juce::roundToInt ((float) content->getWidth() * scale), juce::roundToInt ((float) content->getHeight() * scale));
        }
        juce::Component* inner() const noexcept   { return content.get(); }

    private:
        std::unique_ptr<juce::Component> content;
    };
}

AudioPanel* MainComponent::audioPanelIn (juce::Component* content)
{
    if (auto* holder = dynamic_cast<FitHolder*> (content))
        content = holder->inner();
    return dynamic_cast<AudioPanel*> (content);
}

float MainComponent::audioPanelFit() const
{
    const auto* screen = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds());
    if (screen == nullptr)
        return 1.0f;
    const float view = juce::Component::getApproximateScaleFactorForComponent (this);   // fullscreen scales the dialog too
    const float need = (float) AudioPanel::kHeight * view;
    const float room = (float) screen->userArea.getHeight() - 52.0f;   // the title bar and the 12 px JUCE keeps free around it
    return need > room && room > 300.0f ? room / need : 1.0f;
}

void MainComponent::showAudioPanel (AudioPanel::Page pageToShow)
{
    if (audioDialog != nullptr)
    {
        if (auto* open = audioPanelIn (audioDialog->getContentComponent()))
            open->showPage (pageToShow);
        audioDialog->toFront (true);
        return;
    }

    const auto values = audioPanelValues();

    bool problem = false;
    const auto info = audioOutputInfo (problem);
    auto* panel = new AudioPanel (values, info);
    panel->showPage (pageToShow);
    panel->setOutputInfo (info, problem);
    if (options.openAudio)
        panel->setOutput (harmonizerOutput());   // from now on the info line says where the voices go

    juce::Component::SafePointer<MainComponent> safeThis (this);
    juce::Component::SafePointer<AudioPanel> safePanel (panel);
    panel->onChange = [safeThis, safePanel] (const AudioPanel::Values& v)
    {
        if (safeThis == nullptr)
            return;
        auto& engine = safeThis->settings.engine;
        const bool startHarmony = v.on && ! engine.audioHarmony && ! engine.triad;
        if (startHarmony)
        {
            engine.midiHarmony = false;
            engine.triad = true;
        }
        engine.audioHarmony = v.on;
        engine.formantCurve = v.formant;
        engine.hiCutCurve = v.hiCut;
        engine.dropVoicing = v.dropVoicing;
        engine.ensemble = v.ensemble;
        engine.vibratoCoupling = v.vibratoCoupling;
        engine.stereoSpread = v.stereoSpread;
        engine.harmonyGainDb = v.harmonyGainDb;
        if (engine.dryKill != v.dryKill)
        {
            engine.soloExplicit = true;
            engine.audioSolo = ! v.dryKill;
        }
        engine.dryKill = v.dryKill;
        engine.harmonyTrimDb = v.harmonyTrimDb;      // 2.2
        engine.harmonyLevelCurve = v.level;          // 2.2: the profile's, saved with it
        engine.harmonyPitchSmoothing = v.pitchSmoothing;   // 2.3
        engine.piezoTame = v.piezoTame;                    // 2.4
        engine.lowPresenceDb = v.lowPresenceDb;
        v.applyEffects (engine);
        if (startHarmony) safeThis->applySettingsToControls();
        else safeThis->pushSettings();

        if (safePanel != nullptr)
        {
            bool isProblem = false;
            const auto text = safeThis->audioOutputInfo (isProblem);
            safePanel->setOutputInfo (text, isProblem);
        }
        safeThis->refreshAudioPanelOutput();
    };
    panel->onOutputChange = [safeThis] (const juce::String& device, int pair)
    {
        if (safeThis != nullptr)
            safeThis->applyHarmonizerOutput (device, pair);
    };
    panel->onApplyToAllPresets = [safeThis]
    {
        if (safeThis != nullptr)
            safeThis->askApplySoundToAllPresets();
    };

    juce::DialogWindow::LaunchOptions launch;
    const float fit = audioPanelFit();
    if (fit < 1.0f)
        launch.content.setOwned (new FitHolder (panel, fit));
    else
        launch.content.setOwned (panel);
    launch.dialogTitle = "Audio-Harmonizer";
    launch.dialogBackgroundColour = colour::window;
    launch.componentToCentreAround = this;   // over the main window, and scaled with it in fullscreen
    launch.escapeKeyTriggersCloseButton = true;
    launch.useNativeTitleBar = true;
    launch.resizable = false;
    audioDialog = launch.launchAsync();
}

//==============================================================================
// The harmonizer output (2.1): device and channel pair, chosen in the harmonizer window

namespace
{
    // Probe the devices separately, before JUCE creates the private aggregate.
    // Its initial rate can come from the input, even when BlackHole is the clock
    // used by MainStage. These handles only read properties and are never opened.
    routing::Timing blackHoleClock (juce::AudioIODeviceType& type, const juce::String& input,
                                    const juce::String& output, int preferredBuffer)
    {
        std::unique_ptr<juce::AudioIODevice> sink (type.createDevice (output, {}));
        if (sink == nullptr)
            return {};
        std::unique_ptr<juce::AudioIODevice> source;
        if (input.isNotEmpty())
        {
            source.reset (type.createDevice ({}, input));
            if (source == nullptr)
                return {};
        }
        auto& interfaceDevice = source != nullptr ? *source : *sink;
        const auto rates = interfaceDevice.getAvailableSampleRates();
        const auto inputs = interfaceDevice.getAvailableBufferSizes();
        const auto outputs = sink->getAvailableBufferSizes();
        return routing::blackHoleTiming (sink->getCurrentSampleRate(), preferredBuffer,
                                         { rates.begin(), rates.end() }, { inputs.begin(), inputs.end() },
                                         { outputs.begin(), outputs.end() });
    }
}

void MainComponent::protectMonitor()
{
    auto output = settings.harmonizerOutputDevice;
    if (output.isEmpty())
        if (auto* type = deviceManager.getCurrentDeviceTypeObject())
            output = type->getDeviceNames (false)[type->getDefaultDeviceIndex (false)];
    host.setBuses (settings.buses);
    host.setBlackHoleSelected (routing::blackHole (output.toStdString()));
    if (host.wetRequired())
        settings.dryThrough = false;
}

int MainComponent::outputChannelCount (const juce::String& name) const
{
    if (name.isEmpty())
        return 0;

    if (auto* device = deviceManager.getCurrentAudioDevice(); device != nullptr && deviceManager.getAudioDeviceSetup().outputDeviceName == name)
        return device->getOutputChannelNames().size();

    // Not open: asked without opening it.
    if (auto* type = deviceManager.getCurrentDeviceTypeObject())
        if (std::unique_ptr<juce::AudioIODevice> probe { type->createDevice (name, {}) })
            return probe->getOutputChannelNames().size();
    return 0;
}

void MainComponent::prepareAudioState (juce::XmlElement& state)
{
    juce::AudioIODeviceType* type = nullptr;
    for (auto* candidate : deviceManager.getAvailableDeviceTypes())
        if (type == nullptr || candidate->getTypeName() == state.getStringAttribute ("deviceType"))
            type = candidate;
    if (type == nullptr)
        return;

    type->scanForDevices();
    const auto outputs = type->getDeviceNames (false);
    // Older JUCE state used a single field which overrides both split names.
    const auto legacy = state.getStringAttribute ("audioDeviceName");
    if (legacy.isNotEmpty())
    {
        state.setAttribute ("audioInputDeviceName", legacy);
        state.setAttribute ("audioOutputDeviceName", legacy);
        state.removeAttribute ("audioDeviceName");
    }
    const auto savedOutput = state.getStringAttribute ("audioOutputDeviceName");

    // The first start of 2.1: an output chosen in 2.0's settings window (not just the macOS
    // default) becomes the harmonizer's output, on the channels it had.
    if (! settings.harmonizerOutputStored)
    {
        const auto defaultOutput = outputs[type->getDefaultDeviceIndex (false)];
        if (savedOutput.isNotEmpty() && savedOutput != defaultOutput)
        {
            juce::BigInteger channels;
            channels.parseString (state.getStringAttribute ("audioDeviceOutChans"), 2);
            settings.harmonizerOutputDevice = savedOutput;
            settings.harmonizerOutputPair = juce::jlimit (0, 31, juce::jmax (0, channels.findNextSetBit (0)) / 2);
        }
        settings.harmonizerOutputStored = true;
        saveSettings();
    }

    std::vector<std::string> names;
    for (const auto& name : outputs)
        names.push_back (name.toStdString());
    const auto target = settings.harmonizerOutputDevice.isNotEmpty() ? settings.harmonizerOutputDevice
                                                                    : outputs[type->getDefaultDeviceIndex (false)];
    // Never open a previous session's BlackHole with a stale rate. Let
    // reconcileAudio add the output after the input has safely started.
    const bool blackHole = routing::blackHole (target.toStdString());
    if (blackHole || routing::blackHole (savedOutput.toStdString()) || ! routing::keepSavedOutput (savedOutput.toStdString(), names))
    {
        state.removeAttribute ("audioOutputDeviceName");
        state.removeAttribute ("audioDeviceOutChans");
        if (blackHole || routing::blackHole (savedOutput.toStdString()))
            state.removeAttribute ("audioDeviceRate");
        if (blackHole && outputs.contains (target))
        {
            const auto t = blackHoleClock (*type, state.getStringAttribute ("audioInputDeviceName"), target,
                                           state.getIntAttribute ("audioDeviceBufferSize"));
            if (t.usable())
            {
                state.setAttribute ("audioDeviceRate", t.rate);
                state.setAttribute ("audioDeviceBufferSize", t.buffer);
            }
        }
    }
}

void MainComponent::reconcileAudio()
{
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    if (! options.openAudio || type == nullptr || reconciling)
        return;

    protectMonitor();
    const auto setup = deviceManager.getAudioDeviceSetup();
    auto* device = deviceManager.getCurrentAudioDevice();
    const auto inputs = type->getDeviceNames (true);
    const auto outputs = type->getDeviceNames (false);
    const auto toStd = [] (const juce::StringArray& list)
    {
        std::vector<std::string> out;
        for (const auto& name : list)
            out.push_back (name.toStdString());
        return out;
    };

    routing::Wish wish;
    wish.input = wantedInput.toStdString();
    wish.output = settings.harmonizerOutputDevice.toStdString();
    wish.pair = settings.harmonizerOutputPair;
    wish.multiOut = settings.buses.enabled;
    wish.harmonizerOn = settings.engine.rendersAudio() || settings.dryThrough || wish.multiOut;

    routing::InUse inUse;
    if (device != nullptr)
    {
        inUse.input = setup.inputDeviceName.toStdString();
        const auto active = device->getActiveOutputChannels();
        if (active.countNumberOfSetBits() > 0)
        {
            inUse.output = setup.outputDeviceName.toStdString();
            inUse.outputChannels.first = active.findNextSetBit (0);
            inUse.outputChannels.count = active.countNumberOfSetBits();
        }
    }

    // 2.2: while the calibration runs, its sound examples need an output: with Automatisch and none
    // open, the macOS default on Out 1/2 (a chosen device is opened anyway, on its pair)
    const bool forCalibration = calibrating && ! wish.harmonizerOn && wish.output.empty() && inUse.output.empty();
    if (forCalibration)
    {
        wish.harmonizerOn = true;
        wish.pair = 0;
    }

    routing::Present present;
    present.inputs = toStd (inputs);
    present.outputs = toStd (outputs);
    present.defaultOutput = outputs[type->getDefaultDeviceIndex (false)].toStdString();
    present.wantedOutputChannels = outputChannelCount (settings.harmonizerOutputDevice.isNotEmpty() ? settings.harmonizerOutputDevice
                                                                                                    : juce::String (present.defaultOutput));

    const auto d = routing::reconcile (wish, inUse, present);
    const bool changed = d.action != routing::Decision::Action::none;
    auto next = setup;
    if (changed)
    {
        next.inputDeviceName = d.input;
        next.outputDeviceName = d.output;
        next.useDefaultOutputChannels = false;
        next.outputChannels.clear();
        if (d.outputChannels.count > 0)
            next.outputChannels.setRange (d.outputChannels.first, d.outputChannels.count, true);
    }

    // Also check a route which is already open. An interface or BlackHole
    // can have changed its clock or buffer without changing its name.
    const bool blackHole = routing::blackHole (next.outputDeviceName.toStdString());
    routing::Timing timing;
    if (blackHole)
    {
        timing = blackHoleClock (*type, next.inputDeviceName, next.outputDeviceName, next.bufferSize);
        if (timing.usable())
        {
            next.sampleRate = timing.rate;
            next.bufferSize = timing.buffer;
        }
    }
    if (! changed && (! blackHole || (timing.usable() && next == setup)))
    {
        lastReconcile = {};
        outputError = {};
        return;
    }

    // Remember failed attempts, including their clock. A later rate change
    // or a device returning should trigger a new attempt, never a busy loop.
    const auto signature = next.inputDeviceName + "|" + next.outputDeviceName + "|" + next.outputChannels.toString (2)
                         + "|" + juce::String (timing.rate) + "|" + juce::String (timing.buffer)
                         + "|" + inputs.joinIntoString ("/") + "|" + outputs.joinIntoString ("/");
    if (signature == lastReconcile)
        return;
    lastReconcile = signature;
    const juce::ScopedValueSetter<bool> busy (reconciling, true);
    outputError = {};
    if (blackHole && ! timing.usable())
    {
        outputError = timing.rate > 0 ? U ("BlackHole und Eingang haben keine gemeinsame Puffergröße.")
                                      : U ("BlackHole nicht synchron. In Audio-MIDI-Setup Eingang und Ausgang auf dieselbe Rate stellen.");
    }
    else
    {
        outputError = deviceManager.setAudioDeviceSetup (next, true);
        if (blackHole && outputError.isEmpty())
        {
            auto* opened = deviceManager.getCurrentAudioDevice();
            if (opened == nullptr || std::abs (opened->getCurrentSampleRate() - timing.rate) >= 0.1)
                outputError = U ("BlackHole hat die gewählte Abtastrate nicht übernommen.");
        }
    }
    if (blackHole && outputError.isNotEmpty())
    {
        // Keep the violin and MIDI running, never fall back to speakers.
        next.outputDeviceName = {};
        next.outputChannels.clear();
        next.useDefaultOutputChannels = false;
        next.sampleRate = 0;
        const auto actual = deviceManager.getAudioDeviceSetup();
        if (deviceManager.getCurrentAudioDevice() == nullptr || actual.outputDeviceName.isNotEmpty()
            || actual.inputDeviceName != next.inputDeviceName)
            deviceManager.setAudioDeviceSetup (next, true);
        return;
    }
    if (forCalibration && d.action == routing::Decision::Action::openDefault)
        calibrationOpenedOutput = true;   // 2.2: closed again when the calibration ends (setCalibrating)
}

void MainComponent::reconcileLater()
{
    if (reconcileQueued || reconciling || ! options.openAudio)
        return;
    reconcileQueued = true;
    juce::Component::SafePointer<MainComponent> safeThis (this);
    juce::MessageManager::callAsync ([safeThis]
    {
        if (safeThis == nullptr)
            return;
        safeThis->reconcileQueued = false;
        safeThis->reconcileAudio();
        safeThis->refreshAudioPanelOutput();
    });
}

void MainComponent::applyHarmonizerOutput (const juce::String& device, int pair)
{
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    const auto defaultOutput = type != nullptr ? type->getDeviceNames (false)[type->getDefaultDeviceIndex (false)] : juce::String();
    const int channels = outputChannelCount (device.isNotEmpty() ? device : defaultOutput);

    settings.harmonizerOutputDevice = device;
    settings.harmonizerOutputPair = channels > 0 ? routing::clampPair (pair, channels) : juce::jlimit (0, 31, pair);
    settings.harmonizerOutputStored = true;
    saveSettings();
    lastReconcile = {};

    // Explicit, automatic and hot-plug routes share the same timing check.
    reconcileAudio();
    refreshAudioPanelOutput();
}

AudioPanel::Output MainComponent::harmonizerOutput() const
{
    AudioPanel::Output o;
    o.matrix = settings.buses;
    o.notice = outputError;
    o.wetRequired = host.wetRequired() && !settings.buses.enabled;
    if (auto* type = deviceManager.getCurrentDeviceTypeObject())
    {
        o.devices = type->getDeviceNames (false);
        o.systemDefault = o.devices[type->getDefaultDeviceIndex (false)];
    }
    o.chosen = settings.harmonizerOutputDevice;
    o.chosenMissing = o.chosen.isNotEmpty() && ! o.devices.contains (o.chosen);
    o.pair = settings.harmonizerOutputPair;

    const auto setup = deviceManager.getAudioDeviceSetup();
    o.inputDevice = setup.inputDeviceName;
    if (auto* device = deviceManager.getCurrentAudioDevice();
        device != nullptr && device->getActiveOutputChannels().countNumberOfSetBits() > 0 && setup.outputDeviceName.isNotEmpty()
        && (o.chosen.isEmpty() || o.chosen == setup.outputDeviceName))
    {
        o.outputDevice = setup.outputDeviceName;
        const auto names = device->getOutputChannelNames();
        const int n = names.size();
        for (int i = 0; i < routing::pairCount (n); ++i)
        {
            o.pairs.add (juce::String (routing::pairLabel (i, n)));
            const auto ch = routing::channelsFor (i, n);
            juce::StringArray parts;
            for (int c = ch.first; c < ch.first + ch.count; ++c)
                parts.add (names[c]);
            o.pairDetails.add (parts.joinIntoString (U (" \xc2\xb7 ")));
        }
    }
    o.available = o.chosenMissing ? 0 : outputChannelCount (o.chosen.isNotEmpty() ? o.chosen : o.systemDefault);
    o.clocksDiffer = routing::clocksDiffer (o.inputDevice.toStdString(), o.outputDevice.toStdString());
    return o;
}

void MainComponent::refreshAudioPanelOutput()
{
    if (! options.openAudio || audioDialog == nullptr)
        return;
    if (auto* panel = audioPanelIn (audioDialog->getContentComponent()))
        panel->setOutput (harmonizerOutput());
}

void MainComponent::askApplySoundToAllPresets()
{
    presets->refresh();
    const int count = (int) presets->entries().size();
    if (count == 0)
    {
        showNotice (U ("Es sind keine Presets gespeichert, in die die Kurven \xc3\xbc" "bernommen werden k\xc3\xb6nnten."), 5);
        return;
    }

    const auto& e = settings.engine;
    const auto level = e.harmonyGainDb <= -59.95f ? U ("\xe2\x88\x92\xe2\x88\x9e dB") : signedDb (e.harmonyGainDb);
    const auto where = count == 1 ? U ("in das gespeicherte Preset") : U ("in alle ") + juce::String (count) + U (" Presets");
    juce::Component* associated = audioDialog != nullptr ? audioDialog->getContentComponent() : static_cast<juce::Component*> (this);

    juce::Component::SafePointer<MainComponent> safeThis (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::NoIcon)
                                      .withTitle (U ("Auf alle Presets anwenden?"))
                                      .withMessage (U ("Formant- und High-Cut-Kurve, der Harmonie-Pegel (") + level
                                                    + U (") und der Harmonizer-Eingang (Trim ") + signedDb (e.harmonyTrimDb) + U (") werden ") + where   // 2.2
                                                    + U (" \xc3\xbc" "bernommen. Alles andere in den Presets bleibt."))
                                      .withButton (U ("\xc3\x9c" "bernehmen"), 1)
                                      .withButton ("Abbrechen", 0)
                                      .withAssociatedComponent (associated),
                                  [safeThis] (int result)
    {
        if (safeThis == nullptr || result != 1)
            return;

        // the one function the calibration uses too: copied as they are (no voice-count
        // adjustment, that is the calibration's), no undo (critique 2.11)
        PresetUndo ignored;
        const int total = (int) safeThis->presets->entries().size();
        safeThis->applySoundToAllPresets (vm::calib::SoundValues::of (safeThis->settings.engine), 0, ignored);
        const int written = (int) ignored.entries.size();
        const int failed = juce::jmax (0, total - written);

        if (failed > 0)
            safeThis->showNotice (juce::String (failed) + (failed == 1 ? U (" Preset lie\xc3\x9f sich nicht schreiben.") : U (" Presets lie\xc3\x9f" "en sich nicht schreiben.")), 8);
        else
            safeThis->showNotice (written == 1 ? U ("In das Preset \xc3\xbc" "bernommen.") : U ("In ") + juce::String (written) + U (" Presets \xc3\xbc" "bernommen."), 5);
    });
}

/** The smallest buffer the interface offers from 64 samples up: every sample of it is delay. */
void MainComponent::useSmallBuffer()
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        int best = 0;
        for (int size : device->getAvailableBufferSizes())
            if (size >= 64 && (best == 0 || size < best))
                best = size;

        auto setup = deviceManager.getAudioDeviceSetup();
        if (best > 0 && best < setup.bufferSize)
        {
            setup.bufferSize = best;
            deviceManager.setAudioDeviceSetup (setup, true);
        }
    }
}

/** The factory preset: everything that costs time is off or at its shortest.
    Key, harmony and MIDI settings stay as they are. */
void MainComponent::applyLowestLatency()
{
    // 2.1: the instrument profile (gain, thresholds, tracking filters, lowest note) stays.
    vm::applyLowestLatency (settings.engine);
    settings.bufferChosen = false;   // the preset decides the buffer again
    useSmallBuffer();
    applySettingsToControls();

    if (settings.engine.jumpGuard)
        showNotice (U ("Lowest Latenz: Der Sprungschutz im Geigen-Preset bleibt an \xe2\x80\x93 weite Spr\xc3\xbcnge kommen bis zu ")
                        + milliseconds (settings.engine.jumpLockMs) + U (" sp\xc3\xa4ter."),
                    6);
}

//==============================================================================
// Instrument profiles (2.1)

void MainComponent::refreshProfileBar()
{
    profileBar.show (profiles.list, outsideValues.has_value(), outsideVersion);
}

void MainComponent::applyProfileValues (const vm::ProfileValues& values)
{
    const auto v = values;   // a copy: `values` may live in the list, which saving updates
    v.applyTo (settings.engine);

    if (std::abs (v.deadZone - cameraSettings.pad.deadZone) > 1.0e-4f)
    {
        auto next = cameraSettings;
        next.pad.deadZone = v.deadZone;
        applyCameraSettings (next);
        if (cameraPanel != nullptr)
            cameraPanel->setDeadZone (v.deadZone);   // its next change must not write the old one back
    }

    applySettingsToControls();   // engine, controls, an open tracking callout; saves
}

void MainComponent::selectProfile (int id)
{
    if (calibrating || id == profiles.list.activeId() || ! profiles.list.setActive (id))
    {
        refreshProfileBar();   // the box shows the active profile again
        return;
    }

    profiles.markChanged();
    if (const auto* active = profiles.list.activeProfile())
        applyProfileValues (active->values);
    refreshProfileBar();
    store->flush();
}

void MainComponent::stepProfile (int delta)
{
    if (calibrating || profiles.list.all().size() < 2)
        return;

    selectProfile (profiles.list.step (profiles.list.activeId(), delta));
    if (const auto* active = profiles.list.activeProfile())
        showNotice (U ("Geigen-Preset: ") + juce::String::fromUTF8 (active->name.c_str()), 3);
}

void MainComponent::createProfile (const juce::String& name, bool factoryValues)
{
    if (calibrating)
        return;

    const auto values = factoryValues ? vm::ProfileValues() : vm::ProfileValues::of (settings.engine, cameraSettings.pad.deadZone);
    const int id = profiles.list.add (ProfileStore::cleanName (name).toStdString(), values);
    profiles.markChanged();
    selectProfile (id);
}

void MainComponent::renameProfile (int id, const juce::String& name)
{
    if (profiles.list.rename (id, ProfileStore::cleanName (name).toStdString()))
    {
        profiles.markChanged();
        saveSettings();
        store->flush();
    }
    refreshProfileBar();
}

void MainComponent::removeProfile (int id)
{
    if (calibrating)
        return;

    if (profiles.list.remove (id) != 0)
    {
        profiles.markChanged();
        if (const auto* active = profiles.list.activeProfile())
            applyProfileValues (active->values);   // the next one, if the active one went
        store->flush();
    }
    refreshProfileBar();
}

void MainComponent::adoptOutsideValues()
{
    if (! outsideValues.has_value() || calibrating)
        return;

    const auto values = *outsideValues;
    outsideValues.reset();
    applyProfileValues (values);
    refreshProfileBar();
    store->flush();

    if (const auto* active = profiles.list.activeProfile())
        showNotice (U ("Werte aus Version ") + outsideVersion + U (" ins Geigen-Preset ")
                        + quoted (juce::String::fromUTF8 (active->name.c_str())) + U (" \xc3\xbc" "bernommen."),
                    6);
}

void MainComponent::showNotice (const juce::String& text, int seconds)
{
    noticeText = text;
    noticeSeconds = juce::jmax (1, seconds);
    // before the start animation has ended the time counts from its end (onFinished)
    noticeUntil = splashDone ? juce::Time::getMillisecondCounter() + (juce::uint32) noticeSeconds * 1000u : 0;
}

//==============================================================================
// The automatic calibration (2.1, "Einmessen"): the wizard's window and the host it works through

class MainComponent::CalibrationWindow final : public juce::DialogWindow
{
public:
    CalibrationWindow (CalibrationSession& s, CalibrationWizard* wizard, float scale)
        : juce::DialogWindow (U ("Einmessen"), colour::window, true, true, scale), session (s)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (wizard, true);
        setResizable (false, false);
    }

    // the close button and ESC: "Abbrechen" before saving, "Fertig" after
    void closeButtonPressed() override   { session.close(); }

private:
    CalibrationSession& session;
};

void MainComponent::showCalibration (int demo)
{
    if (calibration != nullptr)
    {
        if (calibrationDialog != nullptr)
            calibrationDialog->toFront (true);
        return;
    }

    // an open callout goes first (it would show values the draft changes)
    for (juce::Component* open : { static_cast<juce::Component*> (trackingPanel.getComponent()),
                                   static_cast<juce::Component*> (voicingPanel.getComponent()),
                                   static_cast<juce::Component*> (smartPanel.getComponent()),
                                   static_cast<juce::Component*> (chordPanel.getComponent()) })
        if (open != nullptr)
            if (auto* box = open->findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();

    calibration = std::make_unique<CalibrationSession> (static_cast<CalibrationHost&> (*this));
    calibration->onClose = [this] { closeCalibration(); };   // always asynchronous, never once the session is gone
    auto* wizard = new CalibrationWizard (*calibration);
    if (demo >= 0)
        calibration->showDemo ((CalibrationSession::Demo) demo);

    // centred over the main view, and scaled with it in fullscreen (ui 4.8)
    auto* window = new CalibrationWindow (*calibration, wizard, juce::Component::getApproximateScaleFactorForComponent (this));
    window->centreAroundComponent (this, window->getWidth(), window->getHeight());
    window->setVisible (true);
    window->enterModalState (true, nullptr, false);
    calibrationDialog = window;
}

void MainComponent::closeCalibration()
{
    if (calibrationDialog != nullptr)
    {
        calibrationDialog->exitModalState (0);
        delete calibrationDialog.getComponent();   // the wizard before the session (it points at it)
    }
    calibration = nullptr;                         // after close() or abort() nothing is left to end
}

juce::String MainComponent::profileName() const
{
    const auto* p = profiles.list.activeProfile();
    return p != nullptr ? juce::String::fromUTF8 (p->name.c_str()) : U ("Standard");
}

juce::String MainComponent::presetLabel() const
{
    const int slot = presetBar->currentSlot();
    const auto* entry = presets->find (slot);
    return entry != nullptr ? PresetStore::label (slot, entry->name) : juce::String();
}

/** "Fireface UCX · Eingang 1 · 48 kHz · 128 Samples → Fireface UCX" (also the report's audio.device). */
juce::String MainComponent::audioDescription() const
{
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr)
        return U ("kein Audioger\xc3\xa4t");

    const auto setup = deviceManager.getAudioDeviceSetup();
    const int input = juce::jmax (0, device->getActiveInputChannels().findNextSetBit (0)) + 1;
    const double kHz = device->getCurrentSampleRate() / 1000.0;
    const bool whole = std::abs (kHz - std::round (kHz)) < 0.005;
    auto text = setup.inputDeviceName + U (" \xc2\xb7 Eingang ") + juce::String (input) + U (" \xc2\xb7 ")
              + (whole ? juce::String (juce::roundToInt (kHz)) : decimalComma (kHz, 1)) + U (" kHz \xc2\xb7 ")
              + juce::String (device->getCurrentBufferSizeSamples()) + " Samples";
    if (setup.outputDeviceName.isNotEmpty() && device->getActiveOutputChannels().countNumberOfSetBits() > 0)
        text << U (" \xe2\x86\x92 ") << setup.outputDeviceName;
    return text;
}

void MainComponent::setCalibrationMode (int mode)
{
    settings.calibrationMode = juce::jlimit (0, 1, mode);
    saveSettings();
}

void MainComponent::setLastCalibration (const juce::String& json)
{
    settings.lastCalibration = json;
    saveSettings();
    store->flush();
}

void MainComponent::setCalibrating (bool on)
{
    calibrating = on;
    profileBar.setEnabled (! on);   // no profile changes while the wizard runs (the status line says why)
    if (on)
    {
        lastReconcile = {};
        reconcileAudio();   // 2.2: the sound examples need an open output (see reconcileAudio)
        return;
    }

    // 2.2: an output opened only for the sound examples closes again once, now that no take runs:
    // a MIDI-only rig keeps running on its input alone and never restarts for an output on stage.
    // Not if the harmonizer was switched on or an output chosen meanwhile.
    const bool close = calibrationOpenedOutput && options.openAudio && ! settings.engine.rendersAudio() && ! settings.dryThrough
                       && settings.harmonizerOutputDevice.isEmpty() && deviceManager.getCurrentAudioDevice() != nullptr;
    calibrationOpenedOutput = false;
    if (! close)
        return;
    auto next = deviceManager.getAudioDeviceSetup();
    next.outputDeviceName = {};
    next.useDefaultOutputChannels = false;
    next.outputChannels.clear();
    lastReconcile = {};
    {
        const juce::ScopedValueSetter<bool> busy (reconciling, true);
        deviceManager.setAudioDeviceSetup (next, true);
    }
    if (auto state = deviceManager.createStateXml())
        store->saveAudioState (*state);   // the input-only setup, also for the next start
    refreshAudioPanelOutput();
}

// --- the draft: live, never on disk (calibration.md 5.2, critique 2.7 and 2.8)

void MainComponent::setLiveDeadZone (float zone)
{
    cameraSettings.pad.deadZone = zone;   // the pad uses it from the next frame
    settings.cameraJson = cameraSettings.toJson();
    if (cameraPanel != nullptr)
        cameraPanel->setDeadZone (zone);   // an open or docked panel must not write its old copy back (critique 2.8)
}

void MainComponent::showDraft (const vm::calib::DetectionValues& detection, const vm::calib::SoundValues& sound)
{
    if (! draftSaved.has_value())
    {
        draftSaved = settings.engine;
        draftSavedDeadZone = cameraSettings.pad.deadZone;
    }
    detection.applyTo (settings.engine);
    sound.applyTo (settings.engine);
    setLiveDeadZone (detection.deadZone);
    applySettingsToControls();   // engine, controls, the harmonizer window; saveSettings() writes forDisk()
}

void MainComponent::endDraft()
{
    if (! draftSaved.has_value())
        return;

    vm::calib::copyCalibratedFields (*draftSaved, settings.engine);
    const float zone = draftSavedDeadZone;
    draftSaved.reset();
    setLiveDeadZone (zone);
    applySettingsToControls();
}

void MainComponent::commitDraft()
{
    draftSaved.reset();   // the live state (Nachher) is the saved one from now on
}

// --- saving

bool MainComponent::saveDetection (const vm::calib::DetectionValues& values)
{
    applyProfileValues (values);   // engine, the camera dead zone (and an open panel's copy), controls
    saveSettings();                // the active profile and the plain keys
    store->flush();
    return true;
}

bool MainComponent::saveSound (const vm::calib::SoundValues& values)
{
    values.applyTo (settings.engine);
    bool ok = true;
    if (const int slot = presetBar->currentSlot(); slot > 0)
        ok = presets->patch (slot, fields::subset (settings.engine, { "formantCurve", "hiCutCurve", "harmonyGainDb" }));
    // 2.2: the level per string belongs to the Geigen-Preset (saved with it by applySettingsToControls)
    refreshPresetImage();
    applySettingsToControls();   // writes the settings file
    store->flush();
    return ok;
}

/** critique 2.11: the wizard passes the measured voice count (the level is adapted to each preset's
    voices, -24 .. +6); the harmonizer window passes 0 (copied, clamped to the control's -60 .. +6). */
bool MainComponent::applySoundToAllPresets (const vm::calib::SoundValues& values, int measuredVoices, PresetUndo& undo)
{
    presets->refresh();
    bool ok = true;
    for (const auto& entry : presets->entries())
    {
        vm::Settings preset = settings.engine;
        if (! presets->load (entry.slot, preset))
        {
            ok = false;
            continue;
        }

        auto adapted = values;
        adapted.harmonyGainDb = measuredVoices > 0
            ? vm::calib::detail::levelForVoices (values.harmonyGainDb, measuredVoices, vm::calib::detail::voicesAt69 (preset))
            : juce::jlimit (-60.0f, 6.0f, values.harmonyGainDb);
        adapted.applyTo (preset);
        preset.harmonyTrimDb = settings.engine.harmonyTrimDb;   // 2.2: the trim the sound was set (or measured) with

        PresetUndo::Entry undoEntry;
        undoEntry.slot = entry.slot;
        if (presets->patch (entry.slot, fields::subset (preset, { "formantCurve", "hiCutCurve", "harmonyGainDb", "harmonyTrimDb" }), &undoEntry.previous))
            undo.entries.push_back (std::move (undoEntry));
        else
            ok = false;
    }
    refreshPresetImage();
    return ok;
}

bool MainComponent::undoPresets (const PresetUndo& undo)
{
    bool ok = true;
    for (auto it = undo.entries.rbegin(); it != undo.entries.rend(); ++it)
        ok = presets->patch (it->slot, it->previous) && ok;   // a void value removes the key again
    refreshPresetImage();
    return ok;
}

void MainComponent::refreshPresetImage()
{
    const int slot = presetBar->currentSlot();
    vm::Settings stored = settings.engine;
    juce::var assignments;   // 2.2: a preset without camera assignments keeps the image taken when it was loaded
    if (slot > 0 && presets->load (slot, stored, &assignments))
    {
        presetImage = image (stored);
        if (assignments.isObject())
            presetCameraImage = image (withPresetCamera (cameraSettings, assignments));
    }
    presetBar->setModified (slot > 0 && presetChanged());
}

juce::StringArray MainComponent::calibrationSelfTest()
{
    juce::StringArray failures;
    const auto expect = [&failures] (bool ok, const juce::String& what)
    {
        if (! ok)
            failures.add ("calibration: " + what);
    };
    const auto same = [] (float a, float b) { return std::abs (a - b) < 1.0e-3f; };

    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getNonexistentChildFile ("ViolinMIDI-calibration-check", {}, false);
    if (! folder.createDirectory())
        return { "calibration: could not create the folder " + folder.getFullPathName() };

    // two presets with different voice counts; the first one is loaded
    vm::Settings two, four;
    two.triad = four.triad = true;
    two.voicing = 5;   // Terz-Duett
    two.voicingVoices = vm::scale::presetMask (5);
    four.voicing = 1;  // Vierklang / Septakkord
    four.voicingVoices = vm::scale::presetMask (1);
    two.harmonyGainDb = -12.0f;
    four.harmonyGainDb = -9.0f;
    {
        PresetStore store (folder.getChildFile ("Presets"));
        expect (store.save (1, "Zwei", two) && store.save (2, "Vier", four), "the presets could not be written");
    }

    // what the settings file holds: the plain keys, and the active profile's values
    struct Disk { vm::Settings engine, profile; float zone = 0.0f, profileZone = 0.0f; };
    const auto readDisk = [&folder]
    {
        juce::PropertiesFile::Options o;
        o.applicationName = kLegacyName;
        o.filenameSuffix = "settings";
        juce::PropertiesFile file (folder.getChildFile ("ViolinMIDI.settings"), o);
        SettingsStore fileStore (file);
        const auto s = fileStore.load();
        Disk d;
        d.engine = d.profile = s.engine;
        d.zone = d.profileZone = CameraSettings::fromJson (s.cameraJson).pad.deadZone;
        ProfileStore p;
        p.open (s.profilesJson, d.profile, d.profileZone, s.lastVersion, JUCE_APPLICATION_VERSION_STRING);
        return d;
    };
    const auto presetGain = [&folder] (int slot)
    {
        vm::Settings s;
        s.harmonyGainDb = 99.0f;
        PresetStore (folder.getChildFile ("Presets")).load (slot, s);
        return s.harmonyGainDb;
    };

    {
        Options options;
        options.openAudio = false;
        options.settingsFolder = folder;
        MainComponent view (options);
        CalibrationHost& host = view;
        expect (view.presetBar->loadSlot (1), "preset 1 does not load");

        const auto saved = vm::calib::DetectionValues::of (view.settings.engine, view.cameraSettings.pad.deadZone);
        auto after = saved;
        after.inputGainDb = saved.inputGainDb + 6.5f;
        after.gateDb = -52.0f;
        after.gateOffDb = -58.0f;
        after.jumpGuard = ! saved.jumpGuard;
        after.bridgeMs = 45.0f;
        after.deadZone = 0.09f;
        auto sound = vm::calib::SoundValues::of (view.settings.engine);
        const auto soundBefore = sound;
        sound.harmonyGainDb = -6.0f;
        sound.formant = vm::curve::make ({ { 60.0f, 0.3f }, { 80.0f, 0.6f } });
        // 2.2: the measured level per string; the analysis puts it into the profile values as well
        sound.level = vm::curve::make ({ { 55.0f, -2.0f }, { 62.0f, -0.5f }, { 69.0f, 0.5f }, { 76.0f, 4.0f } });
        after.levelCurve = sound.level;

        // the draft: live everywhere, never on disk
        host.showDraft (after, sound);
        view.store->flush();
        auto disk = readDisk();
        expect (same (view.settings.engine.inputGainDb, after.inputGainDb) && view.settings.engine.jumpGuard == after.jumpGuard,
                "the draft is not live in the engine");
        expect (same (view.cameraSettings.pad.deadZone, 0.09f), "the draft dead zone is not live");
        expect (same (disk.engine.inputGainDb, saved.inputGainDb) && same (disk.engine.gateDb, saved.gateDb)
                    && disk.engine.jumpGuard == saved.jumpGuard && same (disk.engine.harmonyGainDb, two.harmonyGainDb),
                "a draft reached the settings file");
        expect (same (disk.profile.inputGainDb, saved.inputGainDb) && same (disk.profileZone, saved.deadZone),
                "a draft reached the instrument profile");
        expect (disk.profile.harmonyLevelCurve == saved.levelCurve, "a draft level per string reached the Geigen-Preset");   // 2.2
        expect (same (disk.zone, saved.deadZone), "a draft dead zone reached the settings file");

        // Vorher: the saved values again
        host.endDraft();
        expect (same (view.settings.engine.inputGainDb, saved.inputGainDb) && same (view.cameraSettings.pad.deadZone, saved.deadZone)
                    && same (view.settings.engine.harmonyGainDb, two.harmonyGainDb),
                "endDraft does not bring the saved values back");

        // the MIDI guard while the wizard runs: the measured values are locked, the rest works
        host.setCalibrating (true);
        const auto& list = params::all();
        int gain = -1, triad = -1;
        for (size_t i = 0; i < list.size(); ++i)
        {
            if (list[i].id == "gain")  gain = (int) i;
            if (list[i].id == "triad") triad = (int) i;
        }
        const bool triadBefore = view.settings.engine.triad;
        view.remoteControl (gain, false, 127);
        view.remoteControl (triad, false, triadBefore ? 0 : 127);
        expect (same (view.settings.engine.inputGainDb, saved.inputGainDb), "a MIDI controller changed the gain while calibrating");
        expect (view.settings.engine.triad != triadBefore, "a MIDI controller of another value is locked while calibrating");
        view.remoteControl (triad, false, triadBefore ? 127 : 0);

        // "Speichern" in the order of the session (critique 2.7)
        host.showDraft (after, sound);
        host.commitDraft();
        PresetUndo undo;
        expect (host.applySoundToAllPresets (sound, 3, undo), "applySoundToAllPresets failed");
        expect (host.saveDetection (after), "saveDetection failed");   // 2.2: the session's order
        expect (host.saveSound (sound), "saveSound failed");
        host.setCalibrating (false);
        disk = readDisk();
        expect (same (disk.engine.inputGainDb, after.inputGainDb) && same (disk.engine.gateOffDb, after.gateOffDb)
                    && disk.engine.jumpGuard == after.jumpGuard && same (disk.engine.bridgeMs, after.bridgeMs),
                "the settings file does not hold the saved values");
        expect (same (disk.profile.inputGainDb, after.inputGainDb) && same (disk.profileZone, 0.09f),
                "the instrument profile does not hold the saved values");
        expect (same (disk.zone, 0.09f), "the settings file does not hold the saved dead zone");
        // 2.2: the level per string lives on in the engine, the settings file and the Geigen-Preset
        expect (view.settings.engine.harmonyLevelCurve == sound.level, "the engine lost the measured level per string");
        expect (disk.engine.harmonyLevelCurve == sound.level && disk.profile.harmonyLevelCurve == sound.level,
                "the Geigen-Preset does not hold the measured level per string");
        expect (same (presetGain (1), sound.harmonyGainDb), "the current preset does not hold the measured level");
        expect (same (presetGain (2), vm::calib::detail::levelForVoices (sound.harmonyGainDb, 3, vm::calib::detail::voicesAt69 (four))),
                "the other preset's level is not adapted to its voices");
        {
            vm::Settings stored;
            PresetStore (folder.getChildFile ("Presets")).load (2, stored);
            expect (stored.formantCurve == sound.formant && stored.voicing == four.voicing, "the other preset did not get only the sound");
        }
        expect (image (view.settings.engine) == view.presetImage, "the current preset is marked as changed after saving");

        // "Zuruecksetzen" after saving: the presets as they were
        expect (host.undoPresets (undo), "undoPresets failed");
        expect (same (presetGain (1), two.harmonyGainDb) && same (presetGain (2), four.harmonyGainDb), "undoPresets does not restore the presets");
        expect (host.saveDetection (saved) && host.saveSound (soundBefore), "saving the values from before failed");
        disk = readDisk();
        expect (disk.profile.harmonyLevelCurve == saved.levelCurve && same (disk.profile.inputGainDb, saved.inputGainDb),
                "Zuruecksetzen does not bring the Geigen-Preset's level per string back");   // 2.2
    }

    folder.deleteRecursively();
    return failures;
}

//==============================================================================
// Camera

vm::Settings MainComponent::hostSettings() const
{
    auto e = settings.engine;

    // 2.1: the chord keyboard is the keyboardist's rig (app-wide, not in presets)
    e.chordSplit = settings.chordSplit;
    e.chordWholeKeyboard = settings.chordWholeKeyboard;
    e.chordLatch = settings.chordLatch;

    // 2.1: the bow hand announces changes of bow while the camera runs
    e.bowAssist = cameraSettings.enabled && cameraSettings.bowOn;
    e.bowCueDipDb = cameraSettings.bowDipDb;

    // 2.2: Double-String switches the jump guard off without touching the Geigen-Preset's setting,
    // so switching it off brings the guard back as it was.
    if (e.doubleString)
        e.jumpGuard = false;

    // "Harmonie-Mix" from the camera: an axis of the pad fades the harmony
    // between half as loud (0 %) and the level that is set (100 %).
    if (cameraSettings.enabled && (cameraSettings.xTarget == CameraSettings::targetHarmonyMix
                                   || cameraSettings.yTarget == CameraSettings::targetHarmonyMix))
    {
        e.harmonyOffset = -0.5f + cameraMix * (e.harmonyOffset + 0.5f);
        e.harmonyGainDb -= 24.0f * (1.0f - cameraMix);
    }
    return e;
}

juce::String MainComponent::padTargetName (int target)
{
    if (target == CameraSettings::targetHarmonyMix)
        return "Harmonie-Mix";
    if (target >= 0 && target <= 127)
        return "CC " + juce::String (target);
    return "aus";
}

void MainComponent::applyCameraSettings (const CameraSettings& next)
{
    const bool wasOn = cameraSettings.enabled;
    const bool deviceChanged = next.deviceName != cameraSettings.deviceName;
    const bool targetsChanged = next.xTarget != cameraSettings.xTarget || next.yTarget != cameraSettings.yTarget;
    cameraSettings = next;
    settings.cameraJson = cameraSettings.toJson();
    saveSettings();

    if (targetsChanged)
    {
        for (auto& sent : padSent)
            sent = -1;   // a new target gets the value at the next movement
        host.clearControllers();   // 2.2: a value held back for the old target must not go out
    }

    if (cameraSettings.xTarget != CameraSettings::targetHarmonyMix && cameraSettings.yTarget != CameraSettings::targetHarmonyMix)
        cameraMix = 1.0f;

    // An axis on "Harmonie-Mix" starts where the mix is (full the first time), so the
    // harmony does not jump at the first movement and the window shows what is applied.
    if (cameraSettings.enabled && (! wasOn || targetsChanged))
    {
        const float x = cameraSettings.xTarget == CameraSettings::targetHarmonyMix ? cameraMix : pad.x();
        const float y = cameraSettings.yTarget == CameraSettings::targetHarmonyMix ? cameraMix : pad.y();
        pad.setValues (x, y);
        padSent[0] = cameraSettings.xTarget == CameraSettings::targetHarmonyMix ? pad.valueX() : padSent[0];
        padSent[1] = cameraSettings.yTarget == CameraSettings::targetHarmonyMix ? pad.valueY() : padSent[1];
    }

    if (cameraSettings.enabled && (! wasOn || deviceChanged))
    {
        // Switching on: where the violin rests now is the zero point (spec 6). The values stay where they were.
        pad.recalibrate();
        gestures.reset();
        lastGestureSec = -1.0;
        cameraHasPicture = false;
        bowChangesSeen = 0;                    // the bow tab counts from here
        bowStrokesAtStart = bowStrokesNow;
        camera.setTracking (trackingFor (cameraSettings));   // before the first frame
        cameraSettings.enabled = camera.start (cameraSettings.deviceName);   // false: see camera.error()

        // It did not start: the window's switch goes back to "Aus" next to the reason.
        if (! cameraSettings.enabled && cameraPanel != nullptr)
            cameraPanel->setPowerState (false);
    }
    else if (! cameraSettings.enabled && wasOn)
    {
        camera.stop();
        cameraHasPicture = false;
        padHud.setState (pad.x(), pad.y(), false);   // the mix is ignored while the camera is off and goes on from here
    }

    padHud.setAxisNames (padTargetName (cameraSettings.xTarget), padTargetName (cameraSettings.yTarget));
    placeOverlays();
    setStatusDot (cameraButton, cameraSettings.enabled);
    camera.setTracking (trackingFor (cameraSettings));   // marker and bow hand (2.1)
    host.setSettings (hostSettings());
    updateCameraStatus();

    if (presetBar->currentSlot() > 0)   // 2.2: the assignments belong to the Sound-Preset
        presetBar->setModified (presetChanged());
}

// 2.2: a Sound-Preset's camera assignments (spec item 1); a preset without them (2.1) leaves the live ones.
void MainComponent::applyPresetCamera (const juce::var& assignments)
{
    if (assignments.isObject())
    {
        const auto next = withPresetCamera (cameraSettings, assignments);
        if (image (next) != image (cameraSettings))
        {
            applyCameraSettings (next);
            if (cameraPanel != nullptr)
                cameraPanel->setAssignments (next);   // its next change must not write the old ones back
        }
    }
    presetCameraImage = image (cameraSettings);
}

bool MainComponent::presetChanged() const
{
    return image (settings.engine) != presetImage || image (cameraSettings) != presetCameraImage;
}

juce::StringArray MainComponent::presetCameraSelfTest()
{
    juce::StringArray failures;
    const auto expect = [&failures] (bool ok, const juce::String& what)
    {
        if (! ok)
            failures.add ("preset camera: " + what);
    };
    const auto same = [] (double a, double b) { return std::abs (a - b) < 1.0e-6; };

    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getNonexistentChildFile ("ViolinMIDI-preset-camera-check", {}, false);
    if (! folder.createDirectory())
        return { "preset camera: could not create the folder " + folder.getFullPathName() };

    // preset 1 holds camera assignments, preset 2 is written as 2.1 did (none)
    CameraSettings song;
    song.xTarget = 74;
    song.yTarget = CameraSettings::targetHarmonyMix;
    song.pad.responseX = cam::PadTracker::fine;
    song.pad.speed = 2.0f;
    song.nodAction = CameraSettings::actionFreezeHarmony;
    song.shakeAction = CameraSettings::actionPresetNext;
    song.nodOn = false;
    song.pad.flick = true;
    {
        PresetStore store (folder.getChildFile ("Presets"));
        expect (store.save (1, "Mit Kamera", vm::Settings(), false, song.assignmentsToVar())
                    && store.save (2, "Aus 2.1", vm::Settings()), "the presets could not be written");
    }

    {
        Options options;
        options.openAudio = false;
        options.settingsFolder = folder;
        MainComponent view (options);
        const auto& panel = view.ensureCameraPanel();
        const auto before = view.cameraSettings;
        const auto state = [&view] (const char* id) { return view.feedbackState (params::indexOf (id)).value_or (-1.0); };   // 1 on, 0 off

        expect (view.presetBar->loadSlot (1), "preset 1 does not load");
        const auto& c = view.cameraSettings;
        expect (image (c) == image (song), "the preset's camera assignments are not live");
        expect (c.deviceName == before.deviceName && same (c.pad.deadZone, before.pad.deadZone) && c.pad.anchor == before.pad.anchor
                    && same (c.gestures.sensitivity, before.gestures.sensitivity) && same (c.pad.flickSpeed, before.pad.flickSpeed)
                    && c.bowOn == before.bowOn,
                "the preset changed a value of the camera's set-up");
        expect (image (panel.settings()) == image (c), "the open camera panel still shows the old assignments");
        expect (! view.presetChanged(), "a preset just loaded counts as changed");
        expect (same (state ("gestureNod"), 0.0) && same (state ("gestureShake"), 1.0), "the MIDI status of the gesture switches does not follow the preset");

        // a changed gesture assignment marks the preset; "Speichern" writes the current ones
        auto next = view.cameraSettings;
        next.shakeAction = CameraSettings::actionDetection;
        view.applyCameraSettings (next);
        expect (view.presetChanged(), "a changed gesture assignment does not mark the preset as changed");
        expect (view.presets->save (1, "Mit Kamera", view.settings.engine, true, view.presetBar->currentCamera()),
                "the preset could not be saved");
        {
            vm::Settings stored;
            juce::var assignments;
            expect (view.presets->load (1, stored, &assignments) && image (withPresetCamera (CameraSettings(), assignments)) == image (next),
                    "the saved preset does not hold the current camera assignments");
        }

        // a 2.1 preset: the live assignments stay, and it is not marked as changed
        const auto live = image (view.cameraSettings);
        expect (view.presetBar->loadSlot (2) && image (view.cameraSettings) == live, "a preset without camera assignments changed them");
        expect (! view.presetChanged(), "a preset without camera assignments counts as changed");
        auto off = view.cameraSettings;
        off.nodOn = true;
        view.applyCameraSettings (off);
        expect (view.presetChanged(), "a gesture switched after a 2.1 preset does not mark it as changed");

        expect (view.presetBar->loadSlot (1) && view.cameraSettings.shakeAction == CameraSettings::actionDetection
                    && ! view.cameraSettings.nodOn && same (state ("gestureNod"), 0.0),
                "preset 1 does not bring its saved assignments back");
    }

    folder.deleteRecursively();
    return failures;
}

CameraTracker::Tracking MainComponent::trackingFor (const CameraSettings& c) const
{
    CameraTracker::Tracking t;
    t.marker = c.pad.useMarker && c.marker.valid;
    t.colour = c.marker;
    t.tolerance = c.markerTolerance;
    t.bow = c.bowOn;
    t.bowSettings = c.bow;
    t.bowSettings.violinRightHand = c.pad.rightHand;   // the bow is in the other hand
    t.preview = cameraPreviewOn;   // 2.2
    return t;
}

void MainComponent::cameraZero (bool centre)
{
    // the one place for the panel's two buttons, MIDI and the keys N / M
    auto next = cameraSettings;
    next.pad.anchor = centre ? cam::PadTracker::centre : cam::PadTracker::posture;
    applyCameraSettings (next);   // stored; a camera that is off takes it at the next switch-on
    pad.recalibrate();

    if (cameraPanel != nullptr)
    {
        float x = 0.0f, y = 0.0f;
        cameraPanel->setAnchor (next.pad.anchor, pad.handPoint (x, y));   // its copy, and the notice
    }
}

bool MainComponent::cameraShortcut (const juce::KeyPress& key)
{
    // plain N and M only: Cmd-N, Cmd-M belong to macOS, Ctrl + Cmd + F is fullscreen
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
        return false;

    const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
    if (c != 'n' && c != 'm')
        return false;
    cameraZero (c == 'm');
    return true;
}

void MainComponent::cameraFlick (cam::PadTracker::Flick flick)
{
    if (flick == cam::PadTracker::Flick::none)
        return;

    auto& e = settings.engine;
    if (! e.enabled || ! e.triad)
    {
        if (cameraPanel != nullptr)
            cameraPanel->showEvent (e.enabled ? U ("Chord Freeze: die Harmonie ist aus") : U ("Chord Freeze: die Erkennung ist aus"), true);
        return;
    }

    // up freezes, down releases (no toggle: a second flick up leaves it on)
    const bool on = flick == cam::PadTracker::Flick::up;
    if (on && ! e.freezeHarmony && e.freezeStepMode)
        ++e.freezeHarmonyStep;
    e.freezeHarmony = on;
    applySettingsToControls();
    freezeBadge.setOn (on, true);   // a flash, so the player sees the camera did it
    if (cameraPanel != nullptr)
        cameraPanel->showEvent (on ? U ("Schnecke schnell hoch: Chord Freeze an") : U ("Schnecke schnell runter: Chord Freeze aus"), false);
}

void MainComponent::cameraStateChanged()
{
    // macOS has answered the permission question. If the camera did not start
    // (access refused, camera busy), the switch goes back to "Aus" next to the reason.
    if (cameraSettings.enabled && ! camera.isRunning())
    {
        cameraSettings.enabled = false;
        cameraHasPicture = false;
        if (cameraPanel != nullptr)
            cameraPanel->setPowerState (false);
        padHud.setState (pad.x(), pad.y(), false);
        placeOverlays();
        setStatusDot (cameraButton, false);
        host.setSettings (hostSettings());
    }
    updateCameraStatus();
}

void MainComponent::updateCameraStatus()
{
    auto* panel = cameraPanel.get();
    if (panel == nullptr)
        return;

    const auto error = camera.error();
    if (options.demo)
        panel->setStatus (U ("Die Kamera l\xc3\xa4uft. Das Bild bleibt auf diesem Mac."), false);   // the made-up picture
    else if (error.isNotEmpty())
        panel->setStatus (error, ! error.startsWith ("Warte"));
    else if (! cameraSettings.enabled)
        panel->setStatus (U ("Die Kamera ist aus."), false);
    else
        panel->setStatus (U ("Die Kamera l\xc3\xa4uft. Das Bild bleibt auf diesem Mac."), false);

    panel->setWaiting (cameraSettings.enabled && ! cameraHasPicture);
}

void MainComponent::sendPadValue (int slot, int target, int value)
{
    if (slot < 0 || slot >= AudioHost::kControllerSlots || value == padSent[slot])
        return;
    padSent[slot] = value;

    if (target >= 0 && target <= 127)
    {
        host.sendController (slot, target, value);
    }
    else if (target == CameraSettings::targetHarmonyMix)
    {
        cameraMix = (float) value / 127.0f;
        host.setSettings (hostSettings());
    }
}

void MainComponent::cameraFrame (const juce::Image& preview, const cam::Pose& pose)
{
    if (! cameraSettings.enabled)
        return;

    if (preview.isValid() && ! cameraHasPicture)
    {
        cameraHasPicture = true;
        updateCameraStatus();
    }

    if (pad.update (pose, cameraSettings.pad))
    {
        sendPadValue (0, cameraSettings.xTarget, pad.valueX());
        sendPadValue (1, cameraSettings.yTarget, pad.valueY());
    }
    padHud.setState (pad.x(), pad.y(), pad.active());

    // 2.1: the calibration measures the natural movement of the scroll (the camera dead zone)
    if (calibration != nullptr)
    {
        float dx = 0.0f, dy = 0.0f;
        const bool valid = pad.lastOffset (dx, dy);
        calibration->cameraSample (juce::Time::getMillisecondCounterHiRes() / 1000.0, valid, dx, dy, pad.flickHeld());
    }

    cameraFlick (pad.takeFlick());   // 2.1: a quick jerk of the scroll (taken out of the pad values)
    bowChangesSeen = pose.bow.changes;

    // Head gestures at 2.0's rate (about 17 frames per second): at the camera's 30 a musical head
    // movement would be taken for a nod more often. The pad and the flick use every frame.
    auto gesture = cam::Gesture::None;
    if (lastGestureSec < 0.0 || pose.timeSec < lastGestureSec || pose.timeSec - lastGestureSec >= 1.0 / 17.0)
    {
        lastGestureSec = pose.timeSec;
        gesture = gestures.update (pose, cameraSettings.gestures);
    }
    // 2.2: nod and shake can each be switched off (camera window, MIDI)
    if (gesture == cam::Gesture::Nod && cameraSettings.nodOn)
    {
        host.vmpPort.gesture (3);
        cameraAction (cameraSettings.nodAction);
    }
    else if (gesture == cam::Gesture::Shake && cameraSettings.shakeOn)
    {
        host.vmpPort.gesture (4);
        cameraAction (cameraSettings.shakeAction);
    }

    if (cameraPanel != nullptr)
        cameraPanel->showFrame (preview, pose, pad, gesture);
}

void MainComponent::cameraAction (int action)
{
    auto& e = settings.engine;

    switch (action)
    {
        case CameraSettings::actionHarmony:        e.triad = ! e.triad; break;
        case CameraSettings::actionFreezeSolo:     e.freezeSolo = ! e.freezeSolo; break;
        case CameraSettings::actionFreezeHarmony:  chordFreezeTap(); return;   // 2.3: a nod is a short press
        case CameraSettings::actionDetection:      e.enabled = ! e.enabled; break;
        case CameraSettings::actionPresetNext:     if (! calibrating) presetBar->step (1); return;
        case CameraSettings::actionPresetPrevious: if (! calibrating) presetBar->step (-1); return;
        default: return;
    }
    applySettingsToControls();
}

void MainComponent::showCamera()
{
    // In fullscreen the camera control sits at the right of the window: "Kamera" shows and hides
    // it there (hiding does not switch the camera off).
    if (plan.fullscreen)
    {
        showDock (! dockWanted);
        return;
    }

    if (cameraDialog != nullptr)
    {
        cameraDialog->toFront (true);
        return;
    }

    // The panel is ours; the window only shows it, so the same panel can move (fullscreen, 2.1).
    auto& panel = ensureCameraPanel();
    juce::Component::SafePointer<MainComponent> safeThis (this);

    juce::DialogWindow::LaunchOptions launch;
    launch.content.setNonOwned (&panel);
    launch.dialogTitle = "Kamera";
    launch.dialogBackgroundColour = colour::window;
    launch.componentToCentreAround = this;
    launch.escapeKeyTriggersCloseButton = true;
    launch.useNativeTitleBar = true;
    launch.resizable = false;
    cameraDialog = launch.launchAsync();
    if (hasCameraWindowPos && cameraDialog != nullptr)
        cameraDialog->setTopLeftPosition (cameraWindowPos);   // where it was before fullscreen
    if (cameraDialog != nullptr)
        cameraDialog->addKeyListener (&cameraKeys);

    // Closing the window ends the panel, as before - unless it is just moving.
    const juce::Component::SafePointer<juce::DialogWindow> closing (cameraDialog.getComponent());
    juce::ModalComponentManager::getInstance()->attachCallback (cameraDialog.getComponent(), juce::ModalCallbackFunction::create ([safeThis, closing] (int)
    {
        if (safeThis != nullptr && ! safeThis->movingPanel && closing != nullptr && safeThis->cameraDialog.getComponent() == closing.getComponent()
            && ! safeThis->plan.fullscreen)
            safeThis->cameraPanel = nullptr;
    }));
    updateCameraStatus();
}

CameraPanel& MainComponent::ensureCameraPanel()
{
    if (cameraPanel != nullptr)
        return *cameraPanel;

    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto shown = cameraSettings;
    if (options.cameraTab >= 0)   // --camera-tab: for looking at the layout
        shown.tab = juce::jlimit (0, 3, std::exchange (options.cameraTab, -1));
    cameraPanel = std::make_unique<CameraPanel> (shown, CameraTracker::availableCameras());
    cameraPanel->onChange = [safeThis] (const CameraSettings& next)
    {
        if (safeThis != nullptr)
            safeThis->applyCameraSettings (next);
    };
    // The panel's two zero-point buttons have set the anchor already (through onChange).
    cameraPanel->onRecalibrate = [safeThis]
    {
        if (safeThis != nullptr)
            safeThis->pad.recalibrate();
    };
    cameraPanel->onCentre = [safeThis]
    {
        if (safeThis != nullptr)
            safeThis->pad.recalibrate();
    };
    cameraPanel->onCloseDock = [safeThis]
    {
        if (safeThis != nullptr)
            safeThis->showDock (false);
    };
    auto* panel = cameraPanel.get();
    updateCameraStatus();

    // Layout check without a camera: a made-up picture of a player, the hand moved up and to the right.
    if (options.demo)
    {
        juce::Image picture (juce::Image::RGB, 320, 240, true);
        {
            juce::Graphics g (picture);
            g.fillAll (juce::Colour (0xff2a2a2a));
        }

        const auto at = [] (float x, float y) { cam::Point point; point.x = x; point.y = y; point.confidence = 0.9f; return point; };
        cam::Pose pose;
        pose.valid = true;
        pose.nose = at (0.50f, 0.30f);
        pose.leftEye = at (0.53f, 0.27f);
        pose.rightEye = at (0.47f, 0.27f);
        pose.leftEar = at (0.57f, 0.29f);
        pose.rightEar = at (0.43f, 0.29f);
        pose.neck = at (0.50f, 0.42f);
        pose.leftShoulder = at (0.64f, 0.46f);
        pose.rightShoulder = at (0.36f, 0.46f);
        pose.leftElbow = at (0.76f, 0.56f);
        pose.leftWrist = at (0.82f, 0.38f);
        pose.rightElbow = at (0.30f, 0.66f);
        pose.rightWrist = at (0.46f, 0.62f);

        // 2.1: the bow hand on a down-bow, a change just announced (drawn with "Bogenhand" on)
        pose.bow.tracked = true;
        pose.bow.direction = 1;
        pose.bow.x = 0.46f;
        pose.bow.y = 0.62f;
        pose.bow.axisX = -0.89f;
        pose.bow.axisY = 0.45f;
        pose.bow.armed = true;
        pose.bow.changes = 3;
        pose.marker = at (0.84f, 0.33f);   // a sticker on the scroll (drawn with "Farb-Marker" on)

        cam::PadTracker demoPad;
        demoPad.update (pose, cameraSettings.pad);        // zero point
        for (int i = 1; i <= 8; ++i)
        {
            pose.timeSec = i / 15.0;
            pose.leftWrist = at (0.82f + 0.012f * (float) i, 0.38f - 0.012f * (float) i);
            pose.marker = at (0.84f + 0.012f * (float) i, 0.33f - 0.012f * (float) i);
            demoPad.update (pose, cameraSettings.pad);
        }
        panel->showFrame (picture, pose, demoPad, cam::Gesture::Nod);
        padHud.setAxisNames (padTargetName (cameraSettings.xTarget), padTargetName (cameraSettings.yTarget));
        padHud.setState (demoPad.x(), demoPad.y(), true);
    }
    return *panel;
}

void MainComponent::dockCameraPanel()
{
    auto& panel = ensureCameraPanel();
    if (auto* dialog = cameraDialog.getComponent())
    {
        cameraWindowPos = dialog->getPosition();
        hasCameraWindowPos = true;
        const juce::ScopedValueSetter<bool> moving (movingPanel, true);
        cameraDialog = nullptr;   // its closing callback must not end the panel
        dialog->setContentNonOwned (nullptr, false);
        dialog->exitModalState (0);   // the window deletes itself
        dialog->setVisible (false);
    }
    panel.setDocked (true);
    addAndMakeVisible (panel);
    dockWanted = true;
}

void MainComponent::undockCameraPanel (bool toWindow)
{
    if (cameraPanel != nullptr)
    {
        removeChildComponent (cameraPanel.get());
        cameraPanel->setTransform ({});
        cameraPanel->setDocked (false);
    }

    if (toWindow)
    {
        // in its window again, where it was (its state kept)
        juce::Component::SafePointer<MainComponent> safeThis (this);
        juce::MessageManager::callAsync ([safeThis]
        {
            if (safeThis != nullptr && ! safeThis->plan.fullscreen)
                safeThis->showCamera();
        });
    }
    else
    {
        cameraPanel = nullptr;
    }
}

void MainComponent::showDock (bool show)
{
    if (! plan.fullscreen || show == dockWanted)
        return;

    if (show)
    {
        dockCameraPanel();
    }
    else
    {
        dockWanted = false;
        if (cameraPanel != nullptr)
        {
            removeChildComponent (cameraPanel.get());
            cameraPanel = nullptr;
        }
    }
    replan();
}

void MainComponent::replan()
{
    if (auto* root = getParentComponent())
        root->resized();   // WindowRoot: the plan with or without the dock
    else
        resized();
}

void MainComponent::refreshUpdateButton()
{
    const auto version = updates.availableUpdate();
    const bool downloading = updates.isDownloading();
    const bool show = downloading || version.isNotEmpty();
    updateButton.setEnabled (downloading || ! updates.isBusy());
    if (downloading)
    {
        updateButton.setButtonText ("Abbrechen");
        updateButton.setTooltip (U ("Bricht den aktuellen Vorgang ab und stellt den zuletzt gespeicherten Zustand der aktuellen "
                                    "Programmversion wieder her \xe2\x80\x93 ohne R\xc3\xbc" "ckfall auf \xc3\xa4ltere Versionen."));
    }
    else if (show)
    {
        updateButton.setButtonText ("Update auf " + version);
        updateButton.setTooltip (U ("L\xc3\xa4" "dt die neue Version und startet die App damit neu. Die bisherige Version bleibt unter "
                                    "\xe2\x80\x9e" "Einstellungen\xe2\x80\x9c w\xc3\xa4hlbar."));
    }

    if (updateButton.isVisible() != show)
    {
        updateButton.setVisible (show);
        resized();
        repaint (0, getHeight() - kStatusHeight, getWidth(), kStatusHeight);
    }
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &deviceManager)
    {
        protectMonitor();
        // A change of the buffer size while the settings are open is the user's choice.
        const int bufferSize = deviceManager.getAudioDeviceSetup().bufferSize;
        if (settingsDialog != nullptr && lastBufferSize > 0 && bufferSize != lastBufferSize && ! settings.bufferChosen)
        {
            settings.bufferChosen = true;
            saveSettings();
        }
        lastBufferSize = bufferSize;

        // the input the user chose in the settings window is the one to come back to (2.1);
        // a fallback of JUCE's is not
        if (settingsDialog != nullptr && deviceManager.getCurrentAudioDevice() != nullptr)
            wantedInput = deviceManager.getAudioDeviceSetup().inputDeviceName;

        if (! calibrationOpenedOutput)   // 2.2: the examples' output is not kept for the next start
            if (auto state = deviceManager.createStateXml())
                store->saveAudioState (*state);

        refreshAudioPanelOutput();
        reconcileLater();   // devices come and go: the chosen ones again where they are back
    }
    else if (source == &chordInput)
    {
        // the device list or the connection changed (the status line follows in the timer)
        if (chordPanel != nullptr)
            chordPanel->setValues (chordPanelValues());
    }
    else if (source == &remote)
    {
        settings.midiInputName = remote.inputName();
        settings.midiMapJson = remote.toJson();
        settings.midiProgramChannel = remote.programChannel();
        settings.midiFeedbackOutput = remote.feedbackOutputName();   // 2.2
        settings.midiFeedbackProgram = remote.feedbackProgram();
        saveSettings();
    }
    else
    {
        refreshUpdateButton();
    }
}

//==============================================================================
AudioHost::Meters MainComponent::demoMeters()
{
    // A short phrase with vibrato and one slide, to show the displays at work.
    struct Step { int note; double seconds; bool slide; };
    static const Step steps[] = { { 67, 0.8, false }, { 69, 0.45, false }, { 71, 0.45, false }, { 72, 1.0, false },
                                  { 74, 0.5, false }, { 79, 1.2, true },   { 76, 0.5, false }, { 74, 0.5, false },
                                  { 72, 0.9, false }, { -1, 0.7, false } };

    demoTime += 1.0 / kTimerHz;
    double total = 0.0;
    for (const auto& s : steps)
        total += s.seconds;

    double t = std::fmod (demoTime, total);
    int index = 0;
    while (index < (int) std::size (steps) - 1 && t >= steps[index].seconds)
        t -= steps[index++].seconds;

    AudioHost::Meters m;
    m.running = m.hasInput = true;
    m.sampleRate = 48000.0;
    m.blockSize = 128;
    const auto& step = steps[index];
    // 2.2: the settings as the engine plays them (Double-String: octaves from the fixed key) and the voices
    // it sends (Grundton in Harmonien, Double-String: OutputStage::harmonyMask)
    const vm::Settings e = settings.engine.doubleString ? vm::DoubleString::restrict (settings.engine) : settings.engine;
    const uint64_t harmonyMask = vm::OutputStage::harmonyMask (e);

    // no chord keyboard in the demo: the start key, as the engine reports it before the first chord
    const auto key = vm::chord::startKey (e.keyRoot, e.scaleMode);
    m.chordScaleRoot = key.scaleRoot;
    m.chordScaleType = (int) key.scaleType;
    m.keyTonic = key.keyTonic;
    if (e.harmonySource == vm::HarmonySource::AutoScale)   // 2.4: the demo plays in the start key
    {
        m.autoRoot = vm::scale::pitchClass (e.keyRoot);
        m.autoMode = vm::scale::clampMode (e.scaleMode);
        m.autoConfidence = 0.82f;
        m.autoLocked = e.autoScaleLock;
    }
    if (step.note < 0 || ! e.enabled)
    {
        m.levelDb = m.levelMinDb = m.levelMaxDb = -80.0f;
        // 2.3: the rest's first moment still rings above In without a pitch: the timeline's red band
        if (e.enabled && t < 0.3 && (e.midiMain || e.rendersAudio() || (e.midiHarmony && e.triad)))
        {
            m.levelDb = m.levelMaxDb = juce::jmax (e.gateDb + 8.0f, -40.0f);
            m.levelMinDb = m.levelDb - 2.0f;
            m.silentWhy = vm::Silent::noPitch;
        }
        return m;
    }

    double pitch = step.note + 0.2 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t) * juce::jmin (1.0, t / 0.3);
    if (step.slide && index > 0 && t < 0.22)
        pitch = steps[index - 1].note + (step.note - steps[index - 1].note) * (t / 0.22);

    {
        // 2.4: the intonation display: each note a little off in its own way (in tune, sharp, flat)
        static const float offsets[] = { 2.0f, -3.0f, 9.0f, 1.0f, -12.0f, 3.0f, 4.0f, -2.0f, 1.0f, 0.0f };
        const bool sliding = step.slide && index > 0 && t < 0.22;
        pitch += sliding ? 0.0 : offsets[index] * 0.01;
        const auto tuneKey = vm::Intonation::keyOf (e.keyRoot, e.scaleMode);
        vm::Intonation::Reading tune;
        tune.note = sliding ? (int) std::lround (pitch) : step.note;
        tune.active = true;
        tune.settled = ! sliding && t > 0.17;
        tune.temperedCents = sliding ? (float) (pitch - (double) tune.note) * 100.0f : offsets[index];
        tune.inScale = ((tuneKey.mask >> (tune.note % 12)) & 1u) != 0;
        tune.keyRoot = tuneKey.root;
        tune.justOffset = vm::Intonation::justOffsetCents (tune.note, tuneKey);
        tune.vibrato = 20.0f * (float) juce::jmin (1.0, t / 0.3);
        m.tune = vm::Intonation::pack (tune);
    }
    m.pitch = m.outputPitch = (float) pitch;
    m.note = step.note;
    m.voiced = m.active = true;
    m.clarity = 0.97f;
    m.levelDb = (float) (-24.0 + 4.0 * std::sin (demoTime * 1.3));
    m.levelMinDb = m.levelDb - 1.5f;   // the band of the levels between two frames
    m.levelMaxDb = m.levelDb + 1.0f;
    m.midiMessages = ++demoMessages;

    // 2.2: what the timeline shows besides: the audio harmonizer's voices, a second string, an
    // outlier the jump guard keeps back and the glissando lock on the slide (after the harmony)
    const auto extras = [&]
    {
        if (e.doubleString && (index == 3 || index == 8))
        {
            m.note2 = step.note - 7;   // a fifth on the next string (an octave has no partials of its own)
            m.pitch2 = (float) (pitch - 7.0);
        }
        if (e.jumpGuard && ! e.doubleString && index == 6 && t < 0.15)
        {
            m.pitch = (float) (step.note + 12) + 0.1f;
            m.note = steps[5].note;
            m.outputPitch = (float) m.note;
            m.jumpBlocked = true;
        }
        if (e.glissLock && step.slide && t < 0.22)
            m.glissHeld = true;
        if (e.audioHarmony && e.triad && e.doubleString)   // 2.2: octaves of both notes (Engine::doubleHop)
        {
            for (const double played : { pitch, m.note2 >= 0 ? (double) m.pitch2 : -1.0 })
                for (const int shift : { -24, -12, 0, 12, 24 })
                    if (played > 0.0 && (harmonyMask & vm::scale::maskBit (shift)) != 0 && (shift != 0 || e.dryKill)
                        && m.audioVoiceCount < vm::scale::kMaxVoices)
                        m.audioVoice[m.audioVoiceCount++] = (float) (played + shift);
        }
        else if (e.audioHarmony && e.triad)   // 2.2: the root (Grundton in Harmonien) is the violin itself
            for (int i = 0; i < m.triadCount && m.audioVoiceCount < vm::scale::kMaxVoices; ++i)
                m.audioVoice[m.audioVoiceCount++] = m.triad[i] == m.note ? (float) pitch
                                                                          : (float) m.triad[i] + (float) (pitch - std::round (pitch)) * 0.3f;

        // 2.3: the timeline's layers, as Engine::fillOutputMeter reports them
        m.midiOut = (e.midiMain && m.active) || (e.midiHarmony && m.triadCount > 0);
        m.audioOut = m.audioVoiceCount > 0;
    };

    const bool sharedChannel = ! e.mpe && e.triadChannel == e.midiChannel;
    if (e.harmonySource == vm::HarmonySource::ExternalChords)
    {
        // Externe Chords: a keyboard plays C - Am - F - G7 under the phrase
        static const uint16_t pitchClasses[] = { 0x091, 0x091, 0x091, 0x211, 0x211, 0x221, 0x221, 0x8A4, 0x8A4, 0x8A4 };   // C E G | A C E | F A C | G B D F
        static const int basses[] = { 0, 0, 0, 9, 9, 5, 5, 7, 7, 7 };
        const auto chord = vm::chord::recognise (pitchClasses[index], basses[index], 0x0AB5, {});
        auto context = vm::chord::scaleFor (chord, 0);
        context.active = context.hasChord = chord.valid();
        m.chordRoot = chord.root;
        m.chordQuality = (int) chord.quality;
        m.chordBass = chord.bass;
        m.chordScaleRoot = context.scaleRoot;
        m.chordScaleType = (int) context.scaleType;
        m.keyTonic = context.keyTonic;
        m.chordActive = true;

        if (e.triad)
        {
            const bool chordTone = ((context.chordMask >> (step.note % 12)) & 1) != 0;
            const auto voices = vm::chord::voices (step.note, context, harmonyMask, e.chordMode, chordTone, sharedChannel);
            m.triadCount = voices.count;
            for (int i = 0; i < voices.count; ++i)
                m.triad[i] = voices.notes[i];
        }
        extras();   // 2.2
        return m;
    }

    if (e.triad)
    {
        vm::scale::Voices chord;
        if (vm::smartActive (e))
        {
            vm::smart::History history;
            for (int i = 0; i <= index; ++i)
                chord = vm::smart::voices (steps[i].note, e, m.levelDb >= e.smartThresholdDb, history, (unsigned) i, &history);
            if (sharedChannel || ! e.rootInHarmony)
                chord.count = (int) (std::remove (chord.notes, chord.notes + chord.count, step.note) - chord.notes);
        }
        else
            chord = vm::scale::voices (step.note, e.keyRoot, e.scaleMode, harmonyMask, e.harmonyMode == vm::HarmonyMode::Diatonic,
                                       sharedChannel);
        m.triadCount = chord.count;
        for (int i = 0; i < chord.count; ++i)
            m.triad[i] = chord.notes[i];
    }
    extras();   // 2.2
    return m;
}

void MainComponent::timerCallback()
{
    // fullscreen entered or left from elsewhere (the green button, Mission Control)
    if (auto* root = dynamic_cast<WindowRoot*> (getParentComponent()); root != nullptr && root->isFullScreenNow() != plan.fullscreen)
        root->resized();

    // Exactly one snapshot per tick: taking it resets the peak and the level band, so every part
    // that needs the meters gets them from here (critique 2.6).
    const AudioHost::Meters m = options.demo ? demoMeters() : host.takeMeters();
    const float gainForDisplay = juce::Decibels::decibelsToGain (settings.engine.inputGainDb);
    studio->meters (gainForDisplay * m.inputPeak, gainForDisplay * m.inputRms, m.active, m.levelDb);
    const auto& e = settings.engine;
    if (calibration != nullptr)
        calibration->liveMeters (m);   // the wizard's level and the take's counter

    // digital silence for a while usually means a missing permission or the wrong input
    silentTicks = (m.running && m.inputPeak <= 0.0f && ! options.demo) ? silentTicks + 1 : 0;
    clipTicks = m.inputPeak >= 0.98f ? kTimerHz : juce::jmax (0, clipTicks - 1);

    LiveFrame f;
    f.enabled = e.enabled;
    f.pitch = m.pitch;
    f.outputPitch = m.active ? m.outputPitch : m.pitch;
    f.levelDb = m.running ? m.levelDb : -120.0f;
    f.levelMinDb = m.running ? m.levelMinDb : -120.0f;   // the band: dips and peaks between two frames (2.1)
    f.levelMaxDb = m.running ? m.levelMaxDb : -120.0f;
    f.note = m.note;
    f.active = m.active && e.enabled;
    f.held = m.held;
    f.heard = e.enabled && m.voiced && m.levelDb >= e.gateOffDb;
    f.frozenNote = e.enabled && e.freezeSolo ? m.frozenNote : -1;
    f.harmonyFrozen = e.enabled && e.freezeHarmony && m.triadCount > 0;
    f.triadCount = (f.active || f.harmonyFrozen) && e.midiHarmony ? m.triadCount : 0;   // 2.2: nothing on the channel with MIDI-Harmonien aus
    for (int i = 0; i < vm::scale::kMaxVoices; ++i)
        f.triad[i] = m.triad[i];

    // 2.2: the timeline's fields and the chord the sounding notes form
    f.note2 = f.active ? m.note2 : -1;
    f.pitch2 = m.pitch2;
    f.audioVoiceCount = e.enabled && e.audioHarmony ? juce::jlimit (0, vm::scale::kMaxVoices, m.audioVoiceCount) : 0;
    for (int i = 0; i < f.audioVoiceCount; ++i)
        f.audioVoice[i] = m.audioVoice[i];
    f.jumpBlocked = e.enabled && m.jumpBlocked;
    f.glissHeld = e.enabled && m.glissHeld;
    f.midiOut = m.midiOut;   // 2.3
    f.audioOut = m.audioOut;
    f.silentWhy = m.silentWhy;
    f.mainOut = f.active && e.midiMain && m.midiOut;   // 2.3: the main note goes out as MIDI (orange bar)
    f.toneOpen = e.enabled && e.audioHarmony ? m.toneOpen : -1;   // 2.4: the piezo EQ's string / position
    f.tonePosition = f.toneOpen >= 0 ? m.tonePosition : 0;
    f.toneIndex = m.toneIndex;
    f.toneSpectral = m.toneSpectral;
    f.keyTonic = m.keyTonic;
    f.tune = e.enabled && m.running ? m.tune : 0;   // 2.4
    f.tuneShown = settings.intonationShow;
    f.autoRoot = m.autoRoot;   // 2.4: Auto-Scale
    f.autoMode = m.autoMode;
    f.autoConfidence = m.autoConfidence;
    f.autoLocked = m.autoLocked;

    showChord (m, f);
    // 2.2: minimised or hidden, the main window draws nothing; the meters were still taken above,
    // so peaks, clip and silence counters stay right. Other windows (camera, harmonizer) go on.
    const bool mainShown = isShowing();
    ++uiTicks;
    if (mainShown)
    {
        if (displaySkipped)
            display.markGap();   // 2.3: minimised meanwhile; the 10-minute history shows the jump in time
        displaySkipped = false;
        display.push (f, e.a4Hz, e.gateDb, e.gateOffDb);
        tuneMeter.show (f.tune, e.a4Hz, e.enabled);   // 2.4
        updatePerformance (m, f);   // 2.2
    }
    else
    {
        displaySkipped = true;
    }

    // 2.1: Chord Freeze, whatever switched it, and the bow tab's counters
    // Only the audio thread knows whether this Step found a live chord.
    // Wait for that exact command, ignoring older snapshots.
    if (e.freezeStepMode && e.freezeHarmony && m.running
        && m.harmonyStepState == ((uint64_t) e.freezeHarmonyStep << 1))
    {
        settings.engine.freezeHarmony = false;
        applySettingsToControls();
        performance.refreshSwitches();
    }
    const bool frozen = e.enabled && e.triad && e.freezeHarmony;
    freezeBadge.setOn (frozen, false);
    bowStrokesNow = m.bowStrokes;
    if (cameraPanel != nullptr)
    {
        cameraPanel->setFreeze (frozen);
        cameraPanel->setBowStats (bowChangesSeen, bowStrokesNow - bowStrokesAtStart);
    }
    if (mainShown)   // 2.2
        levelMeter.update (f.levelDb, e.gateDb, e.gateOffDb, clipTicks > 0);

    // 2.2: the camera's preview picture is only made while it can be seen
    const bool previewWanted = cameraPanel != nullptr && cameraPanel->isShowing();
    if (previewWanted != cameraPreviewOn)
    {
        cameraPreviewOn = previewWanted;
        camera.setTracking (trackingFor (cameraSettings));
    }

    // The harmonizer's curves show where the played pitch is on them.
    // 2.2: at half the rate (15 per second), and only while that window can be seen
    if (audioDialog != nullptr && audioDialog->isShowing())
        if (auto* panel = audioPanelIn (audioDialog->getContentComponent()))
        {
            // the pitch the curves are keyed on: what is heard, or while a note rings on
            // without a detected pitch (bow change, bridged gap) the note that sounds
            if ((uiTicks & 1u) == 0)
                panel->setPlayhead (f.heard ? f.pitch : (f.active ? f.outputPitch : -1.0f));
            panel->setArtifactReduction (m.artifactReduction);
            panel->setClip (m.harmonyClip);   // 2.2: the trim's clip lamp, every tick (takeMeters() clears the flag)
            panel->setStringEstimate (f.toneOpen, f.tonePosition, f.toneSpectral);   // 2.4: string / position of the piezo EQ
        }

    // the level as a number; a change of a whole dB is enough to read it
    if (mainShown && std::abs (f.levelDb - lastLevelDb) >= 1.0f)   // 2.2: mainShown
    {
        lastLevelDb = f.levelDb;
        const int db = juce::roundToInt (f.levelDb);
        meterValue.setText (f.levelDb > -90.0f ? (db < 0 ? U ("\xe2\x88\x92") : juce::String()) + juce::String (std::abs (db)) + " dB"
                                               : U ("\xe2\x80\x93"),
                            juce::dontSendNotification);
    }

    if (mainShown)   // 2.2: the status line is drawn again once the window is back
        updateStatus (m);
}

void MainComponent::updateStatus (const AudioHost::Meters& m)
{
    juce::String text;
    bool problem = true;

    auto error = host.lastError();
    if (error.isEmpty())
        error = outputError;
    const auto update = updates.statusText();
    const auto& e = settings.engine;

    // 2.1: the harmonizer plays, but nowhere
    juce::String outputProblem;
    if (options.openAudio && audioReady && e.rendersAudio())
    {
        auto* type = deviceManager.getCurrentDeviceTypeObject();
        auto* device = deviceManager.getCurrentAudioDevice();
        const auto& chosen = settings.harmonizerOutputDevice;
        if (chosen.isNotEmpty() && type != nullptr && ! type->getDeviceNames (false).contains (chosen))
            outputProblem = U ("Harmonizer-Ausgang ") + quoted (chosen) + U (" nicht verbunden \xe2\x80\x93 die Harmoniestimmen sind stumm.");
        else if (device == nullptr || device->getActiveOutputChannels().countNumberOfSetBits() == 0)
            outputProblem = U ("Kein Audio-Ausgang f\xc3\xbcr den Harmonizer. Im Fenster \xe2\x80\x9e" "Audio-Harmonizer\xe2\x80\x9c einen Ausgang w\xc3\xa4hlen.");
    }

    if (options.openAudio && ! audioReady)
        text = U ("Audio und MIDI werden gestartet \xe2\x80\xa6");
    else if (error.isNotEmpty())
        text = U ("Audio-Fehler: ") + error;
    else if (options.openAudio && ! options.demo && ! m.running)
        text = U ("Kein Audio-Eingang. Unter \xe2\x80\x9e" "Einstellungen\xe2\x80\x9c das Interface w\xc3\xa4hlen.");
    else if (m.running && ! m.hasInput)
        text = U ("Das Ger\xc3\xa4t liefert keinen Eingang. Unter \xe2\x80\x9e" "Einstellungen\xe2\x80\x9c einen Eingang w\xc3\xa4hlen.");
    else if (silentTicks > kTimerHz * 3)
        text = U ("Kein Signal. Stimmt der Eingang, und ist der Mikrofon-Zugriff in den Systemeinstellungen erlaubt?");
    else if (clipTicks > 0)
        text = U ("Eingang \xc3\xbc" "bersteuert. Pegel am Interface oder die Verst\xc3\xa4rkung senken.");
    else if (outputProblem.isNotEmpty())
        text = outputProblem;
    else if (options.openAudio && ! midiPortOk)
        text = U ("Der MIDI-Ausgang lie\xc3\x9f sich nicht anlegen.");
    else if (options.openAudio && e.harmonySource == vm::HarmonySource::ExternalChords && settings.chordInputName.isEmpty())
        text = U ("Externe Chords: Kein MIDI-Eingang gew\xc3\xa4hlt \xe2\x80\x93 die Harmonie folgt der Start-Tonart.");
    else if (options.openAudio && e.harmonySource == vm::HarmonySource::ExternalChords && ! chordInput.isInputOpen())
        text = U ("Externe Chords: MIDI-Eingang ") + quoted (settings.chordInputName)
             + U (" nicht verbunden \xe2\x80\x93 Harmonie folgt der Start-Tonart.");
    else
        problem = false;

    if (options.openAudio && ! audioReady)
        problem = false;

    // a notice (2.1) for its time, after the problems and before the update text
    if (noticeText.isNotEmpty() && noticeUntil != 0 && (juce::int32) (juce::Time::getMillisecondCounter() - noticeUntil) >= 0)
        noticeText = {};

    // The order (critique 2.15): the audio input, the harmonizer output, the MIDI output, the chord
    // input (the problems above); then the running calibration, a notice, the update text.
    if (! problem && audioReady == options.openAudio)
    {
        if (calibrating)
        {
            text = U ("Einmessen l\xc3\xa4uft \xe2\x80\x93 Presets sind gesperrt.");
        }
        else if (noticeText.isNotEmpty() && splashDone)
        {
            text = noticeText;
        }
        else if (update.isNotEmpty())
        {
            text = update;
        }
        else if (! e.enabled)
        {
            text = U ("Die Tonh\xc3\xb6henerkennung ist aus, es wird nichts gesendet. Die Leertaste schaltet sie wieder ein.");
        }
        else
        {
            // the audio configuration as it is right now: rate | buffer (its length)
            juce::String audio;
            if (m.running && m.sampleRate > 0.0)
            {
                const double kHz = m.sampleRate / 1000.0;
                const bool whole = std::abs (kHz - std::round (kHz)) < 0.005;
                audio = (whole ? juce::String (juce::roundToInt (kHz)) : decimalComma (kHz, 1)) + " kHz | "
                      + juce::String (m.blockSize) + " Samples (~" + decimalComma (1000.0 * m.blockSize / m.sampleRate, 1) + " ms)";
            }

            juce::String input = options.demo ? juce::String ("Demo") : lang::tr ("Ohne Audio");
            if (auto* device = deviceManager.getCurrentAudioDevice(); device != nullptr && m.running && ! options.demo)
                input = device->getName();
            if (audio.isNotEmpty())
                input << U ("  \xc2\xb7  ") << audio;

            text = input + U ("   \xe2\x86\x92   MIDI-Ausgang \xe2\x80\x9e") + settings.midiPortName + U ("\xe2\x80\x9c, ")
                 + (e.mpe ? U ("MPE auf Kanal 2\xe2\x80\x93" "16") : (lang::english() ? "Channel " : "Kanal ") + juce::String (e.midiChannel));
            if (e.triad && e.midiHarmony && e.lowerZone())
                text << (lang::english() ? ", MPE harmony" : ", Harmonie MPE");
            else if (e.triad && e.midiHarmony)
                text << (lang::english() ? ", harmony on channel " : ", Harmonie auf Kanal ") << e.triadChannel;
        }
    }

    if (text != statusText || problem != statusIsProblem)
    {
        statusText = text;
        statusIsProblem = problem;
        repaint (0, getHeight() - kStatusHeight, getWidth(), kStatusHeight);
    }
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (colour::window);
    paintHeader (g);

    // the hairline under the display (beside a docked camera panel it ends at the panel), and the
    // dock's own at its left
    g.setColour (colour::hairline);
    g.fillRect (0, displayBottom, dockArea.isEmpty() ? getWidth() : dockArea.getX() - layout::kDockRule, 1);
    if (! dockArea.isEmpty())
        g.fillRect (dockArea.getX() - layout::kDockRule, kHeaderHeight, layout::kDockRule, getHeight() - kHeaderHeight - kStatusHeight);

    paintStatus (g);
}

void MainComponent::paintHeader (juce::Graphics& g)
{
    // the emblem and the word mark "VioLogic" ("Vio" in crimson, "Logic" in silver, as the logo writes it)
    const auto header = juce::Rectangle<int> (kMargin, 0, kBrandWidth, kHeaderHeight);
    brand::drawEmblem (g, header.withWidth (kEmblemSize).withSizeKeepingCentre (kEmblemSize, kEmblemSize).toFloat());
    {
        const auto wordFont = font (kWordMarkHeight, true);
        const float x = (float) (header.getX() + kEmblemSize + kBrandGap);
        const float baseline = (float) header.getCentreY() + kWordMarkHeight * 0.33f;
        g.setFont (wordFont);
        g.setColour (colour::crimson);
        g.drawSingleLineText ("Vio", juce::roundToInt (x), juce::roundToInt (baseline));
        g.setColour (colour::silver);
        g.drawSingleLineText ("Logic", juce::roundToInt (x + juce::GlyphArrangement::getStringWidth (wordFont, "Vio")), juce::roundToInt (baseline));
    }

    // the hairline under the presets
    g.setColour (colour::hairline);
    g.fillRect (0, kHeaderHeight - 1, getWidth(), 1);
}

void MainComponent::paintStatus (juce::Graphics& g)
{
    const int sy = getHeight() - kStatusHeight;
    g.setColour (colour::hairline);
    g.fillRect (0, sy, getWidth(), 1);
    g.setColour (statusIsProblem ? colour::problem : colour::secondary);
    g.setFont (font (12.5f));
    const int textRight = (updateButton.isVisible() ? updateButton.getX() : styleButton.getX()) - 16;   // 2.3
    g.drawText (statusText, kMargin, sy, textRight - kMargin, kStatusHeight, juce::Justification::centredLeft, true);
}

void MainComponent::resized()
{
    auto area = getLocalBounds();
    layoutHeader (area.removeFromTop (kHeaderHeight));
    layoutStatus (area.removeFromBottom (kStatusHeight));
    dockArea = {};
    if (plan.dock)
    {
        dockArea = area.removeFromRight (layout::kDockWidth);
        area.removeFromRight (layout::kDockRule);   // the hairline at its left, painted
    }
    layoutDock();

    // 2.2: the performance view covers the display and the columns (not a docked camera panel)
    performance.setBounds (area);

    auto band = area.removeFromBottom (plan.paged ? layout::kPagedColumnsBand : kColumnsBand);
    displayBottom = area.getBottom();
    layoutDisplay (area);
    layoutColumns (band);

    if (splash != nullptr)
        splash->setBounds (getLocalBounds());
}

void MainComponent::layoutHeader (juce::Rectangle<int> header)
{
    auto headerRow = header.withSizeKeepingCentre (header.getWidth() - 2 * kMargin, PresetBar::kHeight);
    headerRow.removeFromLeft (kBrandWidth + 16);   // the emblem and the word mark, painted
    fullscreenButton.setBounds (headerRow.removeFromRight (kFullscreenButtonSize));
    headerRow.removeFromRight (8);
    performanceButton.setBounds (headerRow.removeFromRight (kFullscreenButtonSize));   // 2.2
    headerRow.removeFromRight (8);                                                     // 2.2
    languageButton.setBounds (headerRow.removeFromRight (46));
    headerRow.removeFromRight (8);
    cameraButton.setBounds (headerRow.removeFromRight (102));
    headerRow.removeFromRight (8);
    audioButton.setBounds (headerRow.removeFromRight (176));
    headerRow.removeFromRight (8);
    calibrateButton.setBounds (headerRow.removeFromRight (116));
    headerRow.removeFromRight (24);
    presetBar->setBounds (headerRow.withWidth (juce::jmin (640, headerRow.getWidth())));
}

void MainComponent::layoutStatus (juce::Rectangle<int> line)
{
    auto status = line.reduced (kMargin, 8);
    panicButton.setBounds (status.removeFromRight (116));
    status.removeFromRight (8);
    settingsButton.setBounds (status.removeFromRight (116));
    status.removeFromRight (8);
    diagnosisButton.setBounds (status.removeFromRight (150));   // 2.3
    status.removeFromRight (8);
    styleButton.setBounds (status.removeFromRight (105));
    status.removeFromRight (8);
    if (updateButton.isVisible())
        updateButton.setBounds (status.removeFromRight (124));
}

void MainComponent::layoutDock()
{
    // Only a docked panel (fullscreen, 2.1) is a child of this component; a panel in its own window is left alone.
    if (cameraPanel == nullptr || cameraPanel->getParentComponent() != this)
        return;

    cameraPanel->setVisible (! dockArea.isEmpty());
    if (dockArea.isEmpty())
        return;

    // At the top of the dock, scaled down where it is taller than the dock (never cut off).
    const float scale = plan.panelScrolls ? (float) dockArea.getHeight() / (float) CameraPanel::kHeight : plan.panelScale;
    cameraPanel->setTransform (juce::AffineTransform::scale (scale).translated ((float) dockArea.getX(), (float) dockArea.getY()));
    cameraPanel->setBounds (0, 0, CameraPanel::kWidth, CameraPanel::kHeight);
}

void MainComponent::layoutDisplay (juce::Rectangle<int> displayArea)
{
    display.setBounds (displayArea);
    tuneMeter.setBounds (display.tuningArea().translated (displayArea.getX(), displayArea.getY()));   // 2.4
    placeOverlays();

    auto row = juce::Rectangle<int> (displayArea.getX() + 12, displayArea.getBottom() - 101, LiveDisplay::kNoteWidth - 24, 21);
    for (int i = 0; i < 3; ++i)
    {
        (i == 0 ? masterButton : lanes[2*i-2]).setBounds (row.withWidth (110));
        (i == 0 ? midiButton : lanes[2*i-1]).setBounds (row.withTrimmedLeft (115));
        row.translate (0, 24);
    }
    freezeLabel.setBounds (row.removeFromLeft (68));
    row.removeFromLeft (3);
    freezeSoloButton.setBounds (row.removeFromLeft (40));
    row.removeFromLeft (3);
    freezeModeButton.setBounds (row.removeFromRight (43));
    row.removeFromRight (3);
    freezeHarmonyButton.setBounds (row);
}

void MainComponent::toggleLane (int i)
{
    auto& e = settings.engine;
    if (i == 0)
    {
        e.audioSolo = ! e.soloEnabled();
        e.soloExplicit = true;
        if (e.audioSolo) e.dryKill = false;
    }
    if (i == 1)
    {
        e.audioSolo = e.soloEnabled();
        e.soloExplicit = true;
        if (! e.triad) e.midiHarmony = false;
        e.audioHarmony = ! (e.triad && e.audioHarmony);
        if (e.audioHarmony) e.triad = true;
    }
    if (i == 2) e.midiMain = ! e.midiMain;
    if (i == 3)
    {
        if (! e.triad)
        {
            e.audioSolo = e.soloEnabled();
            e.soloExplicit = true;
            e.audioHarmony = false;
        }
        e.midiHarmony = ! (e.triad && e.midiHarmony);
        if (e.midiHarmony) e.triad = true;
    }
    applySettingsToControls();
}

void MainComponent::syncLanes()
{
    const auto& e = settings.engine;
    const bool states[] = { e.soloEnabled(), e.triad && e.audioHarmony, e.midiMain, e.triad && e.midiHarmony };
    const char* names[] = { "Audio Solo", "Audio Harmonie", "MIDI Solo", "MIDI Harmonie" };
    const char* tips[] = { "Originalstimme auf die Audioausgänge legen. Der Mix der einzelnen Effekte bleibt erhalten.",
                           "Harmoniestimmen als Audio ausgeben. Aktiviert bei Bedarf die Harmonie.",
                           "Die gespielte Note auf dem MIDI-Hauptkanal ausgeben.",
                           "Harmoniestimmen per MIDI ausgeben. Aktiviert bei Bedarf die Harmonie." };
    for (int i = 0; i < 4; ++i)
    {
        lanes[i].setButtonText (U (states[i] ? "●  " : "○  ") + lang::tr (names[i]));
        lanes[i].setToggleState (states[i], juce::dontSendNotification);
        lanes[i].setTooltip (lang::tr (U (tips[i])));
    }
    const bool frozen = e.freezeSolo || e.freezeHarmony;
    freezeLabel.setToggleState (frozen, juce::dontSendNotification);
    freezeLabel.setButtonText (lang::tr (frozen ? "Freeze an" : "Freeze aus"));
    freezeLabel.setTooltip (lang::tr (U ("Beide gehaltenen Stimmen freigeben. Solo und Harmonie lassen sich einzeln halten.")));
    languageButton.setButtonText (settings.english ? "EN" : "DE");
    languageButton.setTooltip (settings.english ? "Language · Switch to German" : U ("Sprache · Auf Englisch umschalten"));
    styleButton.setButtonText (lang::tr (settings.classicPure ? "Klassisch Pur" : "Klassisch"));
    styleButton.setTooltip (lang::tr (U ("Zwischen Klassisch und Klassisch Pur wechseln. Die Anordnung bleibt gleich.")));
}

void MainComponent::placeOverlays()
{
    // The pad display exists while the camera can move values. The freeze badge sits beside it then,
    // over the older notes; without it at the left of the overlay area, under the zoom strip.
    const auto overlay = display.overlayArea().translated (display.getX(), display.getY());
    const bool hudShown = cameraSettings.enabled || options.demo;
    padHud.setBounds (overlay);
    padHud.setVisible (hudShown);
    freezeBadge.setTopLeftPosition (hudShown ? overlay.getRight() + 8 : overlay.getX(), overlay.getY());
}

void MainComponent::layoutColumns (juce::Rectangle<int> band)
{
    if (studio == nullptr) return;
    const int width = juce::jmax (band.getWidth(), 1220);
    const float scale = (float) band.getWidth() / (float) width;
    studio->setTransform (juce::AffineTransform::scale (scale).translated ((float) band.getX(), (float) band.getY()));
    studio->setBounds (0, 0, width, (int) ((float) band.getHeight() / scale));
}

void MainComponent::prepareFullscreen (bool full)
{
    // Only on a confirmed change of state: a request that does not happen loses nothing.
    if (full == fullscreenNow)
        return;
    fullscreenNow = full;

    if (full)
    {
        // The camera control docks at the right if its window was open or the camera runs.
        cameraBackToWindow = cameraDialog != nullptr;
        if (cameraDialog != nullptr || options.dock || cameraSettings.enabled)
            dockCameraPanel();
    }
    else
    {
        const bool back = cameraBackToWindow;
        dockWanted = false;
        cameraBackToWindow = false;
        undockCameraPanel (back);   // the window again only if it was open when fullscreen began
    }

    settings.fullscreen = full;
    saveSettings();
}

bool MainComponent::wantsDock() const noexcept
{
    return dockWanted;
}

void MainComponent::setPlan (const layout::Plan& p)
{
    plan = p;

    cameraButton.setTooltip (U ("Kamera-Steuerung: Die Geigenschnecke steuert zwei Controller wie ein XY-Pad, ein schneller Ruck schaltet Chord Freeze, "
                                "die Bogenhand k\xc3\xbcndigt Bogenwechsel an; Nicken und Kopfsch\xc3\xbctteln schalten Funktionen. Das Bild bleibt auf diesem Mac. "
                                "Der Punkt zeigt, ob sie an (gr\xc3\xbcn) oder aus (rot) ist. ")
                             + (plan.fullscreen ? U ("Ein Klick zeigt oder verbirgt sie rechts im Fenster.")
                                                : U ("Ein Klick \xc3\xb6" "ffnet das Kamera-Fenster.")));

    fullscreenButton.setIcon (plan.fullscreen ? IconButton::Icon::exitFullscreen : IconButton::Icon::enterFullscreen);
    fullscreenButton.setTooltip (plan.fullscreen
        ? U ("Beendet den Vollbildmodus (ESC oder Ctrl + Cmd + F).")
        : U ("Schaltet die Tracking- und Analyse-Ansicht f\xc3\xbcr maximale \xc3\x9c" "bersicht auf der B\xc3\xbchne in den Vollbildmodus "
             "(Shortcut: Ctrl + Cmd + F, Beenden mit ESC)."));
}

void MainComponent::setFullscreen (bool on)
{
    if (on == plan.fullscreen)
        return;

    // 2.1.1: the window itself covers the screen (title bar kept, no fullscreen space of macOS).
    // macOS's own fullscreen left the window at its size on a black screen, taking no clicks.
    auto* root = dynamic_cast<WindowRoot*> (getParentComponent());
    auto* window = findParentComponentOfClass<juce::DocumentWindow>();
    if (root == nullptr || window == nullptr)
        return;

    if (on)
    {
        const auto* screen = juce::Desktop::getInstance().getDisplays().getDisplayForRect (window->getScreenBounds());
        if (screen == nullptr)
            return;
        auto area = screen->userBounds.getSmallestIntegerContainer();   // below the menu bar, beside the Dock
        if (auto* peer = window->getPeer())
            if (const auto frame = peer->getFrameSizeIfPresent())
                area = (*frame).subtractedFrom (area);   // the native title bar stays visible
        windowPosBeforeFullscreen = window->getPosition();
        hasWindowPosBeforeFullscreen = true;
        root->setForcedFullscreen (true);   // first, so the window does not take this as its own place
        window->setBounds (area);
    }
    else
    {
        root->setForcedFullscreen (false);
        window->setContentComponentSize (kWidth, kHeight);
        if (hasWindowPosBeforeFullscreen)
            window->setTopLeftPosition (windowPosBeforeFullscreen);
    }
}

bool MainComponent::isFullscreenKey (const juce::KeyPress& key)
{
    return key == juce::KeyPress ('f', juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::commandModifier, 0);
}

void MainComponent::showPage (int index)
{
    page = juce::jlimit (0, 5, index);
    studio->show (page);
}

void MainComponent::launchCallout (std::unique_ptr<juce::Component> content, juce::Component& anchor)
{
    // In fullscreen (2.1) a callout opens inside this component instead, so it is scaled with it.
    if (plan.fullscreen)
        juce::CallOutBox::launchAsynchronously (std::move (content), getLocalArea (&anchor, anchor.getLocalBounds()), this);
    else
        juce::CallOutBox::launchAsynchronously (std::move (content), anchor.getScreenBounds(), nullptr);
}

void MainComponent::saveSettings()
{
    // The active instrument profile always equals the profile part of what is written (2.1).
    auto disk = forDisk();
    if (profiles.list.updateActive (vm::ProfileValues::of (disk.engine, diskDeadZone())))
        profiles.markChanged();
    disk.profilesJson = settings.profilesJson = profiles.toJson();
    store->save (disk);
}

AppSettings MainComponent::forDisk() const
{
    auto copy = settings;
    if (draftSaved.has_value())
    {
        // a calibration draft is shown: the 16 calibrated fields and the dead zone as saved
        vm::calib::copyCalibratedFields (*draftSaved, copy.engine);
        auto savedCamera = cameraSettings;
        savedCamera.pad.deadZone = draftSavedDeadZone;
        copy.cameraJson = savedCamera.toJson();
    }
    return copy;
}

float MainComponent::diskDeadZone() const
{
    return draftSaved.has_value() ? draftSavedDeadZone : cameraSettings.pad.deadZone;
}

//==============================================================================
// 2.2: the performance view

void MainComponent::setupPerformance()
{
    performanceButton.setIcon (IconButton::Icon::performance);
    performanceButton.setTooltip (U ("Performance-Ansicht f\xc3\xbcr die B\xc3\xbchne: Ton, Akkord und externer Akkord gro\xc3\x9f, die wichtigen Schalter, "
                                     "CPU-Last und Latenz auf einen Blick. Taste P \xc3\xb6" "ffnet und schlie\xc3\x9f" "t sie; "
                                     "noch ein Klick oder ESC f\xc3\xbchrt zur\xc3\xbc" "ck."));
    performanceButton.setWantsKeyboardFocus (false);
    performanceButton.onClick = [this] { showPerformance (! performance.isVisible()); };
    setSwitchStyle (performanceButton, SwitchStyle::latch);
    addAndMakeVisible (performanceButton);

    // Every switch takes the path of the MIDI control (remoteControl): the same settings, the same
    // controls and windows updated, the same status sent out. Its state is read from the settings.
    const auto toggle = [this] (const char* id)
    {
        return [this, id]
        {
            remoteControl (params::indexOf (id), true, 127);
            performance.refreshSwitches();
        };
    };
    const auto state = [this] (const char* id)
    {
        return [this, id]
        {
            const int index = params::indexOf (id);
            return index >= 0 && params::all()[(size_t) index].get (settings) >= 0.5;
        };
    };
    const auto& e = settings.engine;

    std::vector<PerformanceView::Switch> list;
    list.push_back ({ "Erkennung", U ("Hauptschalter der Tonh\xc3\xb6henerkennung. Aus beendet sofort alle Noten: "
                                     "MIDI-Hauptstimme, MIDI-Harmonien und Audio-Harmonizer (wie die Leertaste)."),
                      state ("enabled"), toggle ("enabled"), nullptr });
    // 2.2: the MIDI outputs on their own (decision 9: the audio harmonizer alone, MIDI off)
    list.push_back ({ "MIDI-Hauptstimme", U ("Die Hauptstimme als MIDI (Noten, Pitch Bend, Controller auf dem MIDI-Kanal). Aus: es geht kein MIDI "
                                            "der Hauptstimme hinaus, klingende Noten enden; Erkennung, MIDI-Harmonien und Audio-Harmonizer laufen weiter."),
                      state ("midiMain"), toggle ("midiMain"), [&e] { return e.enabled; } });
    list.push_back ({ "MIDI-Harmonien", U ("Die Harmoniestimmen als MIDI auf dem Harmonie-Kanal. Aus: nur das MIDI schweigt, der Audio-Harmonizer "
                                          "spielt seine Stimmen weiter. Ob \xc3\xbc" "berhaupt Harmonien gebildet werden, legt \xe2\x80\x9eHarmonie\xe2\x80\x9c "
                                          "im Hauptfenster fest."),
                      state ("midiHarmony"), toggle ("midiHarmony"), [&e] { return e.enabled && e.triad; } });
    list.push_back ({ "Audio-Harmonizer", U ("Spielt die Harmoniestimmen mit dem eigenen Klang der Geige \xc3\xbc" "ber den Audio-Ausgang."),
                      state ("audioHarmony"), toggle ("audioHarmony"), nullptr });
    list.push_back ({ "Grundton in Harmonien", U ("Ob der unver\xc3\xa4nderte Ton (0 Halbt\xc3\xb6ne) in den Harmonien mitklingt: auf dem Harmonie-Kanal "
                                                 "und im Audio-Harmonizer. Aus: nur die echten Intervalle."),
                      state ("rootInHarmony"), toggle ("rootInHarmony"), nullptr });
    list.push_back ({ "Glissando-Sperre", U ("Gleitest du ohne neuen Bogenstrich, bleibt die Harmonie (MIDI und Audio) auf der zuletzt angestrichenen "
                                            "Note. Ein sauberer Griffwechsel nimmt sie sofort mit, Vibrato bleibt."),
                      state ("glissLock"), toggle ("glissLock"), [&e] { return ! e.doubleString; } });   // 2.2: off with Double-String
    list.push_back ({ "Harmonie halten", freezeHarmonyButton.getTooltip(),
                      state ("freezeHarmony"), nullptr, [&e] { return e.enabled && e.triad; } });
    list.push_back ({ "Double-String (Beta)", U ("Erkennt zwei gleichzeitig gestrichene Saiten (Doppelgriffe). Der Sprungschutz ist dann aus, "
                                                "als Harmonien gehen nur Oktaven."),
                      state ("doubleString"), toggle ("doubleString"), nullptr });
    list.push_back ({ "Kopfgesten", U ("Kopfnicken und Kopfsch\xc3\xbctteln der Kamera-Steuerung an oder aus (beide zusammen; einzeln im Kamera-Fenster)."),
                      [this] { return gestureOn (true) || gestureOn (false); },
                      [this]
                      {
                          // both end in the same state: on if neither was, off if one or both were
                          const bool any = gestureOn (true) || gestureOn (false);
                          if (gestureOn (true) == any)
                              remoteControl (params::indexOf ("gestureNod"), true, 127);
                          if (gestureOn (false) == any)
                              remoteControl (params::indexOf ("gestureShake"), true, 127);
                          performance.refreshSwitches();
                      },
                      nullptr });
    list.push_back ({ "Alle Noten aus", panicButton.getTooltip(), nullptr, toggle ("panic"), nullptr });
    performance.setSwitches (std::move (list));
    performance.setHold ("Harmonie halten", { [this] { chordFreezePress(); }, [this] { chordFreezeRelease(); },
                                              [this] { return freezeStateText(); } });   // 2.3
    performance.onClose = [this] { showPerformance (false); };
    addChildComponent (performance);

    if (juce::JUCEApplicationBase::getCommandLineParameterArray().contains ("--show-performance"))
    {
        juce::Component::SafePointer<MainComponent> safeThis (this);
        juce::Timer::callAfterDelay (600, [safeThis] { if (safeThis != nullptr) safeThis->showPerformance (true); });
    }
}

bool MainComponent::gestureOn (bool nod) const
{
    // 2.2: the camera window's own switch for each gesture
    return nod ? cameraSettings.nodOn : cameraSettings.shakeOn;
}

void MainComponent::showPerformance (bool show)
{
    performanceButton.setToggleState (show, juce::dontSendNotification);
    if (show == performance.isVisible())
        return;

    performance.setVisible (show);
    if (show)
    {
        performance.toFront (false);
        if (splash != nullptr)
            splash->toFront (false);
        performanceTicks = 0;
        performance.refreshSwitches();
    }
}

void MainComponent::updatePerformance (const AudioHost::Meters& m, const LiveFrame& f)
{
    if (! performance.isVisible())
        return;

    // the chord keyboard's chord and how it is connected
    const auto& e = settings.engine;
    PerformanceView::ExternalChord external;
    external.used = e.harmonySource == vm::HarmonySource::ExternalChords;
    if (m.chordRoot >= 0)
    {
        vm::chord::Chord c;
        c.root = (int8_t) m.chordRoot;
        c.quality = (vm::chord::Quality) m.chordQuality;
        c.bass = (int8_t) m.chordBass;
        external.symbol = juce::String::fromUTF8 (vm::chord::symbol (c, vm::chord::usesFlats (m.keyTonic)).c_str());
    }
    if (external.used)
    {
        const bool noInput = settings.chordInputName.isEmpty();
        external.problem = ! options.demo && (noInput || ! chordInput.isInputOpen());
        external.state = options.demo ? U ("Demo-Akkorde")
                       : noInput      ? U ("Kein MIDI-Eingang gew\xc3\xa4hlt")
                       : external.problem ? U ("MIDI-Eingang getrennt: ") + settings.chordInputName
                                          : U ("MIDI-Eingang: ") + settings.chordInputName;
    }
    if (e.harmonySource == vm::HarmonySource::AutoScale)   // 2.4: "Harmonie-Quelle: Auto-Scale \xc2\xb7 D-Dur \xc2\xb7 82 %"
        external.autoScale = m.autoRoot >= 0 ? autoscale::stateText (m.autoRoot, m.autoMode, m.autoConfidence, m.autoLocked)
                                             : U ("\xe2\x80\x93");
    performance.update (f, e, external);

    // the figures ten times a second
    if (performanceTicks++ % 3 != 0)
        return;
    PerformanceView::Driver driver;
    if (auto* device = deviceManager.getCurrentAudioDevice(); device != nullptr && device->isPlaying() && ! options.demo)
    {
        driver.running = true;
        driver.sampleRate = device->getCurrentSampleRate();
        driver.inputLatency = device->getInputLatencyInSamples();
        driver.outputLatency = device->getOutputLatencyInSamples();
        driver.xruns = device->getXRunCount();
    }
    performance.measure (host.takeLoad(), driver, cameraSettings.enabled, camera.cpuSeconds());   // 2.2: the camera's own CPU
}

//==============================================================================
// The button, performance view and camera nod share one switch. MIDI has
// its own edge detection in remoteControl so a pedal cannot release the mouse.

void MainComponent::chordFreezePress()
{
    auto& e = settings.engine;
    if (! e.enabled || ! e.triad || chordFreeze.held())   // as the button's enabled state; a repeated 127 counts once
        return;
    chordFreeze.press (e);
    applySettingsToControls();   // the button and the engine
    performance.refreshSwitches();
}

void MainComponent::chordFreezeRelease()
{
    if (! chordFreeze.held())
        return;
    chordFreeze.release();
    refreshFreezeButton();
    performance.refreshSwitches();
}

void MainComponent::chordFreezeTap()
{
    chordFreezePress();
    chordFreezeRelease();
}

void MainComponent::chordFreezeStepMode (bool on)
{
    settings.engine.freezeStepMode = on;
    applySettingsToControls();
    performance.refreshSwitches();
    showNotice (U (on ? "Harmonie halten · Step" : "Harmonie halten · Hold"), 3);
}

void MainComponent::refreshFreezeButton()
{
    freezeModeButton.setButtonText (settings.engine.freezeStepMode ? "Step" : "Hold");
}

juce::String MainComponent::freezeStateText() const
{
    const bool on = settings.engine.freezeHarmony;
    if (settings.engine.freezeStepMode)
        return on ? U ("Step \xc2\xb7 an") : U ("Step \xc2\xb7 aus");
    return on ? U ("Hold \xc2\xb7 an") : U ("Hold \xc2\xb7 aus");
}

//==============================================================================
// 2.3: "MIDI an/aus" - both MIDI outputs at once

bool MainComponent::midiOutputsOn() const
{
    return settings.engine.midiMain || settings.engine.midiHarmony;
}

void MainComponent::setMidiOutputs (bool on)
{
    auto& e = settings.engine;
    if (on == midiOutputsOn())
        return;

    if (! on)
    {
        settings.midiMainBefore = e.midiMain;   // in the settings file: "MIDI an" after a restart too
        settings.midiHarmonyBefore = e.midiHarmony;
        e.midiMain = e.midiHarmony = false;
    }
    else
    {
        const bool none = ! settings.midiMainBefore && ! settings.midiHarmonyBefore;
        e.midiMain = settings.midiMainBefore || none;
        e.midiHarmony = settings.midiHarmonyBefore || none;
    }
    applySettingsToControls();   // the channel boxes ("Aus") and the engine
    performance.refreshSwitches();
}

//==============================================================================
// 2.3: own voicings ("Eigene Voicings" in the voicing menu), app-wide in the settings file

void MainComponent::rebuildVoicingMenu()
{
    voicingBox.clear (juce::dontSendNotification);
    addDescribedItem (voicingBox, kSmartVoicingItem, "Smart Voicing",
                      U ("Dreiklang oder Powerchord mit wählbarer Klangfarbe, Erweiterungen und Register. Für feste Tonart oder Auto-Scale."));
    for (const auto& entry : kVoicingMenu)
        addDescribedItem (voicingBox, entry.index + 1, U (entry.name), U (entry.description));

    voicingBox.addSeparator();
    voicingBox.addSectionHeading (U ("Eigene Voicings"));
    for (size_t i = 0; i < ownVoicings.size(); ++i)
        addDescribedItem (voicingBox, kOwnVoicingFirst + (int) i, ownVoicings[i].name, ownvoicings::describe (ownVoicings[i].voices));
    addDescribedItem (voicingBox, kVoicingSaveItem, U ("Aktuelles Voicing speichern \xe2\x80\xa6"),
                      U ("Speichert die Stimmen, die gerade klingen, unter einem eigenen Namen \xe2\x80\x93 dauerhaft f\xc3\xbcr die ganze App, "
                         "nicht im Preset."));
    addDescribedItem (voicingBox, kVoicingRenameItem, U ("Eigenes Voicing umbenennen \xe2\x80\xa6"),
                      U ("Gibt dem gew\xc3\xa4hlten eigenen Voicing einen neuen Namen."));
    addDescribedItem (voicingBox, kVoicingDeleteItem, U ("Eigenes Voicing l\xc3\xb6schen \xe2\x80\xa6"),
                      U ("Nimmt das gew\xc3\xa4hlte eigene Voicing aus der Liste; was gerade klingt, bleibt."));
}

int MainComponent::currentOwnVoicing() const
{
    const auto& e = settings.engine;
    if (vm::scale::clampVoicing (e.voicing) != vm::scale::kFreeVoicing)
        return -1;
    const auto voices = vm::scale::cleanFreeMask (e.freeVoicing);
    // the one chosen last, while it still plays (two names may hold the same voices)
    if (juce::isPositiveAndBelow (selectedOwn, (int) ownVoicings.size()) && ownVoicings[(size_t) selectedOwn].voices == voices)
        return selectedOwn;
    for (size_t i = 0; i < ownVoicings.size(); ++i)
        if (ownVoicings[i].voices == voices)
            return (int) i;
    return -1;
}

bool MainComponent::voicingMenuCommand()
{
    const int id = voicingBox.getSelectedId();
    if (id <= vm::scale::kVoicingCount || id == kSmartVoicingItem)
    {
        settings.engine.smartVoicing = id == kSmartVoicingItem;
        return false;
    }

    if (id >= kOwnVoicingFirst)
    {
        selectOwnVoicing (id - kOwnVoicingFirst, true);
        return true;
    }

    refreshVoicingLabel();   // the box shows what plays again
    if (id == kVoicingSaveItem)
        askSaveOwnVoicing();
    else if (id == kVoicingRenameItem)
        askRenameOwnVoicing();
    else if (id == kVoicingDeleteItem)
        askDeleteOwnVoicing();
    return true;
}

void MainComponent::selectOwnVoicing (int index, bool openPanel)
{
    if (! juce::isPositiveAndBelow (index, (int) ownVoicings.size()))
        return;

    // Its voices are copied into the Total Free Voicing (a Sound-Preset stores them from there).
    auto& e = settings.engine;
    e.smartVoicing = false;
    if (e.voicing != vm::scale::kFreeVoicing)
    {
        e.voicingEdited = false;
        e.voicingVoices = vm::scale::presetMask (vm::scale::kFreeVoicing);
    }
    e.voicing = vm::scale::kFreeVoicing;
    e.freeVoicing = ownVoicings[(size_t) index].voices;
    selectedOwn = index;
    settings.ownVoicingChosen = ownVoicings[(size_t) index].name;   // saved with the settings below
    applySettingsToControls();
    if (openPanel)
        showVoicingPanel();   // as every type (2.0)
}

void MainComponent::storeOwnVoicings()
{
    settings.ownVoicingsJson = ownvoicings::toJson (ownVoicings);
    settings.ownVoicingChosen = juce::isPositiveAndBelow (selectedOwn, (int) ownVoicings.size())
                              ? ownVoicings[(size_t) selectedOwn].name : juce::String();   // also after a rename
    rebuildVoicingMenu();
    refreshVoicingLabel();   // the selection first: pushSettings reads the voicing from the box
    pushSettings();          // the double-string locks of the menu, and the settings file
}

namespace
{
    /** Shows the window; `onConfirm` runs only for the confirming button (result 1). */
    void showVoicingDialog (juce::AlertWindow* window, juce::Component::SafePointer<MainComponent> owner,
                            std::function<void (juce::AlertWindow&)> onConfirm)
    {
        juce::Component::SafePointer<juce::AlertWindow> alert (window);
        window->enterModalState (true, juce::ModalCallbackFunction::create ([owner, alert, onConfirm] (int result)
        {
            if (result == 1 && owner != nullptr && alert != nullptr)
                onConfirm (*alert.getComponent());
        }), true);
        if (auto* editor = window->getTextEditor ("name"))
        {
            editor->setInputRestrictions (ownvoicings::kMaxNameLength);
            editor->selectAll();
            editor->grabKeyboardFocus();
        }
    }

    juce::String quotedName (const juce::String& name) { return U ("\xe2\x80\x9e") + name + U ("\xe2\x80\x9c"); }
}

void MainComponent::askSaveOwnVoicing()
{
    const auto voices = vm::scale::cleanFreeMask (vm::voicingMask (settings.engine));
    const int own = currentOwnVoicing();
    juce::String suggestion = own >= 0 ? ownVoicings[(size_t) own].name : juce::String();
    for (int n = (int) ownVoicings.size() + 1; suggestion.isEmpty(); ++n)
        if (ownvoicings::indexOf (ownVoicings, U ("Mein Voicing ") + juce::String (n)) < 0)
            suggestion = U ("Mein Voicing ") + juce::String (n);

    auto* window = new juce::AlertWindow (U ("Voicing speichern"),
                                          ownvoicings::describe (voices) + U (". Ein vorhandener Name wird \xc3\xbc" "berschrieben."),
                                          juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", suggestion, "Name");
    window->addButton (U ("Speichern"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton (U ("Abbrechen"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    showVoicingDialog (window, this, [this, voices] (juce::AlertWindow& w)
    {
        const auto name = ownvoicings::cleanName (w.getTextEditorContents ("name"));
        if (name.isEmpty())
            return;
        int at = ownvoicings::indexOf (ownVoicings, name);
        if (at >= 0)
        {
            ownVoicings[(size_t) at].voices = voices;
        }
        else
        {
            if ((int) ownVoicings.size() >= ownvoicings::kMaxCount)
            {
                showNotice (U ("Die Liste der eigenen Voicings ist voll (") + juce::String (ownvoicings::kMaxCount) + ").", 4);
                return;
            }
            ownVoicings.push_back ({ name, voices });
            at = (int) ownVoicings.size() - 1;
        }
        selectedOwn = at;
        storeOwnVoicings();
        selectOwnVoicing (at, false);   // the same voices, now under their name
        showNotice (U ("Voicing ") + quotedName (name) + U (" gespeichert"), 3);
    });
}

void MainComponent::askRenameOwnVoicing()
{
    const int own = currentOwnVoicing();
    if (own < 0)
        return;
    const auto oldName = ownVoicings[(size_t) own].name;   // by name: the list may change while the window is open

    auto* window = new juce::AlertWindow (U ("Eigenes Voicing umbenennen"), {}, juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", oldName, "Name");
    window->addButton (U ("Umbenennen"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton (U ("Abbrechen"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    showVoicingDialog (window, this, [this, oldName] (juce::AlertWindow& w)
    {
        const auto name = ownvoicings::cleanName (w.getTextEditorContents ("name"));
        const int at = ownvoicings::indexOf (ownVoicings, oldName);
        const int taken = ownvoicings::indexOf (ownVoicings, name);
        if (name.isEmpty() || at < 0)
            return;
        if (taken >= 0 && taken != at)
        {
            showNotice (U ("Den Namen ") + quotedName (name) + U (" gibt es schon."), 4);
            return;
        }
        ownVoicings[(size_t) at].name = name;
        storeOwnVoicings();
    });
}

void MainComponent::askDeleteOwnVoicing()
{
    const int own = currentOwnVoicing();
    if (own < 0)
        return;
    const auto name = ownVoicings[(size_t) own].name;

    auto* window = new juce::AlertWindow (U ("L\xc3\xb6schen"),
                                          U ("Eigenes Voicing ") + quotedName (name) + U (" l\xc3\xb6schen? Was gerade klingt, bleibt "
                                                                                       "als Total Free Voicing."),
                                          juce::MessageBoxIconType::QuestionIcon, this);
    window->addButton (U ("L\xc3\xb6schen"), 1);
    window->addButton (U ("Abbrechen"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    showVoicingDialog (window, this, [this, name] (juce::AlertWindow&)
    {
        const int at = ownvoicings::indexOf (ownVoicings, name);
        if (at < 0)
            return;
        ownVoicings.erase (ownVoicings.begin() + at);
        selectedOwn = selectedOwn == at ? -1 : (selectedOwn > at ? selectedOwn - 1 : selectedOwn);
        storeOwnVoicings();
    });
}
