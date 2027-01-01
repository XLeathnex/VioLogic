# Dateikarte {.anhang #dateikarte}

::: kapitelvorspann
Alle Quelldateien mit Zeilenzahl (Kopf- und Implementierungsdatei zusammen) und dem ersten Satz
ihres Kopfkommentars im Original. Die Tabelle wurde aus dem Repository erzeugt (Stand 01.01.2027, Version 3.0.0). Kapitel 2 ordnet die Dateien in Gruppen.
:::

**Weitere Dateien im Repository:** `CMakeLists.txt` (Projekt, Version, Ziele), `app/CMakeLists.txt`
(App-Ziel, Info.plist-Einträge, Binärdaten), `install.sh` (Installation), `versions.json`
(veröffentlichte Versionen), `CHANGELOG.md`, `README.md`, `LICENSE` (AGPLv3),
`.github/workflows/build.yml` (CI und Release), `.github/workflows/pages.yml` (Website),
`.github/scripts/update-test.sh` (Updater-Test), `assets/` (Icon, Emblem, Start-Animation),
`site/` (Website), `docs/dokumentation/` (Quellen dieser Dokumentation).

## `core/`

| Datei | Zeilen | Kopfkommentar der Datei (Original, gekürzt) |
|--------------|----|-------------------------------|
| `ArtifactGate.h` | 156 | Wet-only input conditioning. |
| `AudioGuards.h` | 89 | 2.3: two small decisions of the audio path, kept apart so they can be tested. |
| `AutoScale.h/cpp` | 536 | Auto-Scale (2.4): the key and scale of the notes just played, for the harmony voices (Settings::harmonySource == HarmonySource::AutoScale). |
| `Biquad.h` | 64 | second-order filter section (RBJ cookbook formulas). |
| `BleedGuard.h/cpp` | 881 | 2.3 open-string bleed suppression ("Leersaiten-Dämpfung", Settings::bleedSuppression). |
| `Calibration.h` | 333 | automatic calibration (2.1, "Automatisches Einmessen"). |
| `CalibrationAnalysis.cpp` | 2006 | calibration: the passes over the takes, the reference notes, the metrics, the detection values, the dead zone and the orchestration of the analysis (see Calibration.h). |
| `CalibrationExample.h/cpp` | 327 | calibration (2.2): the sound examples of the wizard. |
| `CalibrationInternal.h` | 227 | calibration: helpers shared by the Calibration*.cpp files (statistics, the worker pool, engine runs, the detailed evaluation, the harmonizer part and the finding texts). |
| `CalibrationProtocol.cpp` | 523 | calibration: instrument, protocol, goals, take names and the live counter (see Calibration.h). |
| `CalibrationReport.h/cpp` | 891 | the Profimodus diagnosis folder of the calibration (2.1). |
| `CalibrationSound.cpp` | 1425 | calibration: the harmonizer part - bands, the dry atlas, the search per string zone, the rebuilt curves, the mix level and the Profimodus extras (see Calibration.h). |
| `CalibrationText.cpp` | 309 | calibration: the German texts of the wizard and the report and the English notes for the developer (see Calibration.h). |
| `CalibrationTone.cpp` | 372 | calibration (2.4): the string data of the Geigen-Preset - the open strings' exact pitch and decay (for the open-string suppression) and the tone fingerprints of the … |
| `Chord.h/cpp` | 841 | chords from a keyboard (2.1, "Externe Chords"). |
| `ChordFreeze.h` | 42 | One action per press. The release simply rearms the button. |
| `ChordTracker.h/cpp` | 602 | the chord keyboard (2.1, "Externe Chords"). |
| `Curve.h` | 238 | a value that follows the played pitch ("key tracking"), given by a few points over the range of the violin. |
| `DiagExport.h` | 420 | 2.3: writes a diagnosis snapshot (DiagRing.h) to a folder. |
| `DiagRing.h` | 631 | 2.3: the diagnosis recording ("Diagnose-Aufnahme"). |
| `DoubleString.h/cpp` | 811 | two strings at once (2.2 beta, Settings::doubleString). |
| `EffectRack.h/cpp` | 581 | VioLogic 3.0: four freely ordered stereo inserts after the harmonizer. |
| `Engine.h/cpp` | 2053 | audio in, MIDI out. Engine::process() is real-time safe after prepare(): no allocation, no locks, provided the output list has enough capacity reserved (see … |
| `Fft.h` | 84 | 2.4: a small in-place radix-2 FFT (complex, power-of-two sizes). |
| `FxParameters.cpp` | 357 | FxParameters |
| `GlissDetector.h` | 172 | tells a slide on the string from a finger step (2.2, the glissando lock). |
| `HallPresets.h` | 48 | Four starting points for the effect bus. Never change the player's |
| `Harmonizer.h/cpp` | 1633 | the harmony as sound. The harmony voices that go out as MIDI can also be played with the violin's own tone: this class shifts the pitch of the incoming sound, one … |
| `HarmonizerMix.h` | 89 | Per-companion controls, in the same order as the harmony notes with |
| `HarmonyEffects.h/cpp` | 619 | Solo and harmony sends, stereo room, granular effects, diffusion and independent ducking. |
| `InputFilter.h` | 74 | Optional detector pre-filter. Never feed this signal to Solo Dry. |
| `Intonation.h/cpp` | 491 | 2.4: the intonation meter ("Zielton- & Intonationsanzeige"). |
| `MidiEffects.h` | 279 | Effects run on the MIDI voices which passed the output switches, before |
| `MidiTxMonitor.h` | 183 | Fixed-capacity, session-only tap of messages submitted to either MIDI output. |
| `MpeOutput.h/cpp` | 384 | ViolinMIDI core - MPE Lower Zone, after the output switches. |
| `NoteTracker.h/cpp` | 1638 | turns the per-hop pitch/level stream into MIDI. |
| `OctaveShifter.h/cpp` | 613 | whole octaves of everything played (2.2 beta, double-string mode). |
| `OutputStage.h/cpp` | 2024 | the last stage before the MIDI port. |
| `PiezoEq.h/cpp` | 230 | 2.4: the position-adaptive piezo EQ (spec 2.2). |
| `PitchDetector.h/cpp` | 901 | monophonic period detector. |
| `Profiles.h/cpp` | 518 | instrument profiles (2.1). |
| `Publisher.h` | 187 | Meldungen aus Pegel, Tonhöhe und Kontext |
| `Scale.h` | 279 | keys, scales and the harmony voices built on a played note. |
| `SettingsText.h/cpp` | 858 | every engine setting with its name on disk, in one table. |
| `SilentReason.h` | 44 | One vocabulary for both timeline lanes and tracking.csv. Codes are stable |
| `SmartVoicing.h` | 303 | Chord choice, permissions, melodic context, registers and voice leading. |
| `SpscRing.h` | 117 | a lock-free ring between exactly two threads. |
| `StatusFeedback.h/cpp` | 290 | Status feedback (2.2): the states of the MIDI-bound parameters go back out as MIDI, on the controller or note the user learned for them, so a host (MainStage) or a … |
| `StringTone.h/cpp` | 539 | 2.4: the tone of a string in a position (spec 2.1, 2.2). |
| `Types.h` | 378 | shared types. Plain C++17, no dependencies, so the same code runs in the app and in the tests. |
| `Vmp.h` | 190 | VMP-Rahmen und Stream-Decoder |
| `WavFile.h` | 179 | WAV files for the calibration report (2.1): mono float32 out; 16, 24 and 32-bit PCM and float32 in (the first channel). |

## `app/`

| Datei | Zeilen | Kopfkommentar der Datei (Original, gekürzt) |
|--------------|----|-------------------------------|
| `AboutPanel.h/cpp` | 282 | The window "Ueber VioLogic" (About): the emblem large, the word mark, the version, what the app does and its earlier names, the licence and the project's address. |
| `AudioHost.h/cpp` | 968 | Connects the audio interface to the engine and the engine to the virtual MIDI port. |
| `AudioHostParts.h` | 133 | The parts of AudioHost that decide something, as plain C++ without JUCE, so the tests can check them (2.1): the chord meter packed into one word, the level's lowest … |
| `AudioPanel.h/cpp` | 1437 | The audio harmonizer (the harmony voices made from the violin's own sound), the content of its own window "Audio-Harmonizer". |
| `AutoScalePanel.h/cpp` | 312 | The callout of "Auto-Scale" (2.4, the "..." next to "Harmonie-Quelle" while Auto-Scale is chosen): the confidence threshold, the analysis window, "Lock Scale" and the … |
| `Brand.h/cpp` | 320 | Name, colours, type and the logo. |
| `BusPanel.h/cpp` | 231 | BusPanel |
| `CalibrationSession.h/cpp` | 1685 | One run of the automatic calibration (2.1, "Einmessen"): the state machine behind the wizard, the capture thread that cuts the input into takes, and the analysis and … |
| `CalibrationWizard.h/cpp` | 1609 | The window of the automatic calibration (2.1, "Einmessen", 760 x 560): the intro (mode, strings), one page per step with the strings, the instruction, the level and … |
| `CameraBow.h/cpp` | 496 | The bow hand (2.1, "Bogenhand-Erkennung"). |
| `CameraLogic.h/cpp` | 1010 | What the camera's picture means: where the violin scroll is moved to (two axes, like an XY pad), and whether the player nods or shakes the head. |
| `CameraMarker.h/cpp` | 497 | The colour marker on the violin scroll (2.1): the pipette that learns a sticker's colour from the preview, and the finder that looks for it in every camera frame. |
| `CameraPanel.h/cpp` | 2105 | The camera control in a window of its own ("Kamera"), or docked at the right of the fullscreen main window (2.1). |
| `CameraSettings.h` | 272 | What the camera control remembers between runs. |
| `CameraTracker.h` | 84 | The camera: frames in, body points out. |
| `CameraTracker_mac.mm` | 465 | The Mac's part of CameraTracker: AVFoundation delivers frames on its own queue, Vision finds the body points in them. |
| `CameraTracker_stub.cpp` | 26 | CameraTracker where there is no camera support (everything but macOS). |
| `ChordInput.h/cpp` | 231 | The MIDI input of the chord keyboard (2.1, "Externe Chords"), e.g. |
| `ChordPanel.h/cpp` | 493 | The callout of "Externe Chords" (2.1, the "..." next to "Harmonie-Quelle"): the MIDI input of the chord keyboard, the chord range (split note with "Lernen", or the … |
| `CurveEditor.h/cpp` | 919 | An editor for a value that follows the played pitch (vm::Curve, "key tracking") over the strings of the violin: since 2.2 from just below the lowest string of the … |
| `DescribedMenu.h/cpp` | 127 | Combo-box entries with a short description under the name, for choices that need a sentence of explanation. |
| `Diagnosis.h/cpp` | 473 | 2.3: the diagnosis recording ("Diagnose-Aufnahme (10 min)"), the app's side of core/DiagRing.h: switches the rings on and off, sizes them for the device's rate, hands … |
| `DiagnosisPage.h` | 26 | 2.3: the "Diagnose" page of the settings window (Diagnosis.cpp). |
| `English.inc` | 1755 | UTF-8 UI text pairs. Keep command IDs, persisted values and device names out. |
| `FreezeBadge.h/cpp` | 100 | The "CHORD FREEZE" pill over the live display (2.1): visible while the harmony is frozen, whatever froze it (button, MIDI, nod, the scroll flick), and flashing for a … |
| `FxPresets.h/cpp` | 373 | Named effect chains have their own files and never replace the instrument. |
| `IntonationView.h/cpp` | 416 | 2.4: the intonation display ("Intonationsanzeige"), a calm stage view of how in tune the note is. |
| `Language.h/cpp` | 255 | Display strings live here. Device identifiers, profile names, filenames, |
| `LayoutCheck.h/cpp` | 893 | "ViolinMIDI --layout-check" (2.1, also the first part of --selftest): lays out the real main window in every configuration that matters - the window with Feste Tonart … |
| `Main.cpp` | 470 | VioLogic (formerly Archet, first ViolinMIDI) - plays virtual instruments from the pitch of a violin. |
| `MainComponent.h/cpp` | 5734 | The main window: the emblem and the presets across the top, the live display below them, the settings in columns (in the order the signal takes), one status line at … |
| `MappingPanel.h/cpp` | 593 | The MIDI remote page of the settings window: which port the foot controller is on, and which controller or note moves which parameter. |
| `MidiRemote.h/cpp` | 784 | Remote control: a MIDI input port, one binding per parameter and MIDI learn. |
| `MidiTxPanel.h/cpp` | 342 | MidiTxPanel |
| `OutputRouting.h/cpp` | 388 | Where the harmonizer's voices go (2.1): the output device and channel pair chosen in the harmonizer window, the clock hint when input and output are different … |
| `PadHud.h/cpp` | 303 | A small translucent XY display for the camera's scroll pad: a crosshair with a crimson cursor where the two values stand, and their percentages below. |
| `Params.h/cpp` | 520 | Every setting that can be changed from outside the window, in one list: the MIDI mapping table shows exactly these, in this order. |
| `PerformanceView.h/cpp` | 770 | 2.2: the performance view ("Performance-Ansicht"): a calm stage view over the main window. |
| `PresetBar.h/cpp` | 601 | The preset selector in the header of the main window: previous / name / next, save, save as and a menu for rename, delete and the folder. |
| `PresetStore.h/cpp` | 411 | Presets as readable JSON files in one folder: one file per preset, slot 1..128 (slot n answers program change n - 1). |
| `ProfileBar.h/cpp` | 253 | The instrument profile in the main window (2.1, "Eingang" item 1 "Instrument"): a box with the profiles and a "..." menu - new, rename, delete, calibrate, and … |
| `ProfileStore.h/cpp` | 580 | The instrument profiles in the settings file (2.1): one JSON text under the key "instrumentProfiles", written together with the plain keys in one save, so the two can … |
| `RackPanel.h/cpp` | 576 | RackPanel |
| `SelfTest.h/cpp` | 911 | "ViolinMIDI --selftest": checks on the real machine what cannot be checked anywhere else - that the engine works inside the app binary and that the virtual MIDI port … |
| `SettingsFields.h/cpp` | 371 | The engine settings in the settings file and in the presets. |
| `SettingsPanel.h/cpp` | 411 | The settings window, four pages: audio input, remote control by MIDI, versions, (2.3) diagnosis. |
| `SettingsStore.h/cpp` | 333 | Everything the app remembers between runs, in one file shared by all versions: going forward or back keeps the settings. |
| `SplashOverlay.h/cpp` | 866 | The start animation. It covers the whole main window while the audio engine, the MIDI ports and the camera come up, then fades away and reveals the app. |
| `Studio.h/cpp` | 408 | Studio |
| `Theme.h/cpp` | 345 | The look of every standard control: buttons, menus, sliders, lists. |
| `TrackingPanel.h/cpp` | 426 | The tracking filters of the pitch detection, for a CallOutBox: attack guard, octave-jump lock, jump guard for stray neighbour strings, and the bridge (hold time) over … |
| `UpdateManager.h/cpp` | 396 | Runs the slow update steps (looking up versions, downloading, unpacking, and in 2.1 putting a version that started well into the Programs folder) on a background … |
| `UpdatePolicy.h/cpp` | 311 | Which version runs at start-up, and when a downloaded version replaces the installed app (2.1: no fallback to an old version). |
| `Updater.h/cpp` | 1208 | Updates and version switching. |
| `VmpPanel.h` | 109 | Port, Status und Direktmonitor |
| `VmpPort.h` | 237 | Worker und SPSC-Übergabe |
| `VoicingPanel.h/cpp` | 1040 | The voicing matrix: the voices of a harmony type as distances from the played note, from two octaves down to two octaves up. |
| `Widgets.h/cpp` | 2186 | The live display (note, tuning, pitch and loudness over time) and the input meter. |
| `WindowLayout.h/cpp` | 182 | The geometry of the main window (2.1): the plan for fullscreen (how much bigger everything is drawn, the logical size it is laid out at, whether the camera panel is … |
| `WindowRoot.h/cpp` | 126 | The main window's content (2.1). |

## `tests/`

| Datei | Zeilen | Kopfkommentar der Datei (Original, gekürzt) |
|--------------|----|-------------------------------|
| `Harness.h` | 263 | Runs the engine over a signal and decodes the MIDI it produced. |
| `protocol.cpp` | 76 | VMP-Konformität |
| `publisher.cpp` | 151 | Ausdruck und Phrasen |
| `Synth.h` | 209 | Test signal generator: a simple bowed/plucked string model with known pitch. |
| `test_24e.h` | 740 | Tests for 2.4 area E: the open strings and tone fingerprints of the calibration (step 8, the 3rd position), the string-brightness index (StringToneEstimator) and the … |
| `test_24s.h` | 542 | tests of 2.4 (S): Auto-Scale, the live key finder for the harmonies (core/AutoScale.h), its way through the Engine into the output stage (R5e) and the audio voices, … |
| `test_24t.h` | 553 | Tests for 2.4, area T: the target-note and intonation display (core/Intonation, the engine's meter). |
| `test_audio23.h` | 451 | Tests for 2.3, area A: the audio harmonizer's input pitch while the jump guard holds a leap (AudioPitchGuard), the harmonizer's octave filter keeping the intervals of … |
| `test_audio231.h` | 526 | Tests for 2.3.1, from the violinist's diagnosis of 2.3.0: 1. |
| `test_audio26.h` | 123 | End-to-end tests for the shared trigger and the wet-only input gate. |
| `test_bleed23.h` | 313 | tests for the 2.3 open-string bleed suppression (core/BleedGuard.h, Settings::bleedSuppression, "Leersaiten-Dämpfung"). |
| `test_bleed24.h` | 348 | tests for the 2.4 open-string suppression (core/BleedGuard.h: calibrated open strings, strength, decay window, re-trigger sensitivity, sum frequency, diagnosis values). |
| `test_bow.h` | 440 | tests for the bow hand on the camera side (2.1, app/CameraBow.h): announced windows around the reversals of synthetic strokes at 15 and 30 frames per second, no … |
| `test_bowcue.h` | 1379 | tests for the engine's 2.1 hooks on the audio thread: the camera's bow cue in the note tracker (rules B1 - B7: a softer dip is a new stroke while the camera announces … |
| `test_calibration.h` | 1621 | tests for the automatic calibration (2.1, core/Calibration.h, core/CalibrationReport.h): the protocol, the live counter, every derived value on synthetic sessions … |
| `test_calibration22.h` | 450 | tests for the calibration changes of 2.2: the example synth (core/CalibrationExample.h), the Profimodus double stops in the protocol, the open-string hint and the … |
| `test_camera.h` | 1192 | tests for the camera's logic (app/CameraLogic.h): the violin hand as a two-axis pad (since 2.0), and nodding / shaking the head. |
| `test_chord.h` | 1218 | tests for the chords of 2.1 (core/Chord.h, core/ChordTracker.h): the tables, recognition, chord scales and the key context, the pentatonic and the voices, and the … |
| `test_chordfreeze23.h` | 383 | Tests for the 2.3 Chord Freeze step mode (spec point 7): Settings::freezeHarmonyStep makes the output stage replace the frozen harmony with the one played now (R7f: … |
| `test_chordstage.h` | 973 | tests for external chords in the output stage and the engine (2.1, OutputStage rule R9): the filter and the voices follow the chord, a chord change re-voices only … |
| `test_detect22.h` | 321 | tests for the 2.2 detection fixes in NoteTracker (D1 - D5 in NoteTracker.h) and its display accessors jumpHeld() and sliding(). |
| `test_detect30.h` | 197 | VioLogic 3.0: re-attacks, short plucks, open-string continuity and diagnosis. |
| `test_diag23.h` | 557 | 2.3: the diagnosis recording (core/DiagRing.h, core/DiagExport.h): the rings wrap in order, a snapshot is aligned on one timecode (audio, hop rows, MIDI), a snapshot … |
| `test_doublestring.h` | 514 | tests for double-string mode (2.2 beta): two notes from one pickup, octave voices for both, the octave shifter, and nothing of it while the mode is off. |
| `test_doublestring23.h` | 212 | tests for the 2.3 double-string repair: realistic double stops (weak low fundamentals, unequal strings, a coloured pickup) are played as two notes, the second note … |
| `test_feedback.h` | 314 | tests for the MIDI status feedback of 2.2 (core/StatusFeedback): the MIDI value of a state, the messages, the diff that sends only what changed, the full dump on a … |
| `test_fx30.h` | 264 | Fixed 128-frame buffers, matching the stage rig. The MIDI cases run |
| `test_hall26.h` | 349 | The effect bus has no dependence on MIDI, the dry signal or the host block size. |
| `test_harmonizer.h` | 1000 | tests for the Harmonizer (the harmony voices played with the violin's own sound). |
| `test_harmonizer22.h` | 429 | Tests for the 2.2 harmonizer: loop level ramp, tone per voice, the root in the harmony, freeze crossfade, soft limiter, trim and clip LED, level curve, and the … |
| `test_integration22.h` | 366 | Tests for the 2.2 audio harmony next to the MIDI harmony (Engine::updateHarmonizerFrame and Engine::process): one glissando-lock decision for both, no bend jumps … |
| `test_live27.h` | 212 | VioLogic 2.7: pedal timing, signal paths and compatibility at the engine boundary. |
| `test_main.cpp` | 1502 | automated tests for the pitch-to-MIDI core. |
| `test_marker.h` | 315 | tests for the colour marker on the scroll (2.1, app/CameraMarker.h): HSV, the pipette on synthetic frames (and its warnings), and the finder in camera frames, with … |
| `test_midi_tx.h` | 90 | test_midi_tx |
| `test_midifx27.h` | 122 | End-to-end MIDI routing plus deterministic collision and panic cases. |
| `test_midiout22.h` | 268 | tests for the MIDI output switches of 2.2 (Settings::midiMain "MIDI-Hauptstimme", midiHarmony "MIDI-Harmonien"; Engine::filterMidiOutputs): a switched-off output … |
| `test_mpe26.h` | 207 | ViolinMIDI - R12: physical MPE Lower Zone, after the two MIDI switches. |
| `test_octavefreeze22.h` | 230 | Tests for the double-string harmony freeze (OctaveShifter, 2.2 review fixes): the freeze follows the stage (armed before the note, mode switch, panic), a re-freeze … |
| `test_perf22.h` | 117 | 2.2: real-time efficiency - the detector's cached block correlations and the skipped analysis. |
| `test_profiles.h` | 567 | tests for the instrument profiles (2.1, core/Profiles.h): the values and their round trip, changes made by another version, the preset rule, "Lowest Latenz", the list … |
| `test_router30.h` | 186 | test_router30 |
| `test_settings21.h` | 393 | tests for the shared model of 2.1: the settings table in the core with its scope column, the text form of the settings, the migration of "Ton halten", the preset … |
| `test_smart26.h` | 344 | R11: exercise the chord palette at the MIDI boundary and at the audio frame. |
| `test_sound30.h` | 294 | Fixed harmonizer slot, comparison, split outputs and companion controls. |
| `test_stage.h` | 1636 | tests for the output stage: key filter, pentatonic sustain, sliding into the key, triad on a second channel, small bend ranges and the master switch. |
| `test_stage2.h` | 1572 | tests for the rewritten output stage: voicings, harmony that follows the pitch (R4), harmony settings (R5b), dynamics controllers, MPE (R5d, R6), freeze (R7), the … |
| `test_stage22.h` | 593 | tests for the output stage of 2.2: the harmony channel is never bent (R4e), the root switch and the double-string voicing filter (R4h), the glissando lock (R4g with … |
| `test_stage3.h` | 307 | Harmony offset and randomized MIDI output invariants. |
| `test_tracker2.h` | 750 | tests for the newer NoteTracker settings: separate note-off threshold (gateOffDb), switchable octave guards, articulation velocity, the controller that carries the … |
| `test_tracker3.h` | 414 | tests for the playing aids in NoteTracker: bridging of short gaps in detection (Settings::bridgeMs) and the jump guard ("wrong string filter": jumpGuard, … |
| `test_ui.h` | 550 | tests for the main window's geometry and the harmonizer output (2.1, app/WindowLayout.h, app/OutputRouting.h): the fullscreen plan on the common screens, the 75 / 25 … |
| `test_update_policy.h` | 674 | tests for the updater's start-up rules (2.1, app/UpdatePolicy.h): the selection holds only under the app it was made with, a pending start, one unclean end is not a … |
| `test_v2.h` | 539 | tests for what 2.0 added to the core: voicings as templates (diatonic everywhere, voices added to a preset voicing), the key-tracked curves, drop voicing and the … |

## `tools/`

| Datei | Zeilen | Kopfkommentar der Datei (Original, gekürzt) |
|--------------|----|-------------------------------|
| `build-docs.sh` | 143 | Builds docs/VioLogic-Dokumentation.pdf from the chapters in docs/dokumentation/. |
| `calibrate.cpp` | 148 | Offline tool: runs the calibration's analysis again on a Profimodus diagnosis folder and prints the changes and findings. |
| `harmonize.cpp` | 729 | Offline tool: plays the harmony voices of a recording with its own sound. |
| `wav2midi.cpp` | 371 | Offline tool: runs a WAV or AIFF recording through the engine and prints the notes. |
