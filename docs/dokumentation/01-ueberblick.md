# Überblick {#ueberblick}

::: kapitelvorspann
VioLogic macht aus dem Spiel einer Geige MIDI und Klang: Es hört über das Audio-Interface auf den
Tonabnehmer, erkennt in jedem Augenblick die gespielte Tonhöhe und sendet sie als Noten, Pitch Bend
und Dynamik-Controller an MainStage oder jedes andere Programm. Dazu kommen Harmoniestimmen als MIDI
und als Klang aus der eigenen Geige, die Steuerung per Kamera, Fußschalter und Keyboard, ein
automatisches Einmessen und eine Diagnose-Aufnahme. Dieses Kapitel erklärt, was das Programm tut,
für welche Umgebung es gebaut ist und wie dieses Dokument zu lesen ist.
:::

::: hinweis
**Direkt zur Bedienung** · Für den ersten Ton, die Einschaltmatrix und die neuen
Signalwege lies [VioLogic 3.1 im Einsatz](#praxis31). Die
[Übersicht der Bedienelemente](#funktionen) zeigt, wo du eine Einstellung findest.
:::

## Was VioLogic tut

Im Kern ist VioLogic ein **einstimmiger Pitch-to-MIDI-Wandler für gestrichene Saiten**. Das klingt
nach einem bekannten Problem, hat aber bei der Geige eigene Schwierigkeiten, die den größten Teil des
Codes ausmachen:

- Ein **Fingerwechsel unter einem Bogen** ist ein plötzlicher Tonhöhensprung und soll eine neue Note
  ergeben (legato gebunden), ein **Rutschen auf der Saite** ist eine stetige Änderung und soll Pitch
  Bend auf derselben Note bleiben, **Vibrato** soll je nach Wunsch übertragen, geglättet oder
  ignoriert werden.
- Ein **neuer Bogenstrich auf demselben Ton** ist nur an einem kurzen Einbruch und Wiederanstieg des
  Pegels zu erkennen.
- Der **Bogenansatz** kratzt, beginnt oft zu tief oder auf einem Oberton (Oktav-„Pfeifen“), und
  **nachklingende Saiten** (leere Saiten, Nachbarsaiten, Obertöne) täuschen Töne vor, die niemand
  spielt.
- Die **tiefen Saiten** einer 7-saitigen Geige (bis B♭1, 58 Hz) brauchen allein schon wegen ihrer
  langen Periode Zeit, bis eine Tonhöhe sicher ist, während die hohen Lagen in wenigen Millisekunden
  da sein sollen.

Aus dem erkannten Ton macht VioLogic mehrere Ausgaben, die einzeln schaltbar sind:

| Ausgabe | Was | Wo im Code |
|---|---|---|
| MIDI Solo | Note-on/off, 14-Bit-Pitch-Bend, Expression (CC11, wahlweise CC1/CC2) auf dem MIDI-Kanal, oder MPE | `core/NoteTracker.*`, `core/OutputStage.*` |
| MIDI Akkorde | Stimmen eines Voicings auf dem Akkordkanal, diatonisch oder chromatisch, nach fester Tonart, externen Akkorden oder (2.4) der Tonart, die Auto-Scale aus dem Spiel erkennt | `core/OutputStage.*`, `core/Scale.h`, `core/Chord.*`, `core/AutoScale.*` |
| Audio Solo | Die gespielte Geige direkt oder mit Effekten. Auf Solo Wet lässt sich ein Ton halten. | `core/Engine.cpp`, `core/SoloFreeze.h`, `core/EffectRack.*` |
| Audio Akkorde | Aus der Geige erzeugte Begleitstimmen mit einstellbarer Klangformung. Wahlweise enthält der Akkordkanal auch die gespielte Note. | `core/Harmonizer.*`, `core/PiezoEq.*`, `core/EffectRack.*` |
| Anzeige | große Notenanzeige, Echtzeit-Grafik mit Tonhöhe, Pegel und Ausgabe-Ebenen, Performance-Ansicht; 2.4 Intonationsanzeige (Zielton, Cent ohne Vibrato) | `app/Widgets.*`, `app/PerformanceView.*`, `app/IntonationView.*`, `core/Intonation.*` |
| Statusrückmeldung | die Stellung jedes per MIDI zugewiesenen Schalters zurück an MainStage oder einen Controller | `core/StatusFeedback.*`, `app/MidiRemote.*` |
| Diagnose | die letzten 10 Minuten Eingang, Harmonizer, Erkennungsdaten, MIDI und Einstellungen auf einer Zeitachse | `core/DiagRing.h`, `core/DiagExport.h`, `app/Diagnosis.*` |

Eingaben neben der Geige sind ein **MIDI-Eingang zur Fernsteuerung** (Fußschalter, Controller; jedes
Bedienelement per „Lernen“ zuweisbar), ein **Akkord-Keyboard** über MIDI („Externe Chords“, etwa vom Mac
des Keyboarders per Network MIDI) und eine **Kamera**, die die Haltung der Geige als XY-Pad, Kopfgesten
als Schalter und die Bogenhand als Ankündigung eines Bogenwechsels auswertet.

## Einsatzumgebung und Hardware

VioLogic ist für eine bestimmte Bühnensituation gebaut, und viele Entscheidungen im Code ergeben
sich daraus:

- **Instrument:** eine Geige mit 4 bis 7 Saiten in Quinten, die Zielgeige ist 7-saitig mit
  B♭1 – F2 – C3 – G3 – D4 – A4 – E5 (MIDI-Noten 34, 41, 48, 55, 62, 69, 76; `calib::kOpenNotes` in
  `core/Calibration.h`). Der Standard-Tonumfang der Erkennung ist B♭1 bis A7 (`Settings::lowestNote = 34`,
  `highestNote = 105`), die absoluten Grenzen E1 bis C8 (`kAbsLowestNote = 28`, `kAbsHighestNote = 108`
  in `core/Types.h`).
- **Tonabnehmer:** ein einziger Piezo am Steg für alle Saiten. Daraus folgen die Probleme
  nachklingender Saiten (alles landet in einem Signal), die schrillen Piezo-Resonanzen (2,8–4,5 kHz)
  und die Schwierigkeit, aus einem gemeinsamen Signal die gespielte Melodie herauszuhören.
- **Rechner:** ein Mac mit macOS 11 oder neuer, Intel oder Apple Silicon. Die App wird als
  Universal Binary gebaut (`CMAKE_OSX_DEPLOYMENT_TARGET 11.0`, Architekturen `arm64;x86_64`).
- **Daneben läuft MainStage**, das die MIDI-Noten mit Software-Instrumenten spielt. VioLogic muss
  deshalb sparsam mit Rechenzeit sein, darf vom System hinter MainStage nicht schlafen gelegt werden
  (`NSAppSleepDisabled` in der `Info.plist`, gesetzt in `app/CMakeLists.txt`) und zeichnet nichts,
  solange sein Fenster verborgen ist.
- **Audio:** ein Interface mit 44,1 oder 48 kHz und kleinem Puffer (64–128 Samples). Höhere
  Abtastraten werden intern auf 44,1/48 kHz heruntergerechnet.

```{=html}
<figure>
<svg viewBox="0 0 680 250" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="11">
  <defs><marker id="pf1" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#47494e"/></marker></defs>
  <rect x="10" y="95" width="92" height="56" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="56" y="118" text-anchor="middle" font-weight="600">Geige</text>
  <text x="56" y="134" text-anchor="middle" font-size="9.5" fill="#5d626b">4–7 Saiten, Piezo</text>
  <rect x="130" y="95" width="98" height="56" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="179" y="118" text-anchor="middle" font-weight="600">Audio-Interface</text>
  <text x="179" y="134" text-anchor="middle" font-size="9.5" fill="#5d626b">44,1/48 kHz, 64–128</text>
  <rect x="258" y="40" width="190" height="170" rx="8" fill="#fff" stroke="#d2224a" stroke-width="1.6"/>
  <text x="353" y="62" text-anchor="middle" font-weight="700" fill="#d2224a">VioLogic (ViolinMIDI.app)</text>
  <rect x="272" y="74" width="162" height="26" rx="4" fill="#f4f5f7" stroke="#9aa0a8"/><text x="353" y="91" text-anchor="middle">Tonhöhenerkennung</text>
  <rect x="272" y="106" width="162" height="26" rx="4" fill="#f4f5f7" stroke="#9aa0a8"/><text x="353" y="123" text-anchor="middle">Noten, Harmonie, Filter</text>
  <rect x="272" y="138" width="162" height="26" rx="4" fill="#f4f5f7" stroke="#9aa0a8"/><text x="353" y="155" text-anchor="middle">Audio-Harmonizer</text>
  <rect x="272" y="170" width="162" height="26" rx="4" fill="#f4f5f7" stroke="#9aa0a8"/><text x="353" y="187" text-anchor="middle">Fenster, Presets, Updater</text>
  <rect x="490" y="60" width="176" height="50" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="578" y="81" text-anchor="middle" font-weight="600">MainStage / DAW</text>
  <text x="578" y="97" text-anchor="middle" font-size="9.5" fill="#5d626b">virtueller MIDI-Port „VioLogic“</text>
  <rect x="490" y="135" width="176" height="50" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="578" y="156" text-anchor="middle" font-weight="600">Audio-Ausgang</text>
  <text x="578" y="172" text-anchor="middle" font-size="9.5" fill="#5d626b">Harmoniestimmen (+ Geige)</text>
  <rect x="258" y="226" width="190" height="20" rx="4" fill="#fff" stroke="#9aa0a8" stroke-dasharray="3 2"/>
  <text x="353" y="240" text-anchor="middle" font-size="9.5" fill="#5d626b">Kamera · MIDI-Fußschalter · Keyboard</text>
  <line x1="102" y1="123" x2="128" y2="123" stroke="#47494e" marker-end="url(#pf1)"/>
  <line x1="228" y1="123" x2="256" y2="123" stroke="#47494e" marker-end="url(#pf1)"/>
  <line x1="448" y1="88" x2="488" y2="85" stroke="#f07a24" stroke-width="1.6" marker-end="url(#pf1)"/>
  <text x="468" y="78" text-anchor="middle" font-size="9" fill="#f07a24">MIDI</text>
  <line x1="448" y1="152" x2="488" y2="158" stroke="#22b07c" stroke-width="1.6" marker-end="url(#pf1)"/>
  <text x="468" y="172" text-anchor="middle" font-size="9" fill="#22b07c">Audio</text>
  <line x1="353" y1="226" x2="353" y2="212" stroke="#47494e" marker-end="url(#pf1)"/>
  <path d="M 490 105 C 470 120, 460 125, 449 127" fill="none" stroke="#9aa0a8" stroke-dasharray="3 2" marker-end="url(#pf1)"/>
  <text x="478" y="126" font-size="8.5" fill="#5d626b">Status</text>
</svg>
<figcaption><b>Abbildung 1.1</b> – Die Umgebung: Geige mit einem Piezo, Audio-Interface, VioLogic mit virtuellem MIDI-Port und Audio-Ausgang, MainStage daneben.</figcaption>
</figure>
```

## Drei Namen für ein Programm

Wer den Code liest, begegnet drei Namen. Das ist Absicht und darf nicht „aufgeräumt“ werden:

| Name | Wo er gilt | Warum |
|---|---|---|
| **ViolinMIDI** | App-Bundle im Download und in den Versionsordnern (`ViolinMIDI.app`), Programmdatei `Contents/MacOS/ViolinMIDI`, Bundle-ID `app.violinmidi.ViolinMIDI`, CMake-Projekt, Einstellungsdatei `~/Library/Application Support/ViolinMIDI/ViolinMIDI.settings`, Versionsordner, Namensraum `vm`, Bibliothek `violinmidi_core` | Der erste Name (1.0–1.1). Jede frühere Version sucht bei einem Update genau diese Namen, und macOS hängt die Mikrofon-Freigabe an die Bundle-ID. `brand::kLegacyName` in `app/Brand.h`. |
| **Archet** | nur in der Geschichte (1.2–1.5) und im Installer, der eine `Archet.app` ersetzt | Zwischenzeitlicher Produktname. |
| **VioLogic** | alles, was der Nutzer sieht: Menüleiste, Dock, Fenster (`CFBundleName`), der Name im Programme-Ordner (`VioLogic.app`, vom Installationsskript so abgelegt), der virtuelle MIDI-Port, die Website, das Repository `XLeathnex/VioLogic` | Produktname seit 2.0 (`brand::kName`). |

Das Repository hieß bis 2.0 `ViolinMIDI`; GitHub leitet ältere Versionen, die noch dort nach Updates
fragen, weiter. Deshalb darf unter diesem Konto nie wieder ein Repository `ViolinMIDI` angelegt
werden (README, Abschnitt „Erweitern“).

## Die großen Bausteine in einem Satz

| Baustein | In einem Satz |
|---|---|
| `vm::Engine` | Bekommt Audioblöcke, macht daraus alle 1,33 ms eine Analyse („Hop“) und liefert MIDI-Ereignisse und (optional) den Harmonizer-Klang. |
| `vm::PitchDetector` | Bestimmt die Periode des Signals mit der normierten Quadratdifferenzfunktion (McLeod) über ein mit der Periode wachsendes Fenster. |
| `vm::NoteTracker` | Entscheidet aus Tonhöhe, Klarheit und Pegel pro Hop, wann eine Note beginnt, wechselt, gebogen wird oder endet – die geigenspezifische Logik. |
| `vm::OutputStage` | Wendet die Tonartfilter an, bildet Akkorde und verwaltet gehaltene Stimmen, Freeze und MPE. |
| `vm::Harmonizer` | Spielt die Harmoniestimmen mit dem Klang der Geige, periodensynchron (TD-PSOLA). |
| `vm::ChordTracker`, `vm::chord` | Folgen einem MIDI-Keyboard und machen aus gehaltenen Tasten Akkord, Skala und Tonart-Kontext. |
| `vm::BleedGuard` | Rechnet eine nachklingende leere Saite per Kammfilter aus der Erkennung heraus („Leersaiten-Dämpfung“). |
| `vm::FxRack` | Bearbeitet Solo und Akkorde über vier frei belegbare Effektplätze. |
| `vm::calib` | Das automatische Einmessen: Protokoll, Aufnahmen, Auswertung über dieselbe Engine, Bericht. |
| `AudioHost` (app) | Verbindet Audio-Interface, Engine und virtuellen MIDI-Port; der einzige Code im Audio-Thread außerhalb von `core/`. |
| `MainComponent` (app) | Das Hauptfenster: Bedienelemente, Live-Anzeige, Presets, Profile, Kamera, Einmessen, Updates. |

## Wie dieses Dokument zu lesen ist

- **Kapitel 2–4** erklären den Aufbau: welche Dateien es gibt, welche Threads laufen und wie die Daten
  vom Eingang bis zum MIDI-Port fließen. Wer neu ist, liest sie zuerst.
- **Kapitel 5** beschreibt jeden Algorithmus mit seinen Konstanten und den Gründen. Die Abschnitte
  sind einzeln lesbar.
- **Kapitel 6** geht vom Bedienelement aus: Was macht dieser Schalter, welches Feld in `vm::Settings`
  steuert er, und mit welchen anderen Funktionen wirkt er zusammen.
- **Kapitel 7** beschreibt die Entwicklung von 1.0.0 bis 2.4.0. **Kapitel 8** erläutert die
  Entwicklung bis 3.1. Die aktuelle Anleitung steht in [VioLogic 3.1 im Einsatz](#praxis31).
- **Kapitel 9 und 10** sind die Werkstatt: Build, Tests, CI, Release und die Regeln für Erweiterungen.
- **Anhang A** ist ein Glossar, **Anhang B** die vollständige Dateikarte.

Konventionen: Dateipfade sind relativ zur Wurzel des Repositorys. `Klasse::methode` und `kKonstante`
stehen so im Code. Werte wie „30 ms“ sind, wo nicht anders gesagt, die Voreinstellung. Die Begründungen
stammen in der Regel aus den Kopfkommentaren der Dateien, den Commit-Nachrichten und dem CHANGELOG; wo
der Code nichts begründet und die Abwägung nur erschlossen ist, steht das ausdrücklich in einem Kasten
**„Inferenz“** oder mit der Marke [Inferenz]{.inf}. Messwerte wie „Fehltöne 176 → 78“ beziehen sich auf
die 46 Einmess-Aufnahmen der 7-saitigen Geige vom 30.11.2026, über die jede Änderung der Erkennung
seit 2.2 nachgespielt wurde.

::: hinweis
**Lizenz.** Die App verwendet JUCE und steht deshalb wie JUCE unter der AGPLv3; der Quelltext liegt
vollständig im Repository (`LICENSE`). Der Kern in `core/` hat keine Abhängigkeiten.
:::
