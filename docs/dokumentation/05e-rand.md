## Automatisches Einmessen: `vm::calib` {#einmessen}

Das Einmessen (2.1, „Automatisches Einmessen“) stellt die Erkennungswerte eines Geigen-Presets und
die Klangwerte des Harmonizers aus Aufnahmen der eigenen Geige ein, statt dass der Spieler sie von
Hand sucht. Seit 2.4 misst es außerdem die leeren Saiten und den Klang jeder Saite in der 1. und
3. Lage (Kapitel 8.3). Die Teile:

| Datei | Inhalt |
|--------|--------------|
| `core/Calibration.h` | Typen, Protokoll, Ergebnis (`Change`, `Verdict`) |
| `core/CalibrationProtocol.cpp` | Instrument, Schritte, Ziele, `LiveCounter` (Fortschritt während einer Aufnahme) |
| `core/CalibrationAnalysis.cpp` | Durchläufe, Referenz, Metriken, Erkennungswerte, Totzone, Steuerung (rund 2000 Zeilen) |
| `core/CalibrationSound.cpp` | der Harmonizer-Teil: Kurvenpunkte und Pegel pro Saite |
| `core/CalibrationTone.cpp` | 2.4: Tonhöhe und Ausklingzeit der leeren Saiten, Klang-Fingerabdrücke (`analyseTone`) |
| `core/CalibrationText.cpp` | deutsche Texte (Schritte, Befunde) |
| `core/CalibrationReport.*` | Profimodus-Ordner schreiben und lesen |
| `core/CalibrationExample.*` | synthetische Hörbeispiele für jeden Schritt (2.2) |
| `app/CalibrationSession.*` | Aufnahme aus den Ringen des `AudioHost`, Hintergrund-Threads |
| `app/CalibrationWizard.*` | der Dialog mit Schritten, Pegel, Fortschritt, Bericht |
| `tools/calibrate.cpp` | `violinmidi_calibrate`: wertet einen Profimodus-Ordner erneut aus |

### Das Protokoll

Vor Schritt 1 kommt eine **Ruhe-Messung** (Grundrauschen). Dann die sieben Schritte von 2.1
(`kSteps = 7`), jeder mit einer Aufnahme pro Saite; Schritt 7 nur auf der E-Saite, in drei
Varianten. Seit 2.4 folgt als Schritt 8 die 3. Lage auf jeder Saite unter E, und im Profimodus
kommen zuletzt die Doppelgriffe (seit 2.2: offene Quinte, Oktave, Terz und Sexte).
Die Nummer auf der Seite ist die Spielreihenfolge (`stepOrder`, `stepCount`); im Code bleiben die
Werte der Aufzählung `Step` fest (Doppelgriffe 8, 3. Lage 9, `kStepMax = 9`); so stehen sie auch
in der Datei `takes.tsv` eines Profimodus-Ordners:

| Schritt | Titel (`stepTitle`) | Wozu (`stepTarget`) |
|--|-------|------------|
| 0 | Ruhe-Messung | Grundrauschen (Ruhepegel) |
| 1 | Leersaiten lang | Grundpegel pro Saite, Einschwingen, Oktavschutz-Basis, Formant-Referenz; 2.4 Tonhöhe und Ausklingzeit der leeren Saite (etwa 4 s halten, dann frei ausklingen lassen) |
| 2 | Leersaiten kurz | In-/Out-Hysterese, Release, sauberes Ausklingen |
| 3 | Leersaiten staccato | Transienten, Knackser beim Bogenwechsel, minimale Attack-Latenz |
| 4 | Lauf auf jeder Saite, legato | Übergänge ohne Glissando-Fehlauslöser, Phasenstabilität des Harmonizers |
| 5 | Lauf auf jeder Saite, détaché | Alltags-Spielgefühl, Durchgangstöne im Hybrid-Modus, Saiten-Balance |
| 6 | Lauf auf jeder Saite, staccato | schnelle Notenfolgen, Oktavsprung-Sicherheit, Neuanschlag |
| 7 | E-Saite, 3. Lage | High-Cut- und Formant-Kurve im oberen Register; 2.4 auch der Fingerabdruck der 3. Lage auf E |
| 8 | 3. Lage auf jeder Saite (2.4) | Klang-Fingerabdruck der 3. Lage: Saite und Lage für den Piezo-EQ erkennen |
| 9 | Doppelgriffe (Profimodus) | Aufnahmen für die Doppelgriff-Erkennung (noch ohne Auswertung) |

Seit 2.2 kann man sich jeden Schritt vorspielen lassen: `CalibrationExample` synthetisiert ein
kurzes Beispiel (höchstens 4,5 s, Spitze 0,35), das der `AudioHost` als „One-Shot“ in den Ausgang
mischt (`playOneShot`).

### Aufnahme ohne Eingriff in den Audio-Thread

Während einer Aufnahme schreibt der Audio-Callback das Rohsignal in einen `SpscRing<float>` mit 2²⁰
Plätzen, pro Block einen Zeitstempel (2¹³) und pro Hop die Telemetrie der Engine (2¹⁴, 21 s bei 750
Hops/s). Ein Thread der `CalibrationSession` leert die Ringe in Dateien; was nicht hineinpasst, wird
gezählt (`lostSamples`, `telemetryDrops`) und im Bericht genannt. Der `LiveCounter` zeigt live, wie
viele brauchbare Noten eine Aufnahme schon hat.

### Auswertung: dieselbe Engine, offline

Jede Aufnahme wird **offline durch dieselbe `vm::Engine`** gespielt, die die App benutzt, mit
verschiedenen Kandidatenwerten. Aus dem, was herauskommt (falsche Noten, Geisternoten, Oktavfehler,
Latenz, Abbrüche gegenüber einer Referenz aus den Aufnahmen), werden die besten Werte gewählt: die
**13 Erkennungswerte** des Geigen-Presets (Verstärkung, In- und Out-Schwelle, beide Oktav-Wächter,
Sprung-Wächter, Brücke, tiefster Ton …), die **Kamera-Totzone** und die **Klangwerte** des
Harmonizers (Formant- und High-Cut-Kurvenpunkte, Pegel pro Saite; der Klangteil vergleicht 20
Terzbänder zwischen 100 Hz und 8 kHz). Insgesamt 17 Werte (`SoundValues` und Erkennungswerte).
Die Auswertung läuft parallel (`parallelFor`), ist aber **deterministisch**: dieselben Aufnahmen
geben mit jeder Zahl von Threads dasselbe Ergebnis. Den Harmonizer misst sie seit 2.4 mit neutralem
Piezo-EQ (`neutralised()`).

**Saitendaten (2.4):** Am Ende der Auswertung misst `analyseTone` (`core/CalibrationTone.cpp`) pro
Saite direkt aus den Aufnahmen, ohne Kandidatenwerte: die Tonhöhe der leeren Saite (Median der
klaren Frames von Schritt 1), ihre Ausklingzeit T40 (Ausgleichsgerade durch den freien Abfall nach
den Strichen von Schritt 1; „hochgerechnet“, wenn die Aufnahme vorher endet) und die
Klang-Fingerabdrücke der 1. Lage (Schritt 5) und der 3. Lage (Schritt 8, auf E Schritt 7). Die
Werte gehen in die Saitendaten des Geigen-Presets (`stringCal`, `stringTone`); der Befund
`string-data` fasst sie zusammen. Einzelheiten in Kapitel 8.3.

Das Ergebnis ist pro Wert ein `Change` (vorher, nachher, gewünscht, Grenze, Begründung) und ein
Gesamturteil `Verdict`: `ok`, `values` (Werte geändert), `setup` (am Aufbau stimmt etwas nicht, z. B.
zu leise), `parameter` (ein Wert stößt an seine Grenze) oder `program` (die Erkennung selbst hat ein
Problem – ein Fall für die Entwickler).

**Profimodus:** Zusätzlich zum Normalmodus legt er einen Ordner an mit allen Aufnahmen (WAV), der
Telemetrie (CSV) und einem Bericht (JSON, Schema `"viologic-calibration/1"`). Mit
`violinmidi_calibrate` lässt sich ein solcher Ordner nach einer Programmänderung erneut auswerten –
so entstanden die Messzahlen der CHANGELOG-Einträge seit 2.2 (46 Aufnahmen vom 30.11.2026). Seit
2.4 hat jeder Eintrag unter `measurements.strings` des Berichts zusätzlich `openHz`, `decayMs`,
`decayExtrapolated`, `tone1st` und `tone3rd`. Die Sitzung vom 30.11.2026 kennt Schritt 8 noch
nicht; sie ergibt hochgerechnete Ausklingzeiten und Fingerabdrücke der 3. Lage nur für E.

::: warum
**Warum offline durch die echte Engine, statt Kennwerte direkt aus dem Signal zu berechnen?** Weil
die Wechselwirkungen der Werte (Schwellen, Wächter, Ansprache) nicht analytisch vorherzusagen sind.
Was zählt, ist, welche Noten die App mit diesen Werten senden würde – und das sagt nur die Engine
selbst. Der Kern ohne Abhängigkeiten macht das möglich (Kapitel 2).
:::

## Kamera {#kamera}

Die Kamera (1.5, stark erweitert 2.1) macht drei Dinge:

1. **XY-Pad:** Die Haltung der Geige (die Schnecke, also das obere Ende) wird zu zwei
   MIDI-Controllern. Nullpunkt in der Bildmitte, Totzone, Antwortkurven (`CameraLogic`).
   Mit einem **Farbmarker** auf der Schnecke (`CameraMarker`, Pipette im Vorschaubild) folgt das
   Pad der Schnecke selbst statt der Hand. Das Pad-HUD (`app/PadHud.*`) zeigt die Lage.
2. **Gesten:** Nicken und Kopfschütteln (Vision-Gesichtspunkte) sind Schalter; ein Schwung der
   Schnecke („Flick“) bedient Chord Freeze und wird aus dem Pad herausgerechnet.
3. **Bogenhand** (2.1, `CameraBow`): Die Kamera sieht einen Bogenwechsel zu spät, um ihn auszulösen
   (60–120 ms Verzögerung der Bildkette plus ein, zwei Bilder). Sie **kündigt** ihn deshalb an:
   Solange die Bogenhand in der Endzone ihres typischen Strichs ist oder auf eine vorhergesagte
   Umkehr abbremst, veröffentlicht sie ein Zeitfenster als ein 64-Bit-Wort (`packCue`,
   `cueContains`). Darin nimmt der NoteTracker einen flacheren Pegeleinbruch als neuen Strich
   (Regeln B1–B7). Den Zeitpunkt bestimmt weiterhin das Audio.

Alle Logik hinter dem Bild ist JUCE-frei und getestet (`tests/test_camera.h`, `test_marker.h`,
`test_bow.h`, `test_bowcue.h`); nur `CameraTracker_mac.mm` spricht mit AVFoundation und Vision.
Kamera-Einstellungen (`CameraSettings`, JSON) sind App-weit; seit 2.2 gibt es Kamera-Presets. Das
Bild wird nur berechnet, wenn das Kamera-Fenster zu sehen ist oder die Kamera etwas steuert.

## Statusrückmeldung und MIDI-Fernsteuerung {#fernsteuerung}

**Fernsteuerung (1.3, `app/MidiRemote.*`):** Jedes der 113 Bedienelemente (`app/Params.cpp`, Stand 2.7)
kann per „Lernen“ einem Controller oder einer Note eines MIDI-Eingangs zugewiesen werden
(Rechtsklick → MIDI lernen, dann den Regler am Controller bewegen). Schalter reagieren auf
Note-on/off oder Controller ≥ 64 / < 64, Auswahlfelder schalten weiter oder wählen direkt, Regler
bilden 0–127 auf ihren Bereich ab. Programmwechsel laden Presets (Slot n = Programm n − 1, auf
einem wählbaren Kanal oder allen). Die Zuordnungen stehen als JSON in `AppSettings::midiMapJson`.

**Statusrückmeldung (2.2, `core/StatusFeedback.*`):** Der Zustand jedes zugewiesenen Parameters geht
auf seinem Controller oder seiner Note zurück – an einen eigenen virtuellen Port „VioLogic Status“
oder an einen gewählten Ausgang –, damit MainStage oder ein Controller mit LEDs immer im Gleichtakt
bleibt, egal was einen Zustand geändert hat: ein Klick, eine Kamera-Geste, eine MIDI-Nachricht, ein
Preset. Umgesetzt als **Differenz**, nicht als Ereignisse: Die App übergibt etwa 30 Mal pro Sekunde
den aktuellen Zustand aller Parameter (`Toggle`, `Choice`, `Range`), gesendet wird nur, was vom
zuletzt Gesendeten abweicht. Optional geht ein Preset-Wechsel auch als Programmwechsel hinaus.

::: warum
**Warum eine Differenz statt Ereignisse an jeder Änderungsstelle?** Weil es zu viele
Änderungsstellen gibt (Maus, MIDI, Kamera, Presets, Profile, Freeze-Logik, Einmessen) und jede
vergessene eine LED falsch stehen ließe. Ein periodischer Vergleich ist robust gegen alle, kostet bei
30 Hz nichts und sendet nur bei Änderung.
:::

## Einstellungen, Presets und Profile {#einstellungen}

VioLogic speichert auf drei Ebenen, mit klar getrennten Zuständigkeiten:

```{=html}
<figure>
<svg viewBox="0 0 680 190" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="10">
  <rect x="10" y="20" width="210" height="150" rx="8" fill="#fff" stroke="#d2224a" stroke-width="1.4"/>
  <text x="115" y="40" text-anchor="middle" font-weight="700">Sound-Preset (1–128)</text>
  <text x="115" y="56" text-anchor="middle" font-size="8.5" fill="#5d626b">Presets/NNN …json, Programmwechsel</text>
  <text x="22" y="78" font-size="9">Bewegung, Bend-Bereich, Dynamik</text>
  <text x="22" y="94" font-size="9">Tonart, Skala, Filter, Ton halten</text>
  <text x="22" y="110" font-size="9">Harmonie, Voicing, Kanäle, MPE</text>
  <text x="22" y="126" font-size="9">Harmonizer: Kurven, Pegel, Ensemble, EQ</text>
  <text x="22" y="142" font-size="9">Effektziele, Step-Toleranz, Ansprache</text>
  <text x="22" y="158" font-size="9">MIDI-Schalter, Double-String</text>
  <rect x="235" y="20" width="210" height="150" rx="8" fill="#fff" stroke="#22b07c" stroke-width="1.4"/>
  <text x="340" y="40" text-anchor="middle" font-weight="700">Geigen-Preset (Profil)</text>
  <text x="340" y="56" text-anchor="middle" font-size="8.5" fill="#5d626b">„instrumentProfiles“ in der Einstellungsdatei</text>
  <text x="247" y="78" font-size="9">Verstärkung, In-/Out-Schwelle</text>
  <text x="247" y="94" font-size="9">Oktav-Wächter, Sprung-Wächter, Brücke</text>
  <text x="247" y="110" font-size="9">tiefster Ton (= Saitenzahl)</text>
  <text x="247" y="126" font-size="9">Leersaiten-Dämpfung (2.3)</text>
  <text x="247" y="142" font-size="9">Kamera-Totzone, Pegel pro Saite</text>
  <text x="247" y="158" font-size="9">2.4: Dämpfungs-Optionen, Saitendaten</text>
  <rect x="460" y="20" width="210" height="150" rx="8" fill="#fff" stroke="#47494e" stroke-width="1.4"/>
  <text x="565" y="40" text-anchor="middle" font-weight="700">App-weit</text>
  <text x="565" y="56" text-anchor="middle" font-size="8.5" fill="#5d626b">AppSettings, ViolinMIDI.settings</text>
  <text x="472" y="78" font-size="9">Hauptschalter, Audio-Gerät, Puffer</text>
  <text x="472" y="94" font-size="9">MIDI-Ports, Fernsteuerung, Rückmeldung</text>
  <text x="472" y="110" font-size="9">Keyboard: Eingang, Trenn-Note, Latch</text>
  <text x="472" y="126" font-size="9">Kamera, Harmonizer-Ausgang</text>
  <text x="472" y="142" font-size="9">eigene Voicings, Diagnose, Fenster</text>
  <text x="472" y="158" font-size="9">„Trocken weglassen“ (Verkabelung)</text>
</svg>
<figcaption><b>Abbildung 5.4</b> – Drei Ebenen der Einstellungen. Ein Sound-Preset ändert nie das Geigen-Preset und nie die Verkabelung.</figcaption>
</figure>
```

- **Einstellungsdatei** (`app/SettingsStore.*`): `~/Library/Application Support/ViolinMIDI/
  ViolinMIDI.settings`, ein `juce::PropertiesFile` mit einfachen Schlüsseln (`schlüssel=wert` aus
  `core/SettingsText.cpp`) plus JSON-Texten für Profile, MIDI-Zuordnung, Kamera, eigene Voicings.
  Schema-Version `kSchema = 3`. Unbekannte Schlüssel späterer Versionen bleiben erhalten, damit ein
  Wechsel zu einer älteren Version und zurück nichts verliert.
- **Sound-Presets** (`app/PresetStore.*`): eine lesbare JSON-Datei pro Preset im Ordner `Presets`
  neben der Einstellungsdatei, Slot 1–128 (Slot n antwortet auf Programmwechsel n − 1). Die Dateien
  dürfen kopiert, umbenannt und von Hand bearbeitet werden. Ganz oben im Menü stehen Werks-Presets
  wie „Lowest Latenz“.
- **Geigen-Presets / Profile** (2.1, `core/Profiles.*`, `app/ProfileStore.*`): Was zu einer Geige
  mit ihrem Tonabnehmer gehört (`ProfileValues`, 19 Felder: 17 Tabellenfelder – die
  Erkennungswerte, die Leersaiten-Dämpfung und seit 2.4 ihre drei Optionen –, die Kamera-Totzone und
  die Pegelkurve pro Saite). Seit 2.4 trägt ein Geigen-Preset außerdem die **Saitendaten** des
  Einmessens: Tonhöhe und Ausklingzeit jeder leeren Saite (`stringCal`) und ihre
  Klang-Fingerabdrücke in der 1. und 3. Lage (`stringTone`), je absoluter Saite (Index 0 = B♭1 …
  6 = E5, Kapitel 8.3), im Profil-JSON unter eigenen Schlüsseln; ein Profil von 2.3 hat sie nicht, seine Saiten gelten als nicht gemessen. Ein
  Sound-Preset ändert diese Werte nicht (`keepOnPresetLoad`), das Einmessen setzt sie für das aktive
  Profil. Die Profile
  stehen als ein JSON-Text unter `"instrumentProfiles"` in derselben Datei und werden **in einem
  Speichervorgang mit den einfachen Schlüsseln** geschrieben – nach einem Absturz können beide nie
  auseinanderlaufen. Weicht beim Start das aktive Profil von den einfachen Schlüsseln ab, hat eine
  andere Version sie geändert: Das Profil gewinnt, und die App meldet den Unterschied. Felder, die
  die zuletzt schreibende Version noch nicht kannte, zählen dabei nicht (vor 2.3 der Schalter der
  Leersaiten-Dämpfung, vor 2.4 seine drei Optionen).

::: warum
**Warum die Trennung Geigen-Preset / Sound-Preset (2.1)?** Bis 2.0 lagen alle Werte in den Presets.
Wer für ein Lied ein anderes Preset lud, bekam auch andere Schwellen und Wächter – die aber gehören
zur Geige und zum Tonabnehmer, nicht zum Klang. Nach dem Einmessen hätte jedes Preset die
eingemessenen Werte wieder überschrieben. Seit 2.1 wechselt ein Programmwechsel nur den Klang; die
Erkennung bleibt so, wie sie für diese Geige eingemessen ist.
:::

Die Tabelle in `core/SettingsText.cpp` ordnet jedes Feld einem Geltungsbereich zu: Preset (Standard),
Profil (`inProfile`) oder Verkabelung (`inWiring`, z. B. `dryKill`: hängt davon ab, wie die Geige
am Pult angeschlossen ist). Neue Felder kommen ans Ende der Tabelle mit einem Kommentar, seit welcher
Version; fehlen sie in einer älteren Datei, gilt die Voreinstellung, die das alte Verhalten ergeben
muss.

## Diagnose-Aufnahme {#diagnose}

Seit 2.3 hält VioLogic im Hintergrund **die letzten 10 Minuten** bereit (`core/DiagRing.h`,
`core/DiagExport.h`, `app/Diagnosis.*`): das Rohsignal der Geige (24 Bit), den Klang des
Harmonizers (16 Bit), eine Zeile pro Hop mit dem `Engine::Meter` (72 Byte und 4 Byte für Ratio und Sprungschutz), jede gesendete
MIDI-Nachricht (16 Byte, bis 2¹⁹) und die gültige Einstellungs-Version – alles auf **einer
Zeitachse**: Eingangs-Samples seit Beginn der Aufnahme. Ein Sample in `input.wav`, eine Hop-Zeile und
ein MIDI-Ereignis mit derselben Sample-Nummer geschahen im selben Augenblick.

- **Schreiben:** Der Audio-Thread füllt vorab angelegte Ringe, ohne Allokation, Lock oder Warten.
  Jeder Ring hat 5 s Reserve (`kGuardSec`), damit das Fenster, das gerade kopiert wird, nicht
  überschrieben wird; danach prüft der Leser die Schreibzähler und schneidet ab, was überschrieben
  sein könnte.
- **Speicher:** für 605 s bei 44,1 kHz 176 MB, bei 48 kHz 188 MB, bei 96 kHz 333 MB; ausgeschaltet
  nichts.
- **Export** („Diagnose speichern …“) in einem Hintergrund-Thread als Ordner „VioLogic Diagnose
  <Datum Uhrzeit>“: `input.wav`, `harmony.wav`, `tracking.csv` (ein Wert alle ~1,3 ms), `midi.csv`,
  `midi.mid`, `settings.txt`, `settings-changes.csv` (jede Änderung mit Zeitpunkt, `SettingsLog` mit
  Mutex nur im Message-Thread), `info.json`. Die Aufnahme läuft währenddessen weiter.
- **2.4: fünf neue Spalten in `tracking.csv`** für die Leersaiten-Unterdrückung (Kapitel 8.2),
  am Ende jeder Zeile. Die Hop-Zeile bleibt bei 72 Byte: Sie speichert f_open und f_sum als 16-Bit-Werte
  in 1/100 Halbton (bezogen auf A4 = 440 Hz); ein negatives f_sum heißt „Gegenprobe nicht bestanden“.

  | Spalte | Inhalt |
  |------------|--------------------|
  | `open_string_decay_active` | 1, solange die leere Saite im Abklingfenster als bekannte Störfrequenz gilt: nach dem Verlassen über dem Rauschen, und während der Wächter im Fenster maskiert, auch bevor der Tracker sie verlässt |
  | `detected_fopen_hz` | ihre Frequenz in Hz (leer, wenn nicht aktiv) |
  | `detected_fsum_hz` | die Summenfrequenz in Hz, nur in Hops, in denen die Suche lief (höchstens jeder 4. maskierte Hop im Fenster) und eine Spitze fand; sonst leer |
  | `calculated_ftarget_hz` | f_sum − f_open aus den beiden Spalten davor, also nur in denselben Hops (leer, wenn eine fehlt) |
  | `ftarget_confirmed` | 1, wenn f_target in diesem Hop die Gegenprobe im Restspektrum bestand |

::: warum
Viele Fehler der Erkennung zeigen sich nur live auf der Bühne und lassen sich nicht nachstellen.
Mit dem Export kann man genau die Minute nachspielen – `violinmidi_wav --settings settings.txt
input.wav` ergibt dieselben Noten wie live, weil die Engine deterministisch ist. Das ist der Grund
für die gemeinsame Zeitachse.
:::

## Updater {#updater}

Die App aktualisiert sich selbst und kann zu jeder veröffentlichten Version wechseln
(`app/Updater.*`, `app/UpdatePolicy.*`, `app/UpdateManager.*`):

- **Versionsliste:** `versions.json` aus dem Release-Bereich des Repositorys (im Hintergrund-Thread;
  ohne Internet läuft die App normal, nur ohne Hinweis).
- **Andere Versionen** werden als Zip heruntergeladen und neben den Einstellungen entpackt:
  `~/Library/Application Support/ViolinMIDI/Versions/<Version>/ViolinMIDI.app`. Eine kleine
  Zustandsdatei `Versions/state.json` sagt, welche Version laufen soll; startet die installierte App
  und ist eine andere gewählt, startet sie diese und beendet sich.
- **Kein Zurückfallen auf eine ältere Version (2.1):** Die Auswahl gilt nur unter der installierten
  App, mit der sie getroffen wurde. Ein unsauber beendeter Start wird einmal wiederholt; ein zweiter
  in Folge (`kStrikes = 2`) oder eine Kopie, die nie hochkam (`kLaunchGraceSeconds = 20`), fällt auf
  die Version zurück, die zuletzt funktioniert hat (`Versions/started.json`), nie auf eine ältere.
- **Befördern** (`promoteIfDue`): Eine neuere heruntergeladene Version, die gut gestartet ist, ersetzt
  die installierte App: daneben kopiert, geprüft, in einem Schritt getauscht. Nie eine ältere, nie
  eine, die nicht gut gestartet ist, nie während ein Prozess aus der installierten App läuft.
- Ein Download oder Wechsel ändert die Auswahl erst als allerletzten Schritt; ein Abbruch oder Fehler
  lässt `state.json`, wie es war.

Die Regeln stehen JUCE-frei in `UpdatePolicy.h` und sind einzeln getestet
(`tests/test_update_policy.h`); `Updater.cpp` sammelt nur die Fakten (Dateien, Prozessliste) und
führt die Entscheidungen aus. Die CI prüft den ganzen Ablauf mit echten Zips
(`.github/scripts/update-test.sh`).

::: warum
**Warum so viel Aufwand für Updates?** Ein Musiker auf der Bühne kann nicht debuggen. Eine neue
Version, die nicht startet, darf ihn nie ohne funktionierende App lassen, und eine alte Version darf
nie unbemerkt eine neuere ersetzen (Regel „kein Zurückfallen auf eine alte Version“ seit 2.1). Deshalb sind Bundle-Name und Bundle-ID seit 1.0 unverändert: Jede ältere Version
muss die neue finden, und macOS hängt die Mikrofon-Freigabe an die ID.
:::
