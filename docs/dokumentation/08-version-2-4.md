# Version 2.4 {#version-24}

::: kapitelvorspann
Version 2.4 hat vier Schwerpunkte: eine stärkere **Leersaiten-Unterdrückung** mit
Summenfrequenz-Rechnung, ein **Einmessen der 1. und 3. Lage** mit einem lagenabhängigen
**Piezo-EQ** auf dem Audio-Ausgang, **Auto-Scale** (die Tonart aus den gespielten Noten) und eine
**Zielton- und Intonationsanzeige**. Dazu kommt diese Dokumentation. Stand dieses Kapitels ist der
13.12.2026: Drei Teile sind integriert und hier nach dem Code beschrieben. Das Einmessen der 1. und
3. Lage mit dem Piezo-EQ ist noch nicht integriert; sein Abschnitt beschreibt weiter die
Spezifikation.
:::

## Überblick und neue Einstellungen

| Teil | Stand | Code | Tests |
|------------|------|------------------|----------|
| Leersaiten-Unterdrückung mit Summenfrequenz (8.2) | integriert | `core/BleedGuard.*`, neu `core/Fft.h`; `core/DiagRing.h`, `core/DiagExport.h`; `app/TrackingPanel.*` | `tests/test_bleed24.h`, 6 Gruppen „bleed 2.4“ |
| Einmessen 1./3. Lage, Piezo-EQ (8.3) | Spezifikation | nur die Felder in `core/Types.h` | – |
| Auto-Scale (8.4) | integriert | neu `core/AutoScale.*`, `app/AutoScalePanel.*`; Regel R5e in `core/OutputStage.*` | `tests/test_24s.h`, 8 Gruppen „auto-scale 2.4“ |
| Zielton- und Intonationsanzeige (8.5) | integriert | neu `core/Intonation.*`, `app/IntonationView.*` | `tests/test_24t.h`, 7 Gruppen „intonation 2.4“ |

Alle drei integrierten Teile hängen sich in `Engine::analyseHop` ein (Kapitel 4) und tun nichts,
solange sie ausgeschaltet sind. Mit ihnen laufen **224 Testgruppen** fehlerfrei (Linux,
Release-Build, im Rahmen dieser Dokumentation geprüft). Die Werkseinstellungen sollen keine Note
ändern: Auto-Scale und die Intonationsanzeige lassen die MIDI-Ausgabe aller 46 Einmess-Aufnahmen
byte-gleich (bei ihrer Entwicklung je für sich gegen die 2.4-Basis gemessen), und die
Leersaiten-Dämpfung ist ab Werk aus; ausgeschaltet läuft von ihr nichts.

Die neuen Felder und wo sie gespeichert werden:

| Feld | Bereich, Voreinstellung | Gespeichert | Bedeutung |
|-------------|------------|--------------|--------------------|
| `bleedStrength` | 0…1, 0,75 | Sound-Preset | „Stärke“: Tiefe des Kammfilters, Ersetzungsschwelle, Gegenprobe (8.2) |
| `bleedWindowMs` | 100…2500 ms, 900 | Sound-Preset | „Abklingfenster“ nach dem Verlassen der leeren Saite |
| `bleedRetrigger` | 0/1/2 (Niedrig/Mittel/Hoch), 1 | Sound-Preset | „Re-Trigger“: wie leise ein neuer Strich auf der leeren Saite sein darf |
| `StringCal { openHz, decayMs }`, `stringCal[7]` | 0 = nicht gemessen | noch nirgends | gemessene Frequenz und Ausklingzeit (−40 dB) jeder leeren Saite; soll das Einmessen der 1. Lage füllen (8.3) |
| `harmonySource` | neu Wert 2 = `AutoScale` | Sound-Preset | dritte „Harmonie-Quelle“; 2.3 liest den Wert 2 als 1 (Externe Chords) |
| `autoScaleConfidence` | 0,3…0,95, 0,6 | Sound-Preset | „Confidence-Schwelle“ für einen Tonartwechsel |
| `autoScaleNotes` | 8…16, 12 | Sound-Preset | „Analysefenster“ in Noten |
| `autoScaleLock` | an/aus | nicht gespeichert | „Lock Scale“ (wie die Freezes) |
| `intonationShow` | an | App-weit (`AppSettings`) | Intonationsanzeige ein-/ausgeblendet |
| `intonationReference` | 0 = Temperiert, 1 = Rein (Tonart) | App-weit (`AppSettings`) | „Bezug“ der Anzeige |
| `piezoTame`, `lowPresenceDb` | 0…1, 0,65 bzw. 0…+6 dB, +2 | noch nirgends | Piezo-EQ (8.3), noch ohne Wirkung |

Der Schalter „Leersaiten-Dämpfung“ (`bleedSuppression`) gehört seit 2.3 zum Geigen-Preset. Seine
drei neuen Optionen stehen dagegen in der Feldtabelle von `core/SettingsText.cpp` ohne
`inProfile` und damit im Sound-Preset; ein Preset-Wechsel kann sie also ändern, den Schalter nicht.
Alte Dateien ohne die neuen Schlüssel laden die Voreinstellungen, die sich wie 2.3 verhalten.

## Leersaiten-Unterdrückung mit Summenfrequenz {#v24-leersaiten}

**Problem:** Nachschwingende leere Saiten überlagern den neu gegriffenen Ton. Die Dämpfung von 2.3
(Kapitel 5.7) greift nur um die *nominale* Stimmung, ihr Kammfilter ist immer gleich tief, und sie
endet erst, wenn die Saite verklungen ist. Die Spezifikation verlangt dazu eine Summenfrequenz-Rechnung:
f_target = f_sum − f_open.

**Umsetzung:** Version 2.4 baut kein neues Modul, sondern erweitert den `BleedGuard`
(`core/BleedGuard.h/.cpp`) um eingemessene Saiten, drei Einstellungen, die Summenfrequenz und vier
Protokollwerte. Neu ist nur `core/Fft.h`, eine kleine FFT (Radix 2, komplex, in place; Tabellen in
`prepare()`, `transform()` allokiert nie; nur Header). Die neue Schnittstelle: `setOptions(Settings)`,
`configure(main, lowestNote, a4, highestNote)` (neu: der höchste Ton begrenzt die Suche),
`decayActive()`, `detectedOpenHz()`, `detectedSumHz()`, `calculatedTargetHz()`, `targetConfirmed()`.

### Scharf schalten mit eingemessenen Saiten

- **Eingemessene leere Saite** (`stringCal[i].openHz > 0`): Die verfolgte Tonhöhe muss innerhalb
  ±15 Cent der *gemessenen* Frequenz liegen (`kOpenToleranceCal = 0.15` Halbtöne). Eine Messung, die
  mehr als einen Halbton neben der Nennstimmung liegt, wird nicht benutzt (`kCalPlausible`, etwa das
  Profil eines anderen Saitensatzes oder eine misslungene Aufnahme).
- **Nicht eingemessene Saite:** wie 2.3 die Nennstimmung aus dem Kammerton, ±0,35 Halbtöne.
- In beiden Fällen muss der Tracker die Saite 8 Hops (~11 ms) lang spielen.

### Stärke

Der Kammfilter von 2.3 war d[n] = y[n] − y[n − P]. In 2.4 bekommt er einen Faktor:
d[n] = y[n] − g · y[n − P] mit g = 1 − 10^(−2 · Stärke). Auf der leeren Saite und ihren Obertönen
dämpft er damit um 40 dB × Stärke. Mit der Stärke ändern sich auch der Anteil, den der Rest für
einen Ersatz braucht (`restToReplace`), und der Abstand, den die Gegenprobe der Summenfrequenz
erlaubt (`crossDb`):

| Stärke | g | Dämpfung auf f_open, 2 f_open, … | Rest-Anteil für Ersatz | Gegenprobe |
|------|------|------|------|------|
| 0 % | – | keine: nichts wird maskiert | – | – |
| 50 % | 0,90 | 20 dB | 37,5 % | 14 dB |
| **75 % (Werk)** | 0,968 | 30 dB | 25 % (wie 2.3) | 20 dB |
| 100 % | 0,99 | 40 dB | 18,75 % | 26 dB |

Der Rest-Anteil ist auf 10…60 % begrenzt. In den synthetischen Testszenen verhalten sich 75 %
ohne Messung und 75 % mit Messung an der Nennstimmung gleich (die Ausgabe verlässt die klingende
A-Saite nach 23 ms); 0 % maskiert nichts und ergibt so viele Noten wie der ausgeschaltete Schalter.

### Abklingfenster

- Das Fenster zählt ab dem Hop, in dem der **Tracker die leere Saite verlässt**
  (`afterOpenHops`). Ist es abgelaufen, wird der Wächter entschärft, auch wenn die Saite noch
  klingt. Wie in 2.3 endet er auch früher, wenn die Saite verklungen ist (unter 0,3 % der Energie
  für 30 Hops).
- **Pro Saite skaliert:** Mit gemessenen Ausklingzeiten wird das Fenster einer Saite mit
  `decayMs` ÷ Mittel der gemessenen Saiten multipliziert, begrenzt auf 0,5×…2× (tiefe Saiten
  klingen länger). Ohne Messung gilt der eingestellte Wert für alle Saiten.
- **`decayActive()`** („OpenStringDecayActive“): Der Tracker hat die leere Saite verlassen, sie
  macht noch mindestens 1 % der Energie aus, und ihre Energie liegt höchstens 20 dB unter der
  Out-Schwelle (`kNoiseUnderOutDb`). Dann gilt f_open als bekannte Störfrequenz.
- Test „decay window, scaled per string“: 82 maskierte Hops bei 100 ms, 1182 bei 2500 ms und 152
  bei 100 ms auf einer eingemessenen, lang klingenden Saite.

### Re-Trigger

Ein neuer Strich auf der leeren Saite selbst hebt die Maske sofort auf (danach 60 ms keine Maske).
Wie leise er sein darf, wählt `bleedRetrigger`:

| Stufe | Anstieg des ganzen Signals in 40 ms | davon mehr als der Rest |
|------|------|------|
| Niedrig | 9 dB | 6 dB |
| **Mittel** (Werk, wie 2.3) | 6 dB | 4 dB |
| Hoch | 4 dB | 2,5 dB |

In den Testszenen erscheint die neu angestrichene leere Saite nach 30,1 ms (Niedrig) bzw. 28,8 ms
(Mittel, Hoch) wieder als Note.

### Summenfrequenz

1. **Wann:** nur während der Maske, wenn die Schätzung des zweiten Detectors auf dem
   Kammfilter-Signal nicht klar ist (Klarheit < 0,8 oder auf der leeren Saite), und dann nur
   jeden 4. Hop (`kSumEvery`).
2. **Spektrum:** die letzten 2048 Samples des Kammfilter-Ausgangs (`kSumSize`; leere Saite samt
   Obertönen schon entfernt), Hann-Fenster, FFT aus `core/Fft.h`.
3. **Spitzen:** die sechs stärksten Spitzen (`kSumPeaks`) oberhalb von f_open + tiefster Ton; jede
   höchstens 10 dB unter der stärksten im Bereich und 15 dB über dessen Median (eine Linie, kein
   Rauschen).
4. **Gegenprobe:** f_target = f_sum − f_open zählt, wenn es im Tonumfang liegt, nicht innerhalb
   30 Cent der leeren Saite oder eines ihrer Teiltöne, und wenn das Restspektrum bei f_target und
   2 · f_target Energie hat: innerhalb `crossDb` der Spitze (20 dB bei 75 %) und 10 dB über dem
   Median.
5. **Ersatz:** Zwei Analysen hintereinander auf derselben Note (innerhalb eines halben Halbtons)
   machen f_target zum Kandidaten. Die Note ersetzt die Schätzung aber nur, wenn der zweite Detector,
   auf diese Periode gelenkt, das Kammfilter-Signal dort mit Klarheit ≥ 0,8 periodisch findet.

**Warum so vorsichtig:** Auf den Aufnahmen des Geigers zeigte eine Summenfrequenz allein in
**215 von 219 Fällen** auf eine falsche Note. Ein Piezo ist nahezu linear und erzeugt kaum Energie
bei f_open + f_target. Deshalb wählt die
Summenfrequenz nur unter den Perioden, die das Signal ohne leere Saite wirklich hat. Auf echten
Daten ersetzt sie damit praktisch nie: Die Arbeit macht der Kammfilter, die Werte werden
protokolliert. Auch in der verrauschten Testszene bestätigt die Gegenprobe 409 Mal und ersetzt
keinmal.

### Protokoll in der Diagnose-Aufnahme

`Engine::Meter` bekommt `bleedDecay`, `bleedOpenHz`, `bleedSumHz`, `bleedTargetHz` und
`bleedTargetOk`. Die Hop-Zeile von `DiagRing` bleibt bei 72 Byte: Sie speichert zwei 16-Bit-Werte in
1/100 Halbton (A4 = 440 Hz): `bleedOpen` (f_open, nur solange `decayActive()`) und `bleedSum`
(f_sum; negativ, wenn f_target die Gegenprobe nicht bestand). Die Datei `tracking.csv` hat fünf neue
Spalten (Kapitel 5.13): `open_string_decay_active`, `detected_fopen_hz`, `detected_fsum_hz`,
`calculated_ftarget_hz` (die Differenz der beiden gespeicherten Werte, leer, wenn einer fehlt) und
`ftarget_confirmed`.

### Einordnung, Kosten und Bedienung

- **Im Ablauf:** `Engine::process` ruft `bleed.setOptions(settings)` einmal pro Audioblock, wenn
  der Schalter an ist; ohne Änderung kehrt die Funktion nach einem Vergleich zurück. In
  `analyseHop` bleibt alles an seinem Platz (`bleed.push` Schritt 6, `bleed.decide` Schritt 8);
  nach der Ausgabestufe kommen die Protokollwerte in die Messwerte (Kapitel 4).
- **Kosten:** Der Kostentest „bleed 2.3: cost“ misst auf dem integrierten Stand 26 µs pro Hop ohne
  und 33 µs mit Leersaiten-Dämpfung (eine Szene, in der 680 von 1943 Hops maskiert sind; Linux,
  Release). Die FFT mit 2048 Punkten läuft höchstens jeden 4. Hop und nur in den Hops, in denen der
  Kammfilter allein keinen klaren Ton findet.
- **Bedienung:** Im Fenster „Tracking-Filter“ (Spalte Erkennung) stehen unter
  „Leersaiten-Dämpfung“ drei Unterzeilen: „Stärke“ (0–100 %, 75 %), „Abklingfenster“
  (100–2500 ms, 900 ms) und „Re-Trigger“ mit Niedrig/Mittel/Hoch. Sie sind gedimmt und gesperrt,
  solange die Leersaiten-Dämpfung aus ist; das Fenster wird dafür 576 statt 486 Pixel hoch.
- **MIDI:** `bleedStrength`, `bleedWindowMs` (Regler) und `bleedRetrigger` (Auswahl), Kapitel 6.

### Messungen und Grenzen

- **Einmess-Aufnahmen** mit den Einstellungen aus der Diagnose und eingeschalteter
  Leersaiten-Dämpfung: **Fehltöne 41 (2.3.1) → 39 (2.4)**.
- **Diagnose-Mitschnitt** des Geigers: Die Töne unter B2 bleiben bei **10** (2.3.1 hatte sie von
  18 auf 10 gesenkt).
- **±15 Cent nur mit Messung:** Nicht eingemessene Saiten behalten die 0,35 Halbtöne von 2.3. Bis
  das Einmessen der 1. Lage (8.3) integriert ist, füllt kein Programmteil `stringCal`; es gelten
  also überall die Nennstimmung und ein unskaliertes Abklingfenster.
- **Das Abklingfenster zählt ab dem Verlassen der leeren Saite**, nicht ab dem Ende des Strichs.
- **Die Summenfrequenz ersetzt auf echten Daten praktisch nie** (siehe oben). Sie ist eine
  Gegenprobe und ein Protokollwert, kein eigener Erkennungsweg.

::: hinweis
**Abweichungen von der Spezifikation:** (1) Die Spezifikation wollte bei einer dominanten
Summenfrequenz den Zielton direkt ausgeben; der Code verlangt zusätzlich die Periodizität im
Kammfilter-Signal (die Messung oben). (2) Sie wollte die Unterdrückung nur für eingemessene Saiten;
der Code behält für die übrigen das Verfahren von 2.3. (3) Der Auslöser bleibt der Anschlag aus
2.3 (der Rest steigt um 6 dB in 40 ms, Kapitel 5.7); ein eigener Zustandsautomat ist nicht
dazugekommen. Die Frage, welcher Weg bei Widerspruch gewinnt, ist damit entschieden: der Kammfilter.
:::

## Einmessen der 1. und 3. Lage und Piezo-EQ {#v24-einmessen}

::: spez
**Stand: Spezifikation, wird nach der Integration ergänzt.** Dieser Teil von 2.4 ist noch nicht
integriert. Im Repository stehen bisher nur seine Felder (`stringCal`, `piezoTame`,
`lowPresenceDb` in `core/Types.h`); der Abschnitt beschreibt die technische Spezifikation.
Dateinamen, Konstanten und Messwerte folgen nach der Integration.
:::

**Ziel:** Piezos erzeugen auf den hohen Saiten schrille Resonanzen (2,8–4,5 kHz), während ein
statischer Höhen-Cut die tiefen Saiten (G, C, F, B♭) dumpf macht. Durch Einmessen der 1. und 3. Lage
auf allen Saiten soll VioLogic Saite und Lage am Klang erkennen und einen dynamischen EQ steuern.

**Erweitertes Einmessen:** Pro Saite (4- bis 7-Saiter) 1. Lage (mit leerer Saite) und 3. Lage.
Gespeichert pro Referenzpunkt:

- exakte Grundfrequenz f0 und reale Ausklingzeit der leeren Saiten (die Datenbasis für die
  Leersaiten-Unterdrückung: `stringCal[]`),
- spektraler Fingerabdruck: Spectral Centroid, High-Frequency Ratio (Energie über 2,5 kHz relativ
  zum Grundton), Obertonverhältnis 2·f0 bis 8·f0.

**A/B-Referenzmatrix:** Dieselbe Tonhöhe kommt in der 3. Lage auf einer tieferen, dickeren Saite
(wärmer, steilerer Obertonabfall) und in der 1. Lage auf der nächsthöheren Saite (heller) vor.
VioLogic vergleicht Live-Spektrum und Tonhöhenkontext der letzten 3–5 Noten mit beiden Profilen und
berechnet einen geglätteten **String-Brightness-Index** von 0 (tiefe Saite, warme Lage) bis 1 (hohe
E-Saite, scharfer Strich).

**Audio-EQ (nur Ausgang):**

| Filter | Bereich | Steuerung |
|---|---|---|
| Piezo-Harshness-Cut (Glocke) | 2,8–4,2 kHz, Q ≈ 2, 0 bis −9 dB | proportional zum Brightness-Index × `piezoTame` |
| High-Shelf („Air“) | ab 6,5 kHz, 0 bis −6 dB | nur bei hohen, obertonreichen Tönen |
| Low-String Presence (Peak) | 1,8–2,8 kHz, 0 bis +6 dB | invers zum Brightness-Index, `lowPresenceDb` |

Dazu eine Live-Anzeige der geschätzten Saite und Lage (etwa „D-Saite / 3. Lage“).

::: inferenz
Die strikte Trennung „EQ nur auf dem Ausgang“ folgt dem Muster, das der Code seit 1.5 für den
Harmonizer pflegt: Die Analyse bekommt ihr eigenes, unverändertes Signal (der Harmonizer liest sogar
das Signal *vor* der Verstärkung, Kapitel 4). Ein EQ vor der Erkennung würde die Klarheitswerte und
damit alle eingemessenen Schwellen verschieben. Der EQ wird also hinter `Harmonizer::process` bzw. im
trockenen Pfad liegen; die Filterkoeffizienten müssen ohne Allokation und mit geglätteten Parametern
(gegen Zipper-Geräusche) im Audio-Thread nachgeführt werden, wie die High-Cut-Kurve (25 ms).
:::

## Auto-Scale {#v24-autoscale}

Mit der Harmonie-Quelle **„Auto-Scale“** (`harmonySource = AutoScale`) bestimmt VioLogic die
Tonart laufend aus den zuletzt gespielten Noten, und die diatonischen Harmoniestimmen (MIDI und
Audio) folgen ihr. Code: `core/AutoScale.h/.cpp` (`vm::AutoScale`), in der Engine
`autoScaleHop`, `keyed` und `fillAutoMeter`, die neue Regel R5e der Ausgabestufe und das Fenster
`app/AutoScalePanel.h/.cpp`.

### Der Tonart-Finder

- **Was er hört:** die Noten des Trackers (die Ereignisse des Hops), **vor** dem Tonart-Filter der
  Ausgabestufe – ein Filter auf die gefundene Tonart darf diese Tonart nicht festhalten, indem er
  die Töne einer Modulation verschluckt.
- **Fenster:** die letzten 8…16 Noten (`autoScaleNotes`) als Tonklassen-Histogramm in einem Ring
  fester Größe (`kMaxNotes = 16`). Gewicht einer Note = Dauer (bis 0,25 s linear, darüber mit der
  Wurzel, höchstens 2,5) × Akzent (Pegel in den ersten 30 ms gegen das laufende Mittel, 0,6…1,5) ×
  Alter (älteste Note des Fensters 0,6, neueste 1,0).
- **Kandidaten:** 12 Grundtöne × 6 Skalen = 72; die Skalen sind die Indizes 0, 5, 1, 4, 7, 8 aus
  `scale::kScales` (Dur, natürliches Moll, Dorisch, Mixolydisch, harmonisches und melodisches
  Moll, `kModes`).
- **Wertung:** Anteil des Fenstergewichts in der Skala + 0,35 × Tonart-Profil (Grundton 1,
  Quinte 0,6, Terz 0,5, Leitton in harmonisch/melodisch Moll 0,35, die Farbe der Skala – dorische
  Sexte, mixolydische Septime – 0,3, übrige Skalentöne 0,25) + 0,8 × Grundton-Indizien (der Ton,
  auf dem eine Phrase endet, 0,6; der erste Ton 0,3; lange Töne ab 0,6 s 0,3; der tiefste Ton 0,3;
  auf der Quinte je ein Viertel davon). Erst die Indizien trennen Tonarten mit denselben Tönen
  (D-Dur, h-Moll, e-Dorisch, A-Mixolydisch).
- **Sicherheit** (0…1): Softmax über die 72 Wertungen; die Sicherheit einer Tonart ist die Summe
  aller Kandidaten mit **derselben Tonmenge**. Für die Harmonie sind diese gleich (die Stimmen
  zählen Stufen in dieser Tonmenge), ihr gegenseitiger Zweifel ist also kein Zweifel an den Tönen.
- **Hysterese:** Ein Wechsel braucht mindestens 6 gehörte Noten (`kMinNotes`), eine Sicherheit
  ≥ `autoScaleConfidence`, einen Vorsprung von 0,08 (`kMargin`) vor der geltenden Tonart, die
  zusätzlich 0,03 Bonus hat (`kBias`), und – wenn sich die Tonmenge ändert – mindestens zwei Töne
  im Fenster, die nur die neue Tonart hat, mit zusammen mindestens 0,6 Dauergewicht. Das alles muss
  bei zwei Entscheidungen hintereinander gelten, die zu verschiedenen Noten gehören. Entschieden wird
  nur am Anfang einer Note und am Ende einer Phrase (Pause ≥ 0,2 s, `kPhraseRestSec`), nie mitten in
  einem klingenden Ton. Ein einzelnes Fis in C-Dur oder chromatische Durchgänge wechseln deshalb nie.
- **Start und Lock:** Bis genug Noten gehört sind, gilt die eingestellte Tonart (`keyRoot`,
  `scaleMode`); eine neue Wahl dort startet den Finder von ihr neu. `prepare()` (neue Abtastrate,
  neuer Puffer) behält die gefundene Tonart. Mit „Lock Scale“ bleibt die geltende Tonart, es wird
  nichts entschieden.
- **Echtzeit:** feste Größen, keine Allokation; gerechnet wird nur an Notenanfängen und
  Phrasenenden. Der Kostentest misst 2200 Noten in 10,9 ms, also etwa 5 µs pro Note.

### Einbindung: eine Kopie der Einstellungen mit der gefundenen Tonart

`Engine::autoScaleHop(s, levelDb)` läuft in `analyseHop` direkt **vor** `stage.process` und füttert
den Finder mit den Ereignissen des Hops. Die Ausgabestufe bekommt danach nicht mehr `s`, sondern
`keyed(s)`: bei Auto-Scale eine Kopie der Einstellungen, in der `keyRoot` und `scaleMode` durch die
gefundene Tonart ersetzt sind (sonst `s` selbst). Dasselbe gilt für die beiden anderen Aufrufe der
Ausgabestufe (`silenceOutput` und das Beenden). Daraus folgt:

- Die **MIDI-Harmonie** (R4) rechnet in der gefundenen Tonart. Ein Wechsel durch Auto-Scale ist
  für die Ausgabestufe ein gewöhnlicher Tonartwechsel und folgt dessen Regeln (R5a tauscht die
  klingende Harmonie, R8f leert den Nachklang).
- Der **Audio-Harmonizer** folgt von selbst, denn er nimmt seine Stimmen aus den Harmonienoten der
  Ausgabestufe.
- **Tonart-Filter und Pentatonik-Filter** benutzen ebenfalls die gefundene Tonart (wie bei
  externen Chords die Akkord-Skala). Weil der Finder vor dem Filter hört, bleiben Modulationen
  trotzdem hörbar.
- Der `ChordTracker` und alles andere behalten die Einstellungen des Nutzers; externe Chords wirken
  bei Auto-Scale nicht. Im Double-String-Modus ist Auto-Scale aus wie die externen Chords
  (`DoubleString::restrict`).
- **Neue Regel R5e:** Fällt ein Wechsel auf den Anfang einer Note, ruft die Engine vor
  `stage.process` `stage.keyFollowsNote()`. Dann tauscht R5a die ausklingende Harmonie nicht mehr
  aus; sie endet mit ihrer Note, und die Harmonie der neuen Note entsteht in der neuen Tonart. Ohne
  diese Regel entstünden Harmonienoten der Länge null.

::: hinweis
**Nicht über den Akkord-Kontext:** Vor der Integration lag der Weg der externen Chords nahe
(`chord::Context`, `setChord`, R9). Auto-Scale benutzt ihn nicht: Es reicht die gefundene Tonart als
„feste Tonart“ an die Ausgabestufe weiter. So gelten genau die Regeln eines Tonartwechsels von Hand,
und für Auto-Scale war nur die eine Regel R5e nötig.
:::

### Anzeige, Bedienung, Speichern

- **Messwerte:** `Engine::Meter` bekommt `autoRoot` (−1 = aus), `autoMode`, `autoConfidence`,
  `autoLocked`, `autoNotes` (`fillAutoMeter` nach jedem Hop); `AudioHost::Meters` trägt sie als ein
  gepacktes Atomic (`mAutoKey`) zum Fenster (`LiveFrame`).
- **Harmonie-Quelle:** dritter Eintrag „Auto-Scale“. Rechts daneben steht die gefundene Tonart mit
  Sicherheit, „D-Dur · 82 %“, eingerastet „D-Dur · Lock“; Molltonarten mit kleinem Grundton
  („f♯-Moll“), bei wenig Platz kürzer („E dor.“, „a harm.“). Ein **Klick** darauf rastet ein oder löst
  (derselbe Weg wie der MIDI-Schalter).
- **„…“ bei Auto-Scale** öffnet `AutoScalePanel` (380 × 330): „Confidence-Schwelle“ (30–95 %,
  Doppelklick 60 %), „Analysefenster“ (8–16 Töne, Doppelklick 12), „Lock Scale“ (Aus/An), die
  Live-Zeile „Erkannt: D-Dur · 82 %“ und ein kurzer Hinweis. Bei externen Chords öffnet „…“ wie
  bisher das Akkord-Fenster.
- **Performance-Ansicht:** „Harmonie-Quelle: Auto-Scale · D-Dur · 82 %“.
- **MIDI:** neu `harmonySourceChoice` („Harmonie-Quelle (Fest / Extern / Auto-Scale)“, Auswahl über
  alle drei Quellen) und `autoScaleLock` („Lock Scale (Auto-Scale)“, Schalter). Die alte Kennung
  `harmonySource` bleibt der Fußschalter „Externe Chords“ (seit 2.1): an = externe Chords, aus =
  feste Tonart nur, wenn vorher externe Chords aktiv waren. Ein Controller auf 127 darf mit einer
  alten Zuweisung nicht plötzlich Auto-Scale wählen.
- **Speichern:** `autoScaleConfidence` und `autoScaleNotes` im Sound-Preset; „Lock Scale“ nicht.
  Eine Datei mit `harmonySource=2` lädt 2.3 als „Externe Chords“.

### Messungen und Grenzen

- **Tests** (8 Gruppen): Jede der sechs Skalen wird aus einer Phrase nach 7 bis 9 Noten gefunden
  (Sicherheit 0,88–0,99). C-Dur → G-Dur kippt bei Note 10 der Modulation (zwei Fis, Sicherheit
  0,89), aber nicht bei einem einzelnen Fis; chromatische Durchgänge wechseln nicht. Durch die ganze
  Engine: kein Fis in der Harmonie vor der Modulation, danach das letzte D mit Fis harmonisiert,
  keine Harmonienoten der Länge null, der Tonart-Filter lässt nach dem Wechsel Fis durch, die
  Audio-Stimme liegt +4 Halbtöne.
- **Unverändert ohne Auto-Scale:** Alle neuen Wege hängen an der Harmonie-Quelle; R5e wirkt nur,
  wenn die Engine ihr Merkmal setzt. Die MIDI-Ausgabe der Einmess-Aufnahmen und des
  2.3-Diagnose-Mitschnitts ist byte-gleich mit der 2.4-Basis.
- **Echtes Spiel:** Der Diagnose-Mitschnitt von 2.3 (434 s) mit Auto-Scale nachgespielt ergibt 13
  Tonartwechsel, meist zwischen verwandten Tonarten (D-Dur/h-Moll, G-Dur/G-Mixolydisch,
  D-Dur/G-Dur). Das ist plausibel; ob es musikalisch passt, muss der Geiger live beurteilen.
- **Grenzen:** Tonarten mit denselben Tönen unterscheidet nur die Indizien-Wertung; für die
  Harmonie ist das gleich, für die Anzeige und die Dreiklänge von harmonisch/melodisch Moll nicht.
  Wie schnell eine Modulation übernommen wird, hängt vom Analysefenster ab (8 schneller, 16 ruhiger).

## Zielton- und Intonationsanzeige {#v24-intonation}

Unter der großen Note zeigt eine Nadel, wie weit der Ton vom **Zielton** entfernt ist – ohne das
Vibrato, wahlweise gegen die gleichstufige Stimmung oder rein in der aktiven Tonart. Code:
`core/Intonation.h/.cpp` (`vm::Intonation`, die Messung), in der Engine `tuneHop` und
`intonationKey`, und `app/IntonationView.h/.cpp` (`IntonationMeter`, die Anzeige).

### Die Messung

`Engine::tuneHop` läuft in `analyseHop` **nach `fillChordMeter()`**, also in jedem Hop (~750 pro
Sekunde), mit der Tonhöhe des Detectors aus der Tracker-Eingabe. Sie zählt, wenn der Pegel über
der In-Schwelle liegt oder der Tracker eine Note hält.

- **Vibrato getrennt:** Zwei gleitende Mittelwerte hintereinander, über 1/6 s und 1/4,8 s, haben
  Nullstellen bei 6 und 4,8 Hz. Von einem Vibrato ±40 Cent zwischen 4,5 und 7 Hz bleiben im Mittel
  höchstens 1,2 Cent (gemessen: 6 Hz 0,0, 4,5 Hz 0,8, 7 Hz 1,2 Cent). Das zweite Mittel beginnt erst,
  wenn das erste eine volle Periode hat; die ersten ~167 ms eines Tons gilt die Messung als nicht
  eingeschwungen (`settled`). Getrennt davon: der Ausschlag jetzt (`excursion`) und die
  Vibrato-Breite (halbe Spitze-Spitze aus einem Effektivwert mit 250 ms Glättung, `vibrato`).
- **Zielton mit Hysterese:** sofort neu nach einer Pause über 120 ms, bei einem Anschlag des
  Trackers (`onset`), bei einem Sprung über 0,85 Halbtöne, der 20 ms hält, oder einem Schritt über
  0,7 Halbtöne, der 50 ms hält. Ein langsames Gleiten verschiebt ihn, sobald das Mittel 0,62
  Halbtöne entfernt ist. Ein Vibrato von ±40 Cent nahe der Halbtongrenze ändert nichts; Lücken bis
  120 ms behalten alles.
- **Zustand:** „sauber“ innerhalb ±5 Cent (`kInTuneCents`), bleibt es bis 6 Cent (1 Cent
  Hysterese gegen Flackern), sonst „zu hoch“ oder „zu tief“.
- **Bezug:** Die Engine misst immer temperiert und gibt zusätzlich den Abstand der reinen Stufe mit
  (`justOffset`); das Fenster wählt den Bezug. „Rein (Tonart)“ misst jede Skalenstufe als
  5-Limit-Intervall über dem Grundton der aktiven Tonart: 1/1, 16/15, 9/8, 6/5, 5/4, 4/3, 45/32,
  3/2, 8/5, 5/3, 9/5, 15/8. Töne außerhalb der Skala und Messungen ohne Tonart bleiben temperiert.
  Der Kammerton gilt: gemessen wird ab `a4Hz`, und die Zielfrequenz kommt von dort.
- **Aktive Tonart** (`Engine::intonationKey`): bei fester Tonart `keyRoot`/`scaleMode`; bei
  externen Chords die Akkord-Skala aus dem Kontext des `ChordTracker` (ihr Grundton ist die Tonika);
  bei **Auto-Scale die gefundene bzw. eingerastete Tonart** – vor dem ersten Lauf die feste.
- **Weg zum Fenster:** `Intonation::pack()` packt die Messung in ein `uint64_t` (Note, Merkmale,
  Grundton; Cent, reiner Abstand und Vibrato auf 0,01 Cent). Es geht als `Engine::Meter::tune` →
  `AudioHost::Meters::tune` (ein Atomic) → `LiveFrame::tune` und kommt nie zerrissen an.
- **Kosten:** etwa 45 ns pro Hop.

::: hinweis
**Warum in der Engine und nicht im Fenster:** Vor der Integration lag nahe, die Anzeige im
Message-Thread aus den 30 Bildern pro Sekunde zu rechnen. Jedes Bild trägt aber nur den Messwert
des *letzten* Hops; ein Vibrato von 6 Hz, mit 30 Hz und schwankendem Takt abgetastet, lässt sich
nicht sauber mitteln, und ein Tonwechsel käme bis zu ein Bild plus Wartezeit später. In der Engine
kostet dieselbe Rechnung ein paar Dutzend Operationen pro Hop.
:::

### Die Anzeige

- **Skala** −50…+50 Cent mit einem Fenster ±5 Cent. Die Nadel zeigt das vibratofreie Mittel:
  smaragdgrün, wenn sauber, bernsteinfarben sonst, grau, solange nicht eingeschwungen; jenseits von
  ±50 Cent eine Pfeilspitze am Rand. Das helle Band um die Nadel ist die Vibrato-Breite.
- **Wertzeile:** ▲ „zu hoch“ / ▼ „zu tief“ / ● „sauber“ (gezeichnet, keine Schriftzeichen) und die
  Cent-Zahl groß in der Zustandsfarbe. **Infozeile:** der Bezug („Temperiert“, „Rein über C“,
  „Temperiert (außer Tonart)“, „Rein: keine Tonart“), „Vibrato ±NN ct“, wo Platz ist, und die
  Zielfrequenz.
- **Hauptfenster:** eine deckende Fläche über dem Stimmband der Live-Anzeige
  (`LiveDisplay::tuningArea()`, unter der großen Note, über „MIDI-Note …“, 202 × 60 logische Pixel,
  im Vollbild mitskaliert). Solange sie zu sehen ist, ist die große Note der **Zielton**.
- **Performance-Ansicht:** im unteren Teil des Feldes „Ton“ (45 %, 50–110 Pixel) statt der
  Zeile mit Cent und Hz; auch dort ist die große Note der Zielton.
- **Klick auf die Anzeige:** Menü „Bezug: Temperiert“, „Bezug: Rein (Tonart)“,
  „Intonationsanzeige ausblenden/einblenden“. Ausgeblendet bleibt die Fläche als durchsichtiges
  Klickziel liegen, durch das die alte Stimmzeile zu sehen ist – die Spalten und die zehn
  Schaltflächen der Performance-Ansicht sind voll, einen anderen Platz für den Schalter gibt es nicht.
- **Speichern und MIDI:** App-weit `intonationShow` (an) und `intonationReference` (Temperiert) in
  der Einstellungsdatei, nicht in Presets. MIDI-Parameter „Intonationsanzeige“ (`intonationShow`,
  Schalter) und „Intonation: Bezug (Temperiert / Rein)“ (`intonationReference`, Auswahl).
- **Demo-Modus** (`--demo`): Die Demo-Noten liegen leicht daneben (sauber, zu hoch, zu tief), für
  Bildschirmfotos. Die Layout-Prüfung verlangt, dass die Anzeige genau auf `tuningArea()` liegt,
  unter der Note und in deren Spalte, mindestens 160 × 50 groß.

### Messungen und Grenzen

- **Tests** (7 Gruppen): stehende Töne (+3 Cent sauber, ±12 Cent zu hoch/tief); Vibrato 4,5–7 Hz
  ±40 Cent ohne Flackern und mit der Breite auf 15 % genau; ein Namenwechsel nach 18,7 ms bei
  Sprüngen und nach 49,3 ms bei einem 25 Cent zu tiefen Halbtonschritt, mit genau einem Neustart;
  ein Oktavfehler von 12 ms ändert nichts. Rein: E4 in C-Dur liegt 13,7 Cent unter temperiert, ein
  reines E4 zeigt „Rein“ 0 Cent. Kammerton 442: ein Ton mit 442 Hz zeigt 0 Cent, mit 440 als
  Kammerton +7,85 Cent. Durch die ganze Engine: Ein Vibrato-E4 mit +2 Cent ist in jedem Block sauber,
  der Schritt E4 → Fis4 wird nach 21,3 ms gelesen.
- **Unverändert:** Die Messung sendet nichts; die MIDI-Ausgabe der Einmess-Aufnahmen ist byte-gleich
  mit der Basis.
- **„Verzögerungsfrei“** heißt im Code: Der **Name** folgt nach 20 ms (Sprung) bzw. 50 ms (Schritt)
  oder sofort bei einem Anschlag. Die **Nadel** zeigt ein Mittel über etwa eine Vibrato-Periode
  (Gruppenlaufzeit ≈ 190 ms), wie es die Spezifikation mit dem „gleitenden Mittelwert“ verlangt.
- **Grenzfall:** Ein Vibrato breiter als ±45 Cent, dessen Mitte mehr als etwa 40 Cent neben der
  Note liegt, kann den Zielton gelegentlich kippen; der Ton ist dann ohnehin fast einen Viertelton
  daneben.
- **Rein** ist 5-Limit über der Tonika: die kleine Septime 9/5, der Tritonus 45/32. Mit externen
  Chords ist die Tonika der Grundton der Akkord-Skala; die Ziele sind also auf den klingenden Akkord
  gestimmt.
- Die Anzeige ist **ab Werk eingeschaltet** – anders als die neuen Klang-Funktionen, denn sie ändert
  nichts am Klang.

## Was noch aussteht

- **Einmessen der 1. und 3. Lage und Piezo-EQ** (8.3): Integration; danach füllt das Einmessen
  `stringCal`, und die Leersaiten-Unterdrückung arbeitet mit ±15 Cent und skalierten Fenstern.
  Dann sind Kapitel 5.9 (Einmess-Schritte, Profimodus-Bericht), Kapitel 4 (wo der EQ im Signalweg
  liegt), Kapitel 6 und Anhang B zu ergänzen.
- **Am Instrument zu prüfen** (der Code ist nur synthetisch und mit Aufnahmen geprüft): ob die
  Auto-Scale-Wechsel zur Musik passen und wie schnell sie einer Modulation folgen; ob die Nadel bei
  weitem Vibrato ruhig bleibt und auf der Bühne lesbar ist; wie sich Stärke, Abklingfenster und
  Re-Trigger auf der eigenen Geige anfühlen.
- **CHANGELOG-Abschnitt 2.4.0** und die Messwerte der Einmess-Aufnahmen für alle vier Teile.
- Danach: `tools/build-docs.sh` neu ausführen.
