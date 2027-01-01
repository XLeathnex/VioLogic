# Wie man es erweitert {#erweitern}

::: kapitelvorspann
Die Struktur von VioLogic ist darauf angelegt, dass Neues an genau einer Stelle dazukommt. Dieses
Kapitel nennt diese Stellen, die Regeln, die dabei gelten, und drei durchgerechnete Beispiele.
:::

## Wo was hingehört

| Vorhaben | Wo |
|---|---|
| Neue Einstellung, die gespeichert wird | Feld in `vm::Settings` (`core/Types.h`) mit Voreinstellung = altes Verhalten; eine Zeile ans Ende der Tabelle in `core/SettingsText.cpp` mit Bereich und Geltungsbereich (`preset`, `profile` → zusätzlich `core/Profiles.h`, `wiring`). Damit steht sie in Einstellungsdatei, Presets und Diagnose. |
| Regler per MIDI steuerbar | ein Eintrag in `app/Params.cpp`; er erscheint von selbst in der Zuordnungs-Tabelle und in der Statusrückmeldung |
| Neues Bedienelement im Fenster | Den passenden Bereich in `app/Studio.cpp` wählen. Die Filter liegen in `app/TrackingPanel.cpp`, die Effekte in `app/RackPanel.cpp` und `app/AudioPanel.cpp`. Die Live-Anzeige mit der Matrix bleibt darüber stehen. Beschriftung und Hilfetext für beide Sprachen ergänzen. `ViolinMIDI --layout-check` prüft die Anordnung. |
| Andere Erkennung | `core/PitchDetector.cpp`, `core/NoteTracker.cpp`, Tests in `tests/` |
| Was gesendet wird (Tonart, Harmonie, Freeze, MPE) | `core/OutputStage.cpp`; zuerst die Regel im Kopf von `core/OutputStage.h` |
| Neue Stufe zwischen Erkennung und Ausgabe | Mitglied der `Engine`, Aufruf an der richtigen Stelle in `Engine::analyseHop` (Kapitel 4), `prepare`/`reset` weiterreichen |
| Klang der Audio-Harmonie | `core/Harmonizer.cpp`, `core/Curve.h`, `app/CurveEditor.cpp`; ausprobieren mit `violinmidi_harmonize` |
| Harmoniearten, Skalen | `core/Scale.h` – neue Einträge nur **ans Ende** (Indizes stehen in Presets) |
| Externe Chords | `core/Chord.cpp`, `core/ChordTracker.cpp`; Eingang `app/ChordInput.cpp`, Fenster `app/ChordPanel.cpp` |
| Kamera | `app/CameraLogic.cpp` (ohne JUCE, getestet), Bild in `app/CameraTracker_mac.mm`, Fadenkreuz `app/PadHud.cpp` |
| Einmessen | `core/Calibration*.cpp`, Ablauf `app/CalibrationSession.cpp`, Fenster `app/CalibrationWizard.cpp` |
| Neue Live-Anzeige | `app/Widgets.cpp`, gefüttert aus `MainComponent::timerCallback()`; neue Messwerte als Feld in `Engine::Meter` und als Atomic in `AudioHost` |
| Name, Farben, Logo | `app/Brand.h/.cpp`, `assets/Emblem.png`; Stil der Bedienelemente `app/Theme.cpp` |
| Statuszeile | `MainComponent::updateStatus()` |

## Regeln

1. **Audio-Thread:** In `AudioHost::audioDeviceIOCallbackWithContext` und allem, was
   `vm::Engine::process` aufruft, nichts anlegen, nichts sperren, nicht warten, keine Ein-/Ausgabe.
   Speicher in `prepare` für den größten Fall anlegen. Neue Daten zur Anzeige über Atomics, neue
   Datenströme über `SpscRing`.
2. **Abwärtskompatibilität:** Bestehende Einstellungs-Schlüssel nie umbenennen. `kSchema` bleibt
   bei 3 – ältere Versionen schreiben beim Speichern ihr Schema zurück, ein höheres würde nach jedem
   Besuch in einer alten Version erneut umgerechnet. Ändert sich die Bedeutung eines Werts, erkennt
   man alte Daten daran, dass ein Schlüssel fehlt, den erst die neue Version schreibt (Beispiel:
   `migrateHold()` in `core/SettingsText.cpp`), mit Test.
3. **Neue Funktionen starten aus** oder mit dem bisherigen Verhalten; ein Test beweist, dass mit
   ausgeschalteter Funktion dieselben Ereignisse herauskommen (Beispiel: „bleed 2.3: off, no open
   string, profile“).
4. **Namen:** Dateiname, Programmname und Bundle-ID (`ViolinMIDI`, `app.violinmidi.ViolinMIDI`) nie
   ändern; unter dem Konto nie wieder ein Repository `ViolinMIDI` anlegen.
5. **Regeln zuerst:** Für Ausgabestufe, NoteTracker und Updater stehen nummerierte Regeln im
   Kopfkommentar. Neue Regeln bekommen eine neue Nummer und einen Test, der sie nennt.
6. **Messen:** Änderungen an der Erkennung werden über die Einmess-Aufnahmen gemessen
   (`violinmidi_calibrate`, Profimodus-Ordner) und mit Zahlen im CHANGELOG belegt.
7. **Anzeigen** zeichnen nur neu, wenn sich etwas geändert hat, und gar nicht, wenn das Fenster
   verborgen ist.

## Beispiel 1: ein neuer Schalter, der die Erkennung beeinflusst

Angenommen, ein Schalter „Pizzicato-Modus“ soll die Bestätigung bei gezupften Tönen verkürzen.

1. `core/Types.h`: `bool pizzicato = false;` in `Settings` (aus = altes Verhalten).
2. `core/SettingsText.cpp`: `inProfile (flag ("pizzicato", &E::pizzicato))` ans Ende, mit Kommentar
   „since 2.x“ – oder ohne `inProfile`, wenn er zum Klang gehört.
3. `core/NoteTracker.cpp`: in `applySettings` die Bestätigungs-Hops abhängig vom Feld setzen; die
   Regel im Kopfkommentar ergänzen.
4. `tests/`: ein gezupftes Signal (`Synth`, `Timbre`) mit und ohne Schalter; ohne muss Ereignis für
   Ereignis dasselbe herauskommen wie vorher.
5. In `app/Params.cpp` den Eintrag `toggle ("pizzicato", "Pizzicato-Modus", &E::pizzicato)`
   ergänzen. Unter **02 Erkennung** ist der Schalter bei den Spielweisen zu finden.
6. CHANGELOG und README; Messung über die Einmess-Aufnahmen.

## Beispiel 2: eine neue Analyse-Stufe im Hop

Eine neue Stufe wird Mitglied der `Engine` (so in 2.4 der `StringToneEstimator`). In
`Engine::prepare` bekommt sie die Rate und legt ihre Puffer an, in `reset` vergisst sie alles. In
`analyseHop` – oder, wie der Schätzer, direkt danach in `Engine::process` – wird sie dort aufgerufen,
wo ihre Eingaben fertig sind (nach `detector.analyse` für Tonhöhe und Klarheit,
nach `tracker.process` für Noten). Ihre Ergebnisse gehen über `Engine::Meter` zur Anzeige und, falls
die Diagnose sie protokollieren soll, in die Hop-Zeile von `DiagRing` (Größe pro Hop anpassen,
`bytesFor()` und der Test „diagnosis: samples and memory“ ändern sich mit). Ist sie ausgeschaltet,
darf sie keine Rechenzeit kosten (Muster: `BleedGuard`).

## Beispiel 3: ein neues Werkzeug

Ein Kommandozeilen-Werkzeug bekommt eine Datei in `tools/` und ein Ziel in `CMakeLists.txt` neben
`violinmidi_wav` (gegen `violinmidi_core` gelinkt). Es liest WAV-Dateien mit `core/WavFile.h`,
Einstellungen mit `vm::settingsText` und ruft die Engine wie die App. So bleiben Werkzeug und App
deckungsgleich.

## Fallstricke

| Falle | Folge | Abhilfe |
|---|---|---|
| Neue Ereignisart in der Engine, `maxEventsFor` nicht angepasst | Schreiben über die reservierte Kapazität: Allokation im Audio-Thread | Obergrenze erhöhen, Test mit vielen Ereignissen pro Hop |
| Neues Feld ohne Grenzen in `SettingsText` | Fehlerhafte Datei kann unsinnige Werte liefern | Bereich in der Tabelle, Klemmen in `NoteTracker::sanitised`/`Engine::effective` |
| Pitch Bend auf dem Harmonie-Kanal | Akkorde werden mitgebogen (Fehler aus 1.4) | R4e: Harmonie-Kanal nie biegen |
| Index in `kScales`/`kVoicings` eingefügt statt angehängt | alte Presets laden falsche Skalen | nur anhängen |
| Zeit in Samples statt in Hops/Sekunden | anderes Verhalten bei 44,1/48/96 kHz | Konstanten in Sekunden, in `prepare` umrechnen |
| Anzeige liest Engine-Zustand direkt | Datenrennen | nur über `takeMeters()` |
