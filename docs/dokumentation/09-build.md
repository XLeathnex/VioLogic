# Build, Tests, CI und Release {#build}

## Bauen

**Auf dem Mac (App):** CMake ≥ 3.22, Xcode-Kommandozeilenwerkzeuge. JUCE 9.0.6 wird beim ersten
Konfigurieren geladen.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build -j2
open build/app/ViolinMIDI_artefacts/Release/ViolinMIDI.app
```

**Nur Kern, Tests und Werkzeuge (auch Linux):**

```
cmake -S . -B build -DVIOLINMIDI_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
./build/violinmidi_tests                    # alle Gruppen
./build/violinmidi_tests --only "bleed"     # nur Gruppen, deren Name das enthält
./build/violinmidi_tests --long --verbose   # dazu die langen End-to-End-Läufe, mit Details
```

Der Kern wird mit `-Wall -Wextra` übersetzt, die App mit den empfohlenen Warnungen von JUCE;
`core/Calibration.h` vermerkt ausdrücklich, dass der Einmess-Code unter den strengen Flags der App
warnungsfrei übersetzt. Mindestziel ist macOS 11.0, die App ist ein Universal Binary.

## Die Tests

`violinmidi_tests` ist ein eigener, kleiner Harness ohne Test-Framework
(`tests/test_main.cpp`, `tests/Harness.h`): eine Tabelle `kTests` mit Name und Funktion, `check()`
zählt Fehler pro Gruppe, am Ende „N test group(s) run, M failed“. In Version 3.1 laufen **263 Testgruppen**
im Kern. CTest prüft zusätzlich Protokoll und Publisher.

**Prinzip:** Jeder Test erzeugt ein geigenähnliches Signal mit bekannter Tonhöhe
(`tests/Synth.h`: ein einfaches Modell einer gestrichenen oder gezupften Saite mit Bogenrauschen,
Vibrato, Anschlag, Ausklang, mehreren Saiten), schickt es durch die Engine genau wie die App und
prüft die MIDI-Ereignisse, die herauskommen (`tests/Harness.h` dekodiert sie zu Noten mit Anfang,
Ende, Tonhöhe, Bend). Viele Tests prüfen zusätzlich den Harmonizer-Ausgang (Knackser als
Sprünge in der zweiten Ableitung, Pegel, Tonhöhe der Stimmen).

| Datei | Prüft |
|---|---|
| `test_main.cpp` (Grundgruppen) | Erkennung über den Tonumfang, Latenz, Legato, Neuanschlag, Vibrato, Bend-Modi, Dynamik, Schwellen |
| `test_tracker2/3.h`, `test_detect22.h` | Wächter, D1–D5, Oktavfälle |
| `test_stage*.h`, `test_chordstage.h` | Ausgabestufe R0–R9 und R11–R12 |
| `test_chord.h`, `test_chordfreeze23.h` | Akkord-Erkennung, Kontext, Freeze-Taster |
| `test_harmonizer*.h`, `test_audio23*.h` | Harmonizer, Schleifen, Knackser, Ganz sicher, Ringing Hold |
| `test_bleed23.h`, `test_bleed24.h` | Leersaiten-Dämpfung (2.4: eingemessene Saiten, Stärke, Fenster, lange gehaltener Ton über klingender Saite, Re-Trigger, Summenfrequenz, Diagnose-Werte) |
| `test_update31.h`, `test_chords31.h`, `test_freeze31.h` | Alte Presets, Rumpelsperre, getrennte Akkordkanäle und Offsets, Phasenschutz und unabhängiges Freeze |
| `test_audio26.h`, `test_hall26.h` | Offene Saiten, Krächz-Filter, Hall, Crazy-Grains und Lautstärke der Begleitung |
| `test_mpe26.h`, `test_smart26.h` | Lower Zone, Ausdruck je Stimme, Akkordwahl und Stimmführung |
| `test_24s.h`, `test_24t.h` | 2.4: Auto-Scale (Skalen, Modulation, Lock, R5e, Engine, Einstellungen, Kosten); Intonationsmessung (Vibrato, Tonwechsel, rein, Kammerton, Engine, Kosten) |
| `test_24e.h` | 2.4: Fingerabdruck-Fenster, Ausklingzeit aus der Steigung, Einmessen der leeren Saiten und Fingerabdrücke, Saite und Lage; Piezo-EQ (Bänder, wandernder Index, Engine ohne MIDI-Änderung); Saitendaten in Dateien und Geigen-Preset, je absoluter Saite |
| `test_calibration*.h`, `test_profiles.h`, `test_settings21.h` | Einmessen, Profile, Einstellungs-Text |
| `test_camera.h`, `test_marker.h`, `test_bow.h`, `test_bowcue.h` | Kamera-Logik (JUCE-frei) |
| `test_update_policy.h`, `test_ui.h` | Updater-Regeln, Fensteraufteilung, Ausgangs-Routing |
| `test_feedback.h`, `test_midiout22.h` | Statusrückmeldung, MIDI-Schalter |
| `test_diag23.h` | Diagnose: Ring, Zeitachse, Export und Wiedergabe |
| `test_perf22.h` | Blockkorrelationen, übersprungene Analysen |
| `test_integration22.h`, `test_v2.h` | Ende-zu-Ende: MIDI und Audio deckungsgleich |

::: warum
**Warum synthetische Signale und kein Korpus echter Aufnahmen in den Tests?** Synthetische Töne
haben eine *bekannte* Wahrheit (Tonhöhe, Anfang, Ende), sind klein und laufen deterministisch auf
jeder Plattform. Echte Aufnahmen werden ergänzend über das Einmessen (Profimodus-Ordner,
`violinmidi_calibrate`) und die Diagnose-Exporte (`violinmidi_wav`) ausgewertet – so entstehen die
Messzahlen des CHANGELOG. Die Aufnahmen selbst liegen nicht im Repository.
:::

## Werkzeuge

| Werkzeug | Aufruf | Zweck |
|---|---|---|
| `violinmidi_wav` | `violinmidi_wav aufnahme.wav [--settings datei.txt] [--mode continuous\|smoothed\|quantized] [--range N] [--lowest N] [--gate dB] [--gain dB] [--response fast\|normal\|safe\|certain] [--trace datei.csv]` | Aufnahme durch die Erkennung, Notenliste, Trace pro Hop |
| `violinmidi_harmonize` | `violinmidi_harmonize in.wav out.wav [--settings …] [--voicing N] [--key ROOT] [--scale N] [--body 0..1] [--ensemble] [--spread] [--hicut Hz] [--nodrop] [--gain dB] [--drykill] [--coupling] [--chromatic] [--harmony dB] [--start s] [--length s] [--report]` | Aufnahme durch den Audio-Harmonizer, WAV und Bericht (Knackser, Pegel) |
| `violinmidi_calibrate` | `violinmidi_calibrate <Profimodus-Ordner>` | Einmessen erneut auswerten (nach einer Programmänderung) |
| `tools/build-docs.sh` | `tools/build-docs.sh [ausgabe.pdf]` | diese Dokumentation als PDF |

Die App selbst kennt Schalter für die CI und die Fehlersuche: `--selftest`, `--layout-check`,
`--demo`, `--no-audio`, `--show-settings`, `--render-icon`, `--list-versions`,
`--fetch-version X --to f.zip`, `--install-zip [--select]`, `--switch-to-zip [--cancel-at]`,
`--select-version`, `--write-version-to`, `--test-abort-start`.

## CI: `.github/workflows/build.yml`

Ein Job auf `macos-15`, bei jedem Push und von Hand (`workflow_dispatch` mit „Release“-Häkchen):

```{=html}
<figure>
<svg viewBox="0 0 680 120" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="9">
  <defs><marker id="pf9" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#47494e"/></marker></defs>
  <g>
  <rect x="5" y="20" width="80" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="45" y="38" text-anchor="middle" font-weight="600">Universal</text><text x="45" y="52" text-anchor="middle">bauen</text>
  <rect x="100" y="20" width="80" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="140" y="38" text-anchor="middle" font-weight="600">Tests</text><text x="140" y="52" text-anchor="middle">arm64 + Rosetta</text>
  <rect x="195" y="20" width="80" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="235" y="38" text-anchor="middle" font-weight="600">Bundle</text><text x="235" y="52" text-anchor="middle">plist, Frameworks</text>
  <rect x="290" y="20" width="80" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="330" y="38" text-anchor="middle" font-weight="600">--selftest</text><text x="330" y="52" text-anchor="middle">Engine, MIDI-Port</text>
  <rect x="385" y="20" width="80" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="425" y="38" text-anchor="middle" font-weight="600">Updater</text><text x="425" y="52" text-anchor="middle">update-test.sh</text>
  <rect x="480" y="20" width="80" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="520" y="38" text-anchor="middle" font-weight="600">Signieren</text><text x="520" y="52" text-anchor="middle">ad hoc, Zip</text>
  <rect x="575" y="20" width="100" height="44" rx="5" fill="#fff" stroke="#d2224a" stroke-width="1.4"/><text x="625" y="38" text-anchor="middle" font-weight="600">Release</text><text x="625" y="52" text-anchor="middle">Tag v* / Häkchen</text>
  <line x1="85" y1="42" x2="98" y2="42" stroke="#47494e" marker-end="url(#pf9)"/><line x1="180" y1="42" x2="193" y2="42" stroke="#47494e" marker-end="url(#pf9)"/><line x1="275" y1="42" x2="288" y2="42" stroke="#47494e" marker-end="url(#pf9)"/><line x1="370" y1="42" x2="383" y2="42" stroke="#47494e" marker-end="url(#pf9)"/><line x1="465" y1="42" x2="478" y2="42" stroke="#47494e" marker-end="url(#pf9)"/><line x1="560" y1="42" x2="573" y2="42" stroke="#47494e" marker-end="url(#pf9)"/>
  </g>
  <text x="385" y="86" fill="#5d626b">nur von Hand: Updater gegen die veröffentlichten Versionen, Installationsskript</text>
  <text x="5" y="106" fill="#5d626b">Eine Stufe, die fehlschlägt, hält alles danach an: nie eine Release ohne grüne Tests.</text>
</svg>
<figcaption><b>Abbildung 9.1</b> – Die Stufen der CI.</figcaption>
</figure>
```

1. **Konfigurieren und bauen** als Universal Binary.
2. **Kern-Tests** zweimal: nativ auf Apple Silicon und als Intel-Code über Rosetta – damit auch der
   SSE2-Pfad des Detectors geprüft ist.
3. **Bundle prüfen:** Info.plist (Namen, ID, Version, Mindest-macOS, Nutzungstexte für Kamera und
   Mikrofon, `NSAppSleepDisabled`), verlinkte Frameworks (Vision, AVFoundation).
4. **Selbsttest der App** (`--selftest`): Engine und virtueller MIDI-Port auf dem echten macOS.
5. **Update-Mechanismus** (`.github/scripts/update-test.sh`): installiert, wechselt Versionen,
   simuliert abgebrochene Starts und prüft, dass nie auf eine ältere Version zurückgefallen wird –
   ohne Netz, mit Kopien des Builds unter anderen Versionsnummern.
6. Nur bei Start von Hand: der Updater gegen die **veröffentlichten** Versionen und das
   Installationsskript gegen die veröffentlichte Version.
7. **Ad-hoc-Signatur** und Zip.
8. **Release** bei einem Tag `v*` oder beim Start von Hand mit „Release“ (nur auf `main`, nie über
   eine schon veröffentlichte Version): Die Release-Notizen sind der Abschnitt der Version aus
   `CHANGELOG.md`; `versions.json` wird mit hochgeladen.

`pages.yml` veröffentlicht die Website aus `site/` auf GitHub Pages.

::: hinweis
**Es gibt keinen Linux-Job.** Die Kern-Tests laufen in der CI nur auf macOS. Lokal lassen sich Kern,
Tests und Werkzeuge auch auf Linux bauen (so wurde diese Dokumentation geprüft); ein zusätzlicher
Linux-Job wäre billig und würde Compiler-Unterschiede früh zeigen.
:::

## Installation und Release-Ablauf

- **`install.sh`**: Installation per `curl … | bash`-Einzeiler. Lädt die neueste Release (darin
  `ViolinMIDI.app`, der Name für den Updater älterer Versionen), entpackt in ein Staging-Verzeichnis
  und tauscht dann in einem Schritt als `VioLogic.app` im Programme-Ordner; entfernt eine alte
  `ViolinMIDI.app` (bis 1.1) oder `Archet.app` (1.2–1.5); setzt die Versionsauswahl zurück (`--select-version none`).
  `VIOLINMIDI_NO_OPEN` unterdrückt das Öffnen danach (für die CI).
- **Versionsnummer** steht an genau einer Stelle: `project(ViolinMIDI VERSION 3.1.0)` in
  `CMakeLists.txt`; App, Info.plist und diese Dokumentation lesen sie von dort.
- **Ablauf einer Release:** Version erhöhen, CHANGELOG-Abschnitt schreiben (er wird zu den
  Release-Notizen und erscheint in der App), README anpassen, auf `main` bringen, Tag `vX.Y.Z` oder
  Start von Hand mit „Release“.

## Die Website

`site/` ist eine statische Seite (eine HTML-Datei, Stylesheet, eigene Schriften und Bilder) mit
Download-Knopf und Installationsbefehl. Sie wird von `pages.yml` bei Änderungen veröffentlicht.


### MIDI-Monitor prüfen

`ViolinMIDI --no-audio --show-midi-monitor` öffnet den neuen Reiter für die Layoutprüfung.
Die Kerntests mit `--only "MIDI TX monitor"` prüfen Sitzung, Zuordnung der Ereignisse,
Ausblenden des VMP-Kontexts und Verhalten bei voller Anzeige. Für einen Gerätetest im
VMP-Reiter den Ausgang einschalten, zum Monitor wechseln und eine Geige über beide Ausgänge
getrennt beobachten. Die Anzeige ersetzt keinen Empfangstest in MainStage, Logic oder
VirtualLogic.
