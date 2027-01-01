# Architektur {#architektur}

::: kapitelvorspann
VioLogic besteht aus zwei klar getrennten Teilen: einem **Kern** (`core/`) in reinem C++17 ohne jede
Abhängigkeit, der die gesamte Signalverarbeitung und Entscheidungslogik enthält, und einer **App**
(`app/`) auf JUCE, die Audio-Interface, MIDI-Ports, Fenster, Kamera, Dateien und Updates beisteuert.
Dieses Kapitel beschreibt die Verzeichnisse, die Build-Ziele, die zentralen Datentypen und die
Beziehungen der Module untereinander.
:::

## Verzeichnisse und Build-Ziele

```
VioLogic/
├── CMakeLists.txt        Projekt ViolinMIDI, VERSION 2.7.0, Optionen, Ziele core/tests/tools
├── core/                 Bibliothek violinmidi_core: Signalverarbeitung und Logik, ohne Abhängigkeiten
├── app/                  JUCE-App ViolinMIDI.app: Audio, MIDI, Fenster, Kamera, Updater
├── tests/                violinmidi_tests: eigener Test-Harness, synthetische Geigensignale
├── tools/                wav2midi.cpp, harmonize.cpp, calibrate.cpp, build-docs.sh
├── assets/               AppIcon.png, Emblem.png, splash/ (30 Bilder der Start-Animation), github/
├── site/                 die Website (GitHub Pages): index.html, style.css, Schriften, Bilder
├── docs/                 diese Dokumentation (Quellen in docs/dokumentation/)
├── install.sh            Installation per curl-Einzeiler
├── versions.json         die Liste der veröffentlichten Versionen (wird mit jedem Release hochgeladen)
└── .github/              workflows/build.yml (Build, Tests, Release), pages.yml, scripts/update-test.sh
```

| CMake-Ziel | Art | Inhalt | Option |
|---|---|---|---|
| `violinmidi_core` | statische Bibliothek | alle `core/*.cpp`, C++17, Namensraum `vm` | immer |
| `violinmidi_tests` | Programm | `tests/test_main.cpp` mit allen `tests/test_*.h`, dazu die JUCE-freien App-Teile `CameraLogic`, `CameraMarker`, `CameraBow`, `UpdatePolicy`, `WindowLayout`, `OutputRouting` | `VIOLINMIDI_BUILD_TESTS` (an) |
| `violinmidi_wav` | Programm | `tools/wav2midi.cpp`: WAV-Datei durch die Engine, MIDI-Ereignisse und Trace als Text/CSV | mit Tests |
| `violinmidi_harmonize` | Programm | `tools/harmonize.cpp`: WAV durch den Audio-Harmonizer, schreibt WAV und einen Bericht (Knackser, Pegel) | mit Tests |
| `violinmidi_calibrate` | Programm | `tools/calibrate.cpp`: wertet einen Profimodus-Ordner des Einmessens erneut aus | mit Tests |
| `ViolinMIDI` | macOS-App (JUCE `juce_add_gui_app`) | `app/*` plus Binärdaten `VioLogicAssets` (Emblem, Splash) | `VIOLINMIDI_BUILD_APP` (an) |

JUCE 9.0.6 wird von CMake per `FetchContent` geholt; ohne `VIOLINMIDI_BUILD_APP` braucht der Build
nur einen C++17-Compiler. So lassen sich Kern, Tests und Werkzeuge auch auf Linux bauen und prüfen:

```
cmake -S . -B build -DVIOLINMIDI_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
./build/violinmidi_tests          # „274 test group(s) run, 0 failed“ (Stand 01.01.2027)
```

::: warum
Die Trennung in einen abhängigkeitsfreien Kern und eine JUCE-App ist die wichtigste
Strukturentscheidung des Projekts (README, Abschnitt „Aufbau“). Sie bewirkt dreierlei:
(1) Die gesamte Erkennung ist **ohne Audio-Hardware testbar** – die Tests füttern die Engine mit
synthetischen oder aufgenommenen Signalen und prüfen die MIDI-Ereignisse Sample für Sample.
(2) **Dieselbe Engine** läuft in der App, in den Kommandozeilen-Werkzeugen und im Einmessen
(das seine Aufnahmen offline durch die Engine spielt). Was die Werkzeuge an einer WAV-Datei zeigen,
macht die App live genauso. (3) Der Kern kann keine verbotenen Dinge im Audio-Thread tun, weil er
weder Locks noch Dateien noch Fenster kennt; die Echtzeit-Regeln (Kapitel 3) lassen sich an einem
Ort prüfen.
:::

## Die zentralen Datentypen

Alle gemeinsamen Typen stehen in `core/Types.h`. Drei davon tragen das ganze Programm:

### `vm::Settings` – die Einstellungen als Wert

`Settings` ist eine schlichte Struktur mit Voreinstellungen (rund 120 Felder): Tonhöhen-Modus
(`bendMode`), Dynamik, Ansprache (`response`), Pegelschwellen (`gateDb`, `gateOffDb`), Tonumfang,
Kammerton, MIDI-Kanal, die Wächter (Oktave, Sprung, Brücke), Tonart und Filter, Harmonie, Voicings,
Harmonizer (inklusive drei Kurven vom Typ `Curve`), Double-String, Leersaiten-Dämpfung, MPE,
die MIDI-Schalter und die Freezes. Seit 2.4 kommen die Saitendaten des Einmessens (`stringCal[7]`,
`stringTone[7][2]`), die Parameter der Leersaiten-Unterdrückung, des Piezo-EQ und von Auto-Scale
dazu.

Die Engine bekommt die Einstellungen **als Kopie** (`Engine::setSettings`, im Audio-Thread über
`AudioHost`, siehe Kapitel 3). Es gibt keine Getter/Setter, keine Beobachter und keine Zeiger auf
gemeinsame Einstellungen. Jede Funktion, die Einstellungen braucht, bekommt sie als
`const Settings&` übergeben oder hält eine eigene Kopie.

::: warum
Ein Wert statt eines geteilten Objekts beseitigt eine ganze Klasse von Fehlern: Der Audio-Thread kann
nie eine halb geänderte Einstellung lesen, und jede Komponente sieht während eines Hops einen
konsistenten Stand. Die Kosten – eine Kopie von etwa 1 kB pro Audioblock und einige Kopien pro Hop
(`Engine::effective`, `NoteTracker::sanitised`) – sind gegenüber der Analyse vernachlässigbar.
:::

Die Grenzen jedes Feldes stehen an genau einer Stelle: in `core/SettingsText.cpp` (eine Tabelle mit
Schlüssel, Bereich und Geltungsbereich *Preset*, *Profil* oder *Verkabelung*), und die Engine klemmt
zusätzlich alles, was sie liest (`NoteTracker::sanitised`, `Engine::effective`). Eine fehlerhafte
Einstellungsdatei kann deshalb nie zu einem Absturz oder NaN führen.

### `vm::MidiEvent` – was herauskommt

```cpp
struct MidiEvent {
    uint8_t data[3];          // Status, Daten 1, Daten 2
    uint8_t size = 3;         // Anzahl gültiger Bytes
    int     sampleOffset = 0; // Position im Eingangsblock
};
```

Die Engine schreibt ihre Ausgabe in einen vom Aufrufer bereitgestellten
`std::vector<MidiEvent>`, dessen Kapazität vorher mit `Engine::maxEventsFor(n)` reserviert wurde.
Weil `process` nie über diese Kapazität hinaus schreibt, gibt es im Audio-Thread keine Allokation.

### `Engine::Meter` und `Harmonizer::Frame` – was die anderen sehen

Für die Anzeige liefert die Engine nach jedem Hop einen Datensatz `Engine::Meter`: Pegel, Klarheit,
erkannte Tonhöhe (`pitch`, als gebrochene MIDI-Note), die an das Instrument gesendete Tonhöhe
(`outputPitch`), die klingende Note, die Harmonie-Noten (`triad[]`), der eingefrorene Ton, der
Akkord der externen Akkorde, der zweite Ton (Double-String), die Stimmen des Audio-Harmonizers und
seit 2.3 die Ebenen der Zeitleiste: `midiOut`, `audioOut` und `silentWhy` (warum trotz Pegel nichts
gesendet wird, `enum class Silent`). Seit 2.4 kommen dazu die Protokollwerte der
Leersaiten-Unterdrückung (`bleedDecay`, `bleedOpenHz`, `bleedSumHz`, `bleedTargetHz`,
`bleedTargetOk`), die Tonart von Auto-Scale (`autoRoot`, `autoMode`, `autoConfidence`, `autoLocked`,
`autoNotes`), die gepackte Intonationsmessung (`tune`, ein `uint64_t`) und die geschätzte Saite und
Lage (`toneOpen`, `tonePosition`, `toneIndex`, `toneSpectral`). In der App wandern diese Werte über Atomics zum Message-Thread
(`AudioHost::takeMeters`, Kapitel 3).

Für den Harmonizer gibt es eine zweite Struktur, `Harmonizer::Frame`: ob die Geige klingt und mit
welcher Periode (`periodSamples`), die Abstände der Stimmen in Halbtönen (`semitones[]`), ein
Zähler der Anschläge (`attack`), `revoice` (der Akkord hat sich bewegt, nicht die Melodie),
`frozen`, `root` (Grundton in Harmonien), seit 2.3 `trackPeriod`, `refreeze` und `mute`. Die Engine
setzt diesen Rahmen einmal pro Hop (`Engine::updateHarmonizerFrame`); der Harmonizer liest ihn an
der nächsten Hop-Grenze.

## Die Module des Kerns

```{=html}
<figure>
<svg viewBox="0 0 680 460" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="10.5">
  <defs><marker id="pf2" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#47494e"/></marker></defs>
  <rect x="6" y="6" width="668" height="448" rx="8" fill="none" stroke="#d6d9de"/>
  <text x="18" y="24" font-weight="700" fill="#d2224a">core/ (violinmidi_core)</text>
  <rect x="250" y="36" width="180" height="44" rx="6" fill="#fff" stroke="#d2224a" stroke-width="1.6"/>
  <text x="340" y="55" text-anchor="middle" font-weight="700">Engine</text>
  <text x="340" y="70" text-anchor="middle" font-size="9" fill="#5d626b">Filter, Hops, Reihenfolge, Messwerte</text>
  <g font-size="10">
  <rect x="20" y="110" width="140" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="90" y="127" text-anchor="middle" font-weight="600">PitchDetector</text><text x="90" y="141" text-anchor="middle" font-size="8.5" fill="#5d626b">NSDF, Leersaiten, SIMD</text>
  <rect x="180" y="110" width="140" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="250" y="127" text-anchor="middle" font-weight="600">NoteTracker</text><text x="250" y="141" text-anchor="middle" font-size="8.5" fill="#5d626b">B1–B7, D1–D5, C1–C3</text>
  <rect x="340" y="110" width="140" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="410" y="127" text-anchor="middle" font-weight="600">OutputStage</text><text x="410" y="141" text-anchor="middle" font-size="8.5" fill="#5d626b">R0–R10</text>
  <rect x="500" y="110" width="160" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="580" y="127" text-anchor="middle" font-weight="600">Harmonizer</text><text x="580" y="141" text-anchor="middle" font-size="8.5" fill="#5d626b">TD-PSOLA, Ensemble, Limiter</text>
  <rect x="20" y="180" width="140" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="90" y="197" text-anchor="middle" font-weight="600">BleedGuard</text><text x="90" y="211" text-anchor="middle" font-size="8.5" fill="#5d626b">Leersaiten-Dämpfung</text>
  <rect x="180" y="180" width="140" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="250" y="197" text-anchor="middle" font-weight="600">DoubleString</text><text x="250" y="211" text-anchor="middle" font-size="8.5" fill="#5d626b">FFT, zweiter Ton (Beta)</text>
  <rect x="340" y="180" width="140" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="410" y="197" text-anchor="middle" font-weight="600">Scale.h · Chord</text><text x="410" y="211" text-anchor="middle" font-size="8.5" fill="#5d626b">Skalen, Voicings, Akkorde</text>
  <rect x="500" y="180" width="160" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="580" y="197" text-anchor="middle" font-weight="600">OctaveShifter</text><text x="580" y="211" text-anchor="middle" font-size="8.5" fill="#5d626b">Oktaven für Double-String</text>
  <rect x="340" y="240" width="140" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="410" y="257" text-anchor="middle" font-weight="600">ChordTracker</text><text x="410" y="271" text-anchor="middle" font-size="8.5" fill="#5d626b">Keyboard → Akkord, Kontext</text>
  <rect x="180" y="240" width="140" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="250" y="257" text-anchor="middle" font-weight="600">AudioGuards.h</text><text x="250" y="271" text-anchor="middle" font-size="8.5" fill="#5d626b">PitchGuard, CertainGate</text>
  <rect x="500" y="240" width="160" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="580" y="257" text-anchor="middle" font-weight="600">GlissDetector · ChordFreeze</text><text x="580" y="271" text-anchor="middle" font-size="8.5" fill="#5d626b">G1–G4, Step-Freeze</text>
  <rect x="20" y="240" width="140" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="90" y="257" text-anchor="middle" font-weight="600">Biquad · Curve</text><text x="90" y="271" text-anchor="middle" font-size="8.5" fill="#5d626b">Filter, Kurven</text>
  </g>
  <line x1="300" y1="80" x2="110" y2="108" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="320" y1="80" x2="255" y2="108" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="360" y1="80" x2="405" y2="108" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="390" y1="80" x2="570" y2="108" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="290" y1="80" x2="100" y2="178" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="320" y1="80" x2="255" y2="178" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="420" y1="80" x2="590" y2="178" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="410" y1="150" x2="410" y2="178" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="410" y1="220" x2="410" y2="238" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="480" y1="135" x2="498" y2="135" stroke="#47494e" stroke-dasharray="3 2"/>
  <line x1="480" y1="130" x2="560" y2="238" stroke="#47494e" marker-end="url(#pf2)"/>
  <line x1="350" y1="80" x2="255" y2="238" stroke="#47494e" marker-end="url(#pf2)"/>
  <g font-size="10">
  <text x="20" y="312" font-size="9" font-weight="700" fill="#d2224a">2.4</text>
  <rect x="20" y="318" width="140" height="40" rx="5" fill="#fff" stroke="#d2224a"/><text x="90" y="335" text-anchor="middle" font-weight="600">Fft.h</text><text x="90" y="349" text-anchor="middle" font-size="8.5" fill="#5d626b">Summenfrequenz (BleedGuard)</text>
  <rect x="180" y="318" width="140" height="40" rx="5" fill="#fff" stroke="#d2224a"/><text x="250" y="335" text-anchor="middle" font-weight="600">StringTone · PiezoEq</text><text x="250" y="349" text-anchor="middle" font-size="8.5" fill="#5d626b">Saite/Lage, Piezo-EQ</text>
  <rect x="340" y="318" width="140" height="40" rx="5" fill="#fff" stroke="#d2224a"/><text x="410" y="335" text-anchor="middle" font-weight="600">AutoScale</text><text x="410" y="349" text-anchor="middle" font-size="8.5" fill="#5d626b">Tonart aus den Noten</text>
  <rect x="500" y="318" width="160" height="40" rx="5" fill="#fff" stroke="#d2224a"/><text x="580" y="335" text-anchor="middle" font-weight="600">Intonation</text><text x="580" y="349" text-anchor="middle" font-size="8.5" fill="#5d626b">Zielton, Cent, Vibrato</text>
  </g>
  <rect x="20" y="368" width="640" height="78" rx="6" fill="#fbfbfc" stroke="#d6d9de"/>
  <text x="30" y="386" font-weight="600">Neben der Echtzeit-Kette</text>
  <text x="30" y="404" font-size="9.5">calib::… (Calibration*.cpp) – Protokoll, Auswertung, Klangwerte, Bericht, Beispiele · Profiles – Geigen-/Sound-Presets</text>
  <text x="30" y="420" font-size="9.5">SettingsText – Text-Format und Grenzen aller Felder · StatusFeedback – Zustandsrückmeldung · DiagRing/DiagExport – Diagnose</text>
  <text x="30" y="436" font-size="9.5">SpscRing – lock-freie Ringpuffer · WavFile.h – WAV lesen/schreiben (Werkzeuge, Einmessen, Diagnose)</text>
</svg>
<figcaption><b>Abbildung 2.1</b> – Die Module des Kerns. Pfeile: „besitzt bzw. ruft auf“. Die Engine besitzt alle Echtzeit-Module als Mitglieder und ruft sie in fester Reihenfolge pro Hop auf. Rot umrandet die Module von 2.4: AutoScale, Intonation, den Saiten-Schätzer und den Piezo-EQ ruft die Engine selbst auf (Pfeile weggelassen), die FFT benutzt der BleedGuard.</figcaption>
</figure>
```

| Datei | Klasse/Namensraum | Aufgabe | Seit |
|---|---|---|---|
| `Engine.h/.cpp` | `vm::Engine` | Vorverarbeitung, Hop-Takt, Aufrufreihenfolge, Messwerte, MIDI-Schalter | 1.0 |
| `PitchDetector.h/.cpp` | `vm::PitchDetector` | Periodenschätzung (NSDF), Oktav- und Leersaiten-Prüfung, Blockkorrelationen | 1.0, stark erweitert 2.2/2.3.1 |
| `NoteTracker.h/.cpp` | `vm::NoteTracker` | Noten-Zustandsautomat: Anfang, Wechsel, Bend, Ende, Dynamik | 1.0 |
| `OutputStage.h/.cpp` | `vm::OutputStage` | Filter, Harmonie, Freeze, MPE, Nachklingen, externe Akkorde | 1.3 (als Filter), 1.4 |
| `Scale.h` | `vm::scale` | 13 Skalen, 13 Voicings, Stimmen-Masken, diatonische Stufen | 1.3/1.4/2.0 |
| `Chord.h/.cpp`, `ChordTracker.h/.cpp` | `vm::chord`, `vm::ChordTracker` | Akkord-Erkennung, Akkord-Skalen, Tonart-Kontext, Keyboard-Zustand | 2.1 |
| `ChordFreeze.h` | `vm::ChordFreeze` | Toggle/Step-Freeze-Logik (Taster lang/kurz) | 2.3 |
| `GlissDetector.h` | `vm::GlissDetector` | Glissando-Erkennung für die Glissando-Sperre (G1–G4) | 2.2 |
| `AudioGuards.h` | `AudioPitchGuard`, `CertainGate` | gehörte Tonhöhe und Stummschaltung für den Harmonizer | 2.3 |
| `Harmonizer.h/.cpp` | `vm::Harmonizer` | TD-PSOLA-Stimmen, Formant, High-Cut, Ensemble, Freeze-Loops, Limiter | 1.5, neu 2.0 |
| `OctaveShifter.h/.cpp` | `vm::OctaveShifter` | Oktav-Stimmen für Double-String | 2.2 |
| `BleedGuard.h/.cpp` | `vm::BleedGuard` | Leersaiten-Dämpfung (Kammfilter, zweiter Detektor); seit 2.4 eingemessene Saiten, Stärke, Abklingfenster, Re-Trigger, Summenfrequenz | 2.3, erweitert 2.4 |
| `ArtifactGate.h` | `vm::ArtifactGate` | Periodizität, Tonhöhenstabilität, Flachheit und Eingangsfilter der Effektstimmen | 2.6 |
| `HarmonyEffects.h/.cpp`, `HallPresets.h` | `vm::HarmonyEffects` | Stereo-Hall, Granulareffekte und vier Voreinstellungen | 2.6 |
| `SmartVoicing.h` | `vm::smart` | Akkordwahl und Stimmführung | 2.6 |
| `MidiEffects.h` | `vm::MidiEffects` | CC 91 und bis zu acht Partikelnoten nach der Auswahl der MIDI-Ausgänge | 2.7 |
| `MpeOutput.h/.cpp` | `vm::MpeOutput` | Kanalverteilung der MPE Lower Zone | 2.6 |
| `Fft.h` | `vm::Fft` | kleine Radix-2-FFT ohne Allokation für die Summenfrequenz | 2.4 |
| `AutoScale.h/.cpp` | `vm::AutoScale` | Tonart und Skala der zuletzt gespielten Noten (Auto-Scale) | 2.4 |
| `Intonation.h/.cpp` | `vm::Intonation` | Zielton, vibratofreie Abweichung in Cent, Vibrato-Breite, temperiert oder rein | 2.4 |
| `StringTone.h/.cpp` | `vm::tone`, `vm::StringToneEstimator` | Klang-Fingerabdruck einer Saite und Lage; Schätzung von Saite, Lage und String-Brightness-Index beim Spielen | 2.4 |
| `PiezoEq.h/.cpp` | `vm::PiezoEq` | lagenabhängiger Piezo-EQ auf dem Eingang des Harmonizers (Glocke, High-Shelf, Präsenz) | 2.4 |
| `DoubleString.h/.cpp` | `vm::DoubleString` | Spektrale Suche nach dem zweiten Ton | 2.2 (Beta) |
| `Calibration*.{h,cpp}` | `vm::calib` | Einmessen: Protokoll, Analyse, Klang, Bericht, Text, Beispiele; 2.4 `CalibrationTone.cpp` (Saitendaten) | 2.1 |
| `Profiles.h/.cpp` | `vm::profile` | Geigen-Preset/Sound-Preset-Werte, was beim Laden bleibt | 2.1/2.2 |
| `SettingsText.h/.cpp` | `vm::settingsText` | `Settings` ↔ Text, Feldtabelle mit Grenzen | 1.4 |
| `StatusFeedback.h/.cpp` | `vm::StatusFeedback` | welche zugewiesenen Schalter sich geändert haben | 2.2 |
| `DiagRing.h`, `DiagExport.h` | `vm::diag` | 10-Minuten-Ringpuffer, Export als WAV/CSV/MIDI | 2.3 |
| `Curve.h` | `vm::Curve` | Kurven mit bis zu 12 Punkten (Fritsch–Butland) | 2.0 |
| `Biquad.h` | `vm::Biquad` | Biquad-Filter (RBJ), Butterworth-Kaskade | 1.0 |
| `SpscRing.h` | `vm::SpscRing<T>` | Single-Producer-Single-Consumer-Ring ohne Locks | 1.3 |
| `WavFile.h` | `vm::wav` | WAV lesen und schreiben (16/24/32 Bit) | 1.0 |

## Die Module der App

Die App ist größer als der Kern (rund 34 000 Zeilen gegenüber 24 000, Stand 2.4), enthält aber kaum Algorithmen.
Sie teilt sich in fünf Gruppen:

| Gruppe | Dateien | Aufgabe |
|---|---|---|
| **Start und Fenster** | `Main.cpp`, `WindowRoot.*`, `WindowLayout.*`, `SplashOverlay.*`, `Theme.*`, `Brand.*` | Programmstart, Kommandozeile, Fenster, eigener Vollbildmodus, Start-Animation, Farben |
| **Audio und MIDI** | `AudioHost.*`, `AudioHostParts.h`, `AudioPanel.*`, `MidiRemote.*`, `ChordInput.*`, `OutputRouting.*` | Audio-Callback, virtueller MIDI-Port, MIDI-Lernen und Statusrückmeldung, Akkord-Keyboard, Ausgangskanäle |
| **Bedienung** | `MainComponent.*`, `Params.*`, `Widgets.*`, `SettingsPanel.*`, `SettingsFields.*`, `TrackingPanel.*`, `VoicingPanel.*`, `CurveEditor.*`, `ChordPanel.*`, `MappingPanel.*`, `PerformanceView.*`, `PadHud.*`, `FreezeBadge.*`, `DescribedMenu.*`, `AboutPanel.*`, `AutoScalePanel.*` (2.4), `IntonationView.*` (2.4) | Hauptfenster, 75 MIDI-steuerbare Parameter, Live-Anzeige, Harmonizer-Fenster, Voicing-Matrix, Performance-Ansicht, Auto-Scale-Fenster, Intonationsanzeige |
| **Speichern** | `SettingsStore.*`, `PresetStore.*`, `ProfileStore.*` | Einstellungsdatei, Presets 1–128, Geigen-/Sound-Presets |
| **Peripherie** | `CameraTracker_mac.mm`, `CameraTracker_stub.cpp`, `CameraLogic.*`, `CameraMarker.*`, `CameraBow.*`, `CameraPanel.*`, `CameraSettings.h`, `CalibrationSession.*`, `CalibrationWizard.*`, `Diagnosis.*`, `DiagnosisPage.h`, `Updater.*`, `UpdatePolicy.*`, `UpdateManager.*`, `SelfTest.*`, `LayoutCheck.*` | Kamera (AVFoundation + Vision), Einmessen, Diagnose, Updates, Selbsttest |

Einige App-Dateien sind bewusst **JUCE-frei** gehalten (`CameraLogic`, `CameraMarker`, `CameraBow`,
`UpdatePolicy`, `WindowLayout`, `OutputRouting`), damit die Tests sie ohne JUCE übersetzen können.
Die Kamera-Logik (Kalibrierung, Gesten, Marker, Bogenhand) ist dadurch genauso testbar wie der Kern;
nur die Anbindung an AVFoundation in `CameraTracker_mac.mm` ist es nicht.

## Abhängigkeiten und Schichtung

Die Abhängigkeiten zeigen nur in eine Richtung:

1. `core/` hängt von nichts ab außer der C++-Standardbibliothek (und `<emmintrin.h>`/`<arm_neon.h>`
   für das Skalarprodukt im PitchDetector).
2. Die JUCE-freien App-Teile hängen höchstens vom Kern ab.
3. Die übrigen App-Teile hängen von JUCE und vom Kern ab.
4. Kein Kern-Modul kennt die App. Was der Kern von außen braucht (die Kamera-Bogen-Ankündigung, die
   Keyboard-Noten, die Freeze-Taster), bekommt er als Werte über `Settings` oder über Methoden der
   Engine (`setBowCue`, `chordInput`, `chordKeysUp`, `setTelemetry`, `setHopTap`), die die App aufruft.

Innerhalb des Kerns besitzt die Engine alle Echtzeit-Objekte als Mitglieder (keine Zeiger, keine
Fabriken), und die Module rufen einander nicht direkt auf: Der NoteTracker kennt die OutputStage
nicht, die OutputStage nicht den Harmonizer. Die Engine reicht die Ergebnisse weiter. Diese
„Stern“-Struktur macht die Reihenfolge innerhalb eines Hops an einer einzigen Stelle sichtbar
(`Engine::analyseHop`, Kapitel 4).

::: inferenz
Die Stern-Struktur ist im Code nicht ausdrücklich begründet. Aus der Geschichte (Kapitel 7) lässt
sich schließen, dass sie gewachsen ist, weil fast jede Version eine neue Stufe zwischen Erkennung und
Ausgabe eingefügt hat (Tonart-Filter 1.3, Harmonie und Freeze 1.4, Harmonizer 1.5, externe Akkorde
2.1, Double-String und Glissando-Sperre 2.2, Leersaiten-Dämpfung 2.3, Auto-Scale,
Intonationsmessung und Saiten-Schätzer 2.4). Mit einer zentralen
Reihenfolge lässt sich eine Stufe einfügen, ohne die Nachbarn zu ändern.
:::

## Programmstart

`app/Main.cpp` enthält die `JUCEApplication`. Beim Start passiert der Reihe nach:

1. **Kommandozeile auswerten.** Ein Teil der Schalter erledigt eine Aufgabe und beendet das Programm
   ohne Fenster: `--selftest` (prüft Audio-/MIDI-Grundfunktionen und die Engine, für die CI),
   `--layout-check` (rechnet alle Fensteraufteilungen durch), `--render-icon`, `--list-versions`,
   `--fetch-version X --to f.zip`, `--install-zip`, `--switch-to-zip`, `--select-version`,
   `--write-version-to` (die Updater-Schalter werden vom CI-Skript `update-test.sh` benutzt).
   `--demo`, `--no-audio` und `--show-settings` starten das Fenster in einem Sondermodus.
2. **Versionen ordnen** (`Updater`, `UpdatePolicy`): Wenn eine neuere installierte Version bereitsteht
   und an der Reihe ist (`promoteIfDue`), startet die App diese und beendet sich; startet eine neue
   Version zweimal nicht sauber, wird sie verworfen (Kapitel 5.14).
3. **Einstellungen laden** (`SettingsStore`), Schema-Version prüfen (`kSchema = 3`), alte Schlüssel
   übernehmen.
4. **Fenster bauen** (`WindowRoot` mit `MainComponent`), Start-Animation zeigen (`SplashOverlay`).
5. **Audio und MIDI öffnen** (`AudioHost`): virtuellen MIDI-Port „VioLogic“ anlegen, Audio-Gerät
   öffnen (gewähltes Gerät, sonst Standard; kleiner Puffer, wenn der Nutzer keinen gewählt hat).
6. **Nebenläufige Teile starten**: MIDI-Fernsteuerung, Akkord-Eingang, Kamera (falls eingeschaltet),
   Update-Prüfung im Hintergrund.
