# VioLogic – Hinweise für Coding-Agenten

Diese Datei ist der Einstieg für jeden Agenten, der an diesem Repository weiterarbeitet. Die
ausführliche Programm- und Architekturdokumentation steht in `docs/dokumentation/` (als PDF:
`docs/VioLogic-Dokumentation.pdf`). Vor einer Änderung an einem Bereich das passende Kapitel lesen;
`docs/dokumentation/10-erweitern.md` sagt, wo was hingehört und welche Regeln gelten.

## Worum es geht

VioLogic ist eine macOS-App (JUCE 9.0.6, C++17) für einen Geiger mit einem Piezo-Tonabnehmer: Sie
erkennt die Tonhöhe der Geige in Echtzeit und macht daraus MIDI (Noten, Pitch-Bend, Dynamik,
Harmoniestimmen) und auf Wunsch einen Audio-Harmonizer. Dazu kommen Akkorde von einem externen
Keyboard, Auto-Scale, eine Intonationsanzeige, Kamera-Steuerung, ein automatisches Einmessen,
Presets, ein eingebauter Updater und eine Diagnose-Aufnahme.

- **Stand:** Version 2.4.0 (`project(ViolinMIDI VERSION …)` in `CMakeLists.txt`), `main` ist der
  aktuelle Stand.
- **Rollen:** Der Nutzer (Auftraggeber dieses Repos) gibt die Aufträge. Der Geiger testet die App
  und schickt seine Wünsche meist als PDF-Spezifikation; Rückmeldungen von ihm reicht der Nutzer
  weiter. Einmess- und Diagnose-Aufnahmen kommen als ZIP vom Nutzer; sie liegen nicht im Repository.

## Verbindliche Regeln

1. **Sprache:** Mit dem Nutzer auf Deutsch sprechen, kurz und klar. Fragen im Chat beantworten,
   nicht im Code. CHANGELOG, README, Doku und alle Texte der App sind Deutsch; Code-Kommentare und
   Commit-Nachrichten Englisch.
2. **Direkt bauen:** Ein Update direkt aus der Spezifikation bauen, in kleinen Schritten, ohne lange
   Planungs- oder Review-Phasen. Vorher ehrlich sagen, wie lange es dauert; ein großes Update soll
   etwa 3 Stunden brauchen. Wird es deutlich mehr, das vorher sagen und eine kleinere erste Version
   anbieten.
3. **Ehrlich berichten:** Gemessene Zahlen statt Versprechen. Was nicht wirkt oder nur teilweise
   wirkt, klar sagen (auch im CHANGELOG). Abweichungen von der Spezifikation des Geigers ausdrücklich
   nennen, damit der Nutzer sie weitergeben kann.
4. **Keine Tags, keine Releases anlegen.** Das Release startet der Nutzer selbst
   (GitHub Actions → „Build VioLogic for macOS“ → Run workflow mit „release“ auf `main`).
5. **`main`:** Arbeiten auf einem eigenen Branch. Ist ein Update fertig und die Mac-CI darauf grün,
   darf `main` per Fast-Forward auf genau diesen Commit gesetzt werden (stehende Erlaubnis des
   Nutzers: „wenn's fertig ist, dann merge“). Kein Force-Push auf `main`.
6. **Name:** Die App heißt VioLogic, aber Bundle-ID, Programmdatei und CMake-Projekt bleiben
   `ViolinMIDI` (sonst verlieren Nutzer Einstellungen und der Updater findet die App nicht).
7. **Abwärtskompatibel:** Einstellungen, Presets und Geigen-Presets älterer Versionen müssen ohne
   Umstellung laden. Neue Funktionen starten aus oder mit dem bisherigen Verhalten; ein Test zeigt,
   dass mit ausgeschalteter Funktion dieselben MIDI-Ereignisse herauskommen. Details:
   `docs/dokumentation/10-erweitern.md` („Regeln“).
8. **Echtzeit zuerst:** Im Audio-Thread (`AudioHost::audioDeviceIOCallbackWithContext` und alles
   unter `vm::Engine::process`) nichts anlegen, nichts sperren, nicht warten. Ausgeschaltete
   Funktionen kosten keine Rechenzeit.
9. **Keine Namen von KI-Werkzeugen oder Modellen** in Code, Doku oder Oberfläche (Ausnahme siehe
   „Offene Punkte“).
10. **Kein natives macOS-Vollbild.** Es gab auf dem Mac des Geigers zweimal einen schwarzen
    Bildschirm (2.1.0, 2.1.1). Das Vollbild skaliert das Fenster auf die Arbeitsfläche; nicht ohne
    Test auf einem echten Mac zurückwechseln.

## Bauen und testen

Kern, Tests und Werkzeuge (auch unter Linux):

```
cmake -S . -B build -DVIOLINMIDI_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build -j8
./build/violinmidi_tests                    # alle Gruppen, Ende: "N test group(s) run, 0 failed"
./build/violinmidi_tests --only "bleed"     # nur Gruppen, deren Name das enthält
./build/violinmidi_tests --long --verbose   # mit den langen End-to-End-Läufen und Details
```

Die App (macOS; unter Linux geht es mit den JUCE-Abhängigkeiten auch, für Selbsttest und
Bildschirmfotos unter Xvfb). Die Pfade unten sind die unter Linux; auf dem Mac liegt das Programm in
`build/app/ViolinMIDI_artefacts/Release/ViolinMIDI.app/Contents/MacOS/ViolinMIDI`:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j8
build/app/ViolinMIDI_artefacts/Release/ViolinMIDI --selftest
build/app/ViolinMIDI_artefacts/Release/ViolinMIDI --layout-check
build/app/ViolinMIDI_artefacts/Release/ViolinMIDI --demo        # Demo-Daten für Bildschirmfotos
```

- Neue Tests: eine Funktion in einer `tests/test_*.h` und ein Eintrag in der Tabelle `kTests` in
  `tests/test_main.cpp`. Ein neuer Test soll auf dem alten Code fehlschlagen.
- Werkzeuge für echte Aufnahmen: `violinmidi_wav` (Aufnahme → MIDI-Notenliste, mit
  `--settings datei.txt`), `violinmidi_harmonize` (Aufnahme → Harmonizer-WAV mit Knackser-Bericht),
  `violinmidi_calibrate <Profimodus-Ordner>` (Einmessen neu auswerten). Aufrufe:
  `docs/dokumentation/09-build.md`.
- **Vergleich vor jedem Update:** die Einmess-Aufnahmen des Geigers mit der vorigen und der neuen
  Version durch `violinmidi_wav` schicken (Werkseinstellungen und die Einstellungen des Geigers) und
  die Unterschiede sowie die Zahl der Fehltöne im CHANGELOG nennen. Bei 2.4.0: Werkseinstellungen
  in allen 46 Aufnahmen byte-gleich mit 2.3.1, 41 Fehltöne wie in 2.3.1.

## CI und Release

- `.github/workflows/build.yml` baut auf `macos-15` ein Universal Binary, lässt die Kerntests
  (auch unter Rosetta), den Selbsttest der App und die Update-Prüfungen laufen und packt die App.
  Von Hand starten: Actions → „Build VioLogic for macOS“ → Run workflow auf dem Branch, „release“
  aus. Vor einem Fast-Forward von `main` muss dieser Lauf auf genau dem Commit grün sein.
- Das Release (Option „release“, nur auf `main`) legt Tag und GitHub-Release an und hängt die App
  an. Das macht nur der Nutzer.
- `pages.yml` veröffentlicht die Webseite aus `site/`.

## Ablauf eines Updates

1. Spezifikation lesen (PDF vom Nutzer), Fragen im Chat klären, Zeitschätzung nennen.
2. Bauen, mit Tests für jede neue Funktion; Einstellungen mit Voreinstellung = altes Verhalten.
3. Version in `CMakeLists.txt` erhöhen; `CHANGELOG.md` (neuer Abschnitt oben, Deutsch, mit
   ehrlichen Messzahlen) und `README.md` anpassen.
4. Doku in `docs/dokumentation/` nachziehen (für eine neue Version ein Kapitel wie
   `08-version-2-4.md`, Testzahlen in Kapitel 2, 8 und 9, Zeilenzahlen in `12-anhang-dateien.md`)
   und das PDF bauen: `DOC_DATE=TT.MM.JJJJ tools/build-docs.sh`.
5. Alle Kerntests, Selbsttest und `--layout-check` der App, MIDI-Vergleich mit den Aufnahmen.
6. Push auf den Arbeits-Branch, Mac-CI starten, bei Grün `main` per Fast-Forward setzen.
7. Dem Nutzer auf Deutsch berichten: was drin ist, was gemessen wurde, Grenzen, was der Geiger
   testen soll. Das Release startet er selbst.

## Wo was liegt

- `core/` – Engine ohne JUCE: Tonhöhe (`PitchDetector`), Noten (`NoteTracker`), Leersaiten-Dämpfung
  (`BleedGuard`), Ausgabe-Regeln (`OutputStage`, Kopfkommentar zuerst lesen), Harmonizer, Akkorde,
  Auto-Scale, Intonation, Einmessen (`Calibration*`), Piezo-EQ, Saite/Lage (`StringTone`),
  Einstellungen (`Types.h`, `SettingsText.cpp`), Geigen-Presets (`Profiles`), Diagnose (`DiagRing`).
- `app/` – JUCE-Oberfläche, Audio/MIDI (`AudioHost`), MIDI-Parameter (`Params.cpp`), Presets,
  Updater, Kamera, Einmess-Assistent, Selbsttest und Layout-Prüfung.
- `tests/` – eigener kleiner Test-Harness mit synthetischen Geigensignalen (`Synth.h`, `Harness.h`).
- `tools/` – die Kommandozeilen-Werkzeuge und der Doku-Bau.
- `docs/spec-2.1.md` – verbindliche Festlegungen der Version 2.1.
- `site/` – Webseite, `assets/` – Logo, Icon, Splash, `install.sh` – Installation aus dem Terminal.

Ein paar Stolpersteine:
- **Zwei Preset-Ebenen:** Geigen-Preset (alles, was zur Geige gehört, auch die Einmess-Werte) und
  Sound-Preset (musikalische Einstellungen). Neue Einstellungen in `core/SettingsText.cpp` dem
  richtigen Geltungsbereich zuordnen.
- **Saitendaten** (`stringCal`, `stringTone`) sind je absoluter Saite gespeichert: Index 0 = B♭1 …
  6 = E5; ein Instrument mit n Saiten nutzt die Indizes 7−n … 6.
- **Skalen und Voicings** nur ans Ende der Tabellen anhängen; ihre Indizes stehen in Presets.
- **Diagnose:** Eine Zeile im Hop-Ring (`HopRow` in `core/DiagRing.h`) darf höchstens 72 Byte
  haben und ist voll; neue Werte brauchen einen anderen Platz.
- Die Oberfläche hat sechs volle Spalten; Neues kommt in ein eigenes Fenster oder hinter „…“.

## Offene Punkte (Stand 2.4.0)

- **Abklingfenster der Leersaiten-Dämpfung:** Der Regler ändert derzeit nichts Hörbares (100 und
  2500 ms ergeben gleiches MIDI). Begrenzt man die Dämpfung wirklich, fällt ein lang gehaltener Ton
  über einer langsam ausklingenden leeren Saite in die Unteroktave. Entscheidung des Geigers offen.
- **Summenfrequenz:** Die Prüfung ist eingebaut, übernimmt aber praktisch nie (der Piezo erzeugt
  kaum Summentöne).
- **Auto-Scale** und die **Intonationsanzeige** sind nur synthetisch und mit Aufnahmen geprüft; die
  Rückmeldung des Geigers vom Live-Spiel steht aus.
- **„Claude“ in Texten der App:** Einmess-Assistent, Einmess-Bericht, README und CHANGELOG sagen,
  der Diagnose-/Profimodus-Ordner sei zum Weitergeben „an Claude“ (so in der Spezifikation 2.1
  festgelegt: `app/CalibrationWizard.cpp`, `app/MainComponent.cpp`, `core/CalibrationReport.cpp`,
  `README.md`). Nach dem Wechsel des Werkzeugs neutral formulieren (etwa „zum Weitergeben für das
  nächste Update“), aber erst nach Rücksprache mit dem Nutzer.

## Git-Identität

Bei Arbeit für den Repository-Inhaber vor dem ersten Commit eines neuen Checkouts
mit `gh api user --jq .login` das aktive Konto prüfen. Für **XLeathnex** einmal
`tools/owner-identity.sh --install` ausführen. Das richtet ausschließlich im
aktuellen Checkout den Namen, die GitHub-No-Reply-Adresse und Prüfungen vor Commit
und Push ein. Bei abweichendem Konto oder vorhandenen eigenen Hooks die Ursache
klären. Fremde Beiträge behalten ihre eigene Autorenschaft. Andere Mitwirkende
verwenden ihre persönlichen Git-Einstellungen.
