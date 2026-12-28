# Versionen 2.4 bis 2.6 {#version-24}

::: kapitelvorspann
Version 2.4 hat vier Schwerpunkte: eine stärkere **Leersaiten-Unterdrückung** mit
Summenfrequenz-Rechnung, ein **Einmessen der 1. und 3. Lage** mit einem lagenabhängigen
**Piezo-EQ** auf dem Audio-Ausgang, **Auto-Scale** (die Tonart aus den gespielten Noten) und eine
**Zielton- und Intonationsanzeige**. Dazu kommt diese Dokumentation. Stand dieses Kapitels ist der
13.12.2026: Alle vier Teile sind integriert und hier nach dem Code beschrieben.
:::

## Überblick und neue Einstellungen

| Teil | Stand | Code | Tests |
|------------|------|------------------|----------|
| Leersaiten-Unterdrückung mit Summenfrequenz (8.2) | integriert | `core/BleedGuard.*`, neu `core/Fft.h`; `core/DiagRing.h`, `core/DiagExport.h`; `app/TrackingPanel.*` | `tests/test_bleed24.h`, 7 Gruppen „bleed 2.4“ |
| Einmessen 1./3. Lage, Piezo-EQ (8.3) | integriert | neu `core/StringTone.*`, `core/PiezoEq.*`, `core/CalibrationTone.cpp`; `core/Calibration*`, `Engine::renderVoices`; `app/AudioPanel.*` | `tests/test_24e.h`, 10 Gruppen „tone 2.4“, „piezo EQ 2.4“, „string data 2.4“ |
| Auto-Scale (8.4) | integriert | neu `core/AutoScale.*`, `app/AutoScalePanel.*`; Regel R5e in `core/OutputStage.*` | `tests/test_24s.h`, 8 Gruppen „auto-scale 2.4“ |
| Zielton- und Intonationsanzeige (8.5) | integriert | neu `core/Intonation.*`, `app/IntonationView.*` | `tests/test_24t.h`, 8 Gruppen „intonation 2.4“ |

Leersaiten-Unterdrückung, Auto-Scale und Intonationsmessung hängen sich in `Engine::analyseHop`
ein, der Saiten-Schätzer und der Piezo-EQ direkt dahinter in `Engine::process` (Kapitel 4). Was
ausgeschaltet ist, rechnet nicht; Schätzer und EQ laufen nur mit dem Audio-Harmonizer. Mit allen
vier Teilen laufen **236 Testgruppen** fehlerfrei (Linux, Release-Build, im Rahmen dieser
Dokumentation geprüft). Die Werkseinstellungen ändern keine Note: Auf dem zusammengeführten Stand
ist die MIDI-Ausgabe aller 46 Einmess-Aufnahmen mit den Werkseinstellungen byte-gleich mit 2.3.1.
Leersaiten-Dämpfung und Audio-Harmonizer (und mit ihm der Piezo-EQ) sind ab Werk aus. Den Klang
eines eingeschalteten Harmonizers ändert 2.4 dagegen mit Absicht: Die Spezifikation legt die
Werkswerte des Piezo-EQ auf 65 % und +2 dB fest, und mit ihnen starten auch alte Presets. Das ist
eine bewusste Ausnahme von der Regel, dass neue Funktionen mit dem alten Verhalten starten (8.3).

Die neuen Felder und wo sie gespeichert werden:

| Feld | Bereich, Voreinstellung | Gespeichert | Bedeutung |
|-------------|------------|--------------|--------------------|
| `bleedStrength` | 0…1, 0,75 | Geigen-Preset | „Stärke“: Tiefe des Kammfilters, Ersetzungsschwelle, Gegenprobe (8.2) |
| `bleedWindowMs` | 100…2500 ms, 900 | Geigen-Preset | „Abklingfenster“: so lange nach dem Verlassen gilt die leere Saite als bekannte Störfrequenz und läuft die Summenfrequenz-Suche |
| `bleedRetrigger` | 0/1/2 (Niedrig/Mittel/Hoch), 1 | Geigen-Preset | „Re-Trigger“: wie leise ein neuer Strich auf der leeren Saite sein darf |
| `StringCal { openHz, decayMs }`, `stringCal[7]` | 0 = nicht gemessen | Geigen-Preset (eigener Schlüssel) | gemessene Frequenz und Ausklingzeit (−40 dB) jeder leeren Saite, je absoluter Saite (Index 0 = B♭1 … 6 = E5); das Einmessen füllt sie (8.3) |
| `tone::Print`, `stringTone[7][2]` | nicht gemessen | Geigen-Preset (eigener Schlüssel) | Klang-Fingerabdruck jeder Saite in der 1. und 3. Lage, Index wie `stringCal` (8.3) |
| `harmonySource` | neu Wert 2 = `AutoScale` | Sound-Preset | dritte „Harmonie-Quelle“; 2.3 liest den Wert 2 als 1 (Externe Chords) |
| `autoScaleConfidence` | 0,3…0,95, 0,6 | Sound-Preset | „Confidence-Schwelle“ für einen Tonartwechsel |
| `autoScaleNotes` | 8…16, 12 | Sound-Preset | „Analysefenster“ in Noten |
| `autoScaleLock` | an/aus | nicht gespeichert | „Lock Scale“; bleibt beim Laden eines Sound-Presets nur, wenn beide Presets Auto-Scale mit derselben Start-Tonart nutzen (8.4) |
| `intonationShow` | an | App-weit (`AppSettings`) | Intonationsanzeige ein-/ausgeblendet |
| `intonationReference` | 0 = Temperiert, 1 = Rein (Tonart) | App-weit (`AppSettings`) | „Bezug“ der Anzeige |
| `piezoTame`, `lowPresenceDb` | 0…1, 0,65 bzw. 0…+6 dB, +2 | Sound-Preset | „Piezo Harshness Tame“ und „Low-String Presence“ des Piezo-EQ (8.3) |

Der Schalter „Leersaiten-Dämpfung“ (`bleedSuppression`) gehört seit 2.3 zum Geigen-Preset, seine
drei neuen Optionen ebenso (`inProfile` in der Feldtabelle von `core/SettingsText.cpp`). Damit hat
ein Geigen-Preset 19 Werte (`kProfileFieldCount`), davon 17 Tabellenfelder; ein Sound-Preset ändert
keinen davon. Die Saitendaten des Einmessens (`stringCal`, `stringTone`) gehören ebenfalls zum
Geigen-Preset, stehen aber außerhalb der Feldtabelle unter eigenen Schlüsseln. Alte Dateien ohne
die neuen Schlüssel laden die Voreinstellungen, die sich wie 2.3 verhalten. Hat zuletzt eine
Version vor 2.4 die Einstellungsdatei geschrieben, vergleicht `ProfileStore` beim Start die drei
Optionen nicht mit den einfachen Schlüsseln – die alte Version kannte sie nicht und kann sie nicht
geändert haben (wie 2.3 den Schalter nach einer Version vor 2.3).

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
`decayActive()`, `detectedOpenHz()`, `detectedSumHz()`, `calculatedTargetHz()`, `targetConfirmed()`
und für Tests und Werkzeuge `decayHops()` (die Zahl der Hops mit `decayActive()`).

### Scharf schalten mit eingemessenen Saiten

- **Eingemessene leere Saite** (`openHz > 0` im Eintrag der Saite in `stringCal`, siehe 8.3 zur
  Zählung): Die verfolgte Tonhöhe muss innerhalb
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

Das Fenster begrenzt nur den Teil von 2.4, nicht die Dämpfung als Ganzes:

- **Zählung:** ab dem Hop, in dem der **Tracker die leere Saite verlässt** (`afterOpenHops`;
  solange er auf ihr ist, steht der Zähler auf 0). Ist das Fenster der Saite überschritten, setzt
  `update()` das Merkmal `windowOver`.
- **Was im Fenster gilt:** Die Saite ist eine bekannte Störfrequenz, und die Summenfrequenz wird
  gesucht (nächster Abschnitt). Nach dem Fenster fallen beide weg: `decide()` überspringt die
  Suche, sobald `windowOver` gesetzt ist.
- **Was weiterläuft:** die Dämpfung von 2.3, also Kammfilter und Ersatz der Schätzung. Der Wächter
  bleibt scharf, bis die Saite verklungen ist; wie in 2.3 wird er erst entschärft, wenn sie
  30 Hops lang unter 0,3 % der Energie liegt und der Tracker auf einer anderen Note ist
  (`deadHops`). Das Fenster selbst entschärft ihn nie.
- **Pro Saite skaliert:** Mit gemessenen Ausklingzeiten wird das Fenster einer Saite mit
  `decayMs` ÷ Mittel der gemessenen Saiten multipliziert, begrenzt auf 0,5×…2× (tiefe Saiten
  klingen länger). Ohne Messung gilt der eingestellte Wert für alle Saiten.
- **`decayActive()`** („OpenStringDecayActive“) = `decay || (mask && ! windowOver)`. `decay` heißt:
  innerhalb des Fensters, der Tracker hat die leere Saite verlassen, sie macht noch mindestens 1 %
  der Energie aus, und ihre Energie liegt höchstens 20 dB unter der Out-Schwelle
  (`kNoiseUnderOutDb`). Dazu zählt jeder Hop, in dem der Wächter innerhalb des Fensters maskiert,
  auch bevor der Tracker die Saite verlässt. Solange `decayActive()` gilt, ist f_open die bekannte
  Störfrequenz, die das Protokoll mitschreibt.

::: warum
In einer früheren Fassung von 2.4 endete mit dem Fenster auch die Dämpfung von 2.3. Bei den Werkseinstellungen (900 ms)
fiel dann ein lange gehaltener Ton über einer langsam ausklingenden leeren Saite nach dem Fenster
eine Oktave tiefer: In der Testszene (A-Saite, danach F♯5 2,5 s gehalten, die Saite klingt bei
−20 dB mit 3 dB/s ab) wurde aus F♯5 ein F♯4. 2.3.1 tat das nicht, weil seine Dämpfung bis zum
Verklingen der Saite läuft. Deshalb begrenzt das Fenster nur noch den neuen Teil.
:::

- **Test „decay window, scaled per string“:** Er zählt die Hops mit aktivem 2.4-Teil
  (`decayHops()`): 82 bei 100 ms, 1182 bei 2500 ms und 152 bei 100 ms auf einer eingemessenen, lang
  klingenden Saite. Maskiert sind in allen drei Fällen 1182 Hops, Fehltöne gibt es mit keinem
  Fenster.
- **Test „a note held long after a slowly ringing open string“:** die Szene aus dem Kasten,
  3 Rausch-Startwerte × Saite bei −23 und −20 dB × Abklingen mit 3 und 6 dB/s × Fenster 100,
  900 und 2500 ms, mit den gemessenen Ausklingzeiten des Geigers (G 1,5 s, D 3,6 s, A 2,0 s,
  E 1,9 s). Verlangt ist: nie mehr Fehltöne als 2.3 in derselben Szene, und mit den
  Werkseinstellungen bei −20 dB und 3 dB/s kein Oktavsprung. Gemessen: in allen 36 Fällen
  0 Fehltöne (2.3: 0), Latenz 23,4 ms bei −23 dB und 24,8 ms bei −20 dB.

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

1. **Wann:** nur während der Maske und innerhalb des Abklingfensters, wenn die Schätzung des
   zweiten Detectors auf dem Kammfilter-Signal nicht klar ist (Klarheit < 0,8 oder auf der leeren
   Saite), und dann nur jeden 4. Hop (`kSumEvery`). Ob sie in einem Hop lief, merkt sich der
   Wächter (`searched`).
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
1/100 Halbton (A4 = 440 Hz): `bleedOpen` und `bleedSum`.

- **`bleedOpen`** ist f_open, solange `decayActive()` gilt, also auch in jedem Hop, in dem der
  Wächter innerhalb des Fensters maskiert, bevor der Tracker die leere Saite verlässt.
- **`bleedSum`** ist f_sum, aber nur in den Hops, in denen die Suche lief (`searched`, höchstens
  jeder 4. maskierte Hop im Fenster) und eine Spitze fand; sonst 0. Negativ heißt: f_target bestand
  die Gegenprobe nicht. `detectedSumHz()` und `calculatedTargetHz()` geben außerhalb dieser Hops 0
  zurück, die Engine übernimmt sie nur aus Hops, in denen `decide()` lief.

Weil jede Suche im Fenster läuft und dort `decayActive()` gilt, steht zu jedem f_sum ein f_open in
der Zeile (der Test „sum frequency“ prüft das). Die Datei `tracking.csv` hat fünf neue Spalten
(Kapitel 5.13): `open_string_decay_active`, `detected_fopen_hz`, `detected_fsum_hz`,
`calculated_ftarget_hz` (f_sum − f_open aus den beiden gespeicherten Werten, leer, wenn einer
fehlt) und `ftarget_confirmed`.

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
  Die Tooltips sagen, was die Regler tun. „Stärke“: 0 % = keine Unterdrückung, 75 % = etwa wie
  in 2.3. „Abklingfenster“: So lange nach dem Verlassen gilt die leere Saite als bekannte
  Störfrequenz, und der neue Ton wird zusätzlich über die Summenfrequenz gesucht; die Dämpfung wie
  in 2.3 bleibt, bis die Saite verklungen ist; mit eingemessenen Saiten wird das Fenster je Saite
  skaliert. „Re-Trigger“: Mittel = wie in 2.3.
- **MIDI:** `bleedStrength`, `bleedWindowMs` (Regler) und `bleedRetrigger` (Auswahl), Kapitel 6.

### Messungen und Grenzen

- **Einmess-Aufnahmen** mit den Einstellungen des Geigers (Leersaiten-Dämpfung an, externe
  Chords), auf dem zusammengeführten Stand gemessen: Die Fehltöne der Leersaiten-Aufnahmen bleiben
  bei **41** wie in 2.3.1. 42 der 46 Aufnahmen geben byte-gleiches MIDI. In den übrigen 4 spielt
  2.4 dieselben Noten; der Pitch-Bend am Tonbeginn weicht um 0,1 bis knapp 6 Cent ab (am weitesten
  in `s3-f`: +19,3 statt +13,6 Cent; dort kommt dieser Akkord auch 1 ms früher, mit Anschlag 53
  statt 54), und in `s6-b` kommt ein Notenwechsel (C2 → B1) 75 ms später, mit einem Pitch-Bend von
  −116,6 statt −87,7 Cent. Mit den Werkseinstellungen sind alle 46 byte-gleich mit 2.3.1.
  **Mit nicht eingemessenen Saiten klingt die Leersaiten-Unterdrückung von 2.4 also wie die von
  2.3.** Neu sind die Optionen, die ±15 Cent mit eingemessenen Saiten und das Protokoll; die
  Summenfrequenz übernimmt praktisch nie.
- **Diagnose-Mitschnitt** des Geigers: Die Töne unter B2 bleiben bei **10** (2.3.1 hatte sie von
  18 auf 10 gesenkt).
- **±15 Cent und skalierte Fenster erst nach dem Einmessen von 2.4:** `stringCal` füllt das
  Einmessen (Tonhöhe und Ausklingzeit jeder leeren Saite, Kapitel 8.3). Bis dahin – auch mit einem
  Geigen-Preset von 2.3 oder einer früheren Einmessung – gelten alle Saiten als nicht eingemessen:
  Nennstimmung mit ±0,35 Halbtönen wie in 2.3 und ein unskaliertes Abklingfenster. Eine Saite ohne
  brauchbare Messung bleibt auch nach dem Einmessen bei diesem Verfahren.
- **Das Abklingfenster zählt ab dem Verlassen der leeren Saite**, nicht ab dem Ende des Strichs.
  Es begrenzt nur den Teil von 2.4 (bekannte Störfrequenz, Summenfrequenz); wie lange eine
  klingende leere Saite gedämpft wird, entscheidet wie in 2.3 ihr Verklingen. Ein kurzes Fenster
  macht die Dämpfung also nicht kürzer.
- **Die Summenfrequenz ersetzt auf echten Daten praktisch nie** (siehe oben). Sie ist eine
  Gegenprobe und ein Protokollwert, kein eigener Erkennungsweg.

::: hinweis
**Abweichungen von der Spezifikation:** (1) Die Spezifikation wollte bei einer dominanten
Summenfrequenz den Zielton direkt ausgeben; der Code verlangt zusätzlich die Periodizität im
Kammfilter-Signal (die Messung oben). (2) Sie wollte die Unterdrückung nur für eingemessene Saiten;
der Code behält für die übrigen das Verfahren von 2.3. (3) Der Auslöser bleibt der Anschlag aus
2.3 (der Rest steigt um 6 dB in 40 ms, Kapitel 5.7); ein eigener Zustandsautomat ist nicht
dazugekommen. Die Frage, welcher Weg bei Widerspruch gewinnt, ist damit entschieden: der Kammfilter.
(4) Sie nennt das Abklingfenster die „maximale Wirkdauer“; der Code begrenzt damit nur den Teil von
2.4, die Dämpfung von 2.3 läuft bis zum Verklingen der Saite (Begründung im Abschnitt
„Abklingfenster“).
:::

## Einmessen der 1. und 3. Lage und Piezo-EQ {#v24-einmessen}

**Problem:** Der Piezo am Steg macht die hohen Saiten schrill (Resonanzen etwa zwischen 2,8 und
4,5 kHz). Ein fester Höhen-Cut hilft dort, macht aber die tiefen Saiten (G, C, F, B♭) dumpf. Dazu
kommt: Derselbe Ton klingt in der 3. Lage auf der tieferen, dickeren Saite wärmer als in der 1. Lage
auf der nächsthöheren. Ein EQ, der nur der Tonhöhe folgt, kann beides nicht unterscheiden.

**Umsetzung in drei Teilen:**

| Teil | Code | Aufgabe |
|----------|--------------------|----------------------|
| Einmessen | neuer Schritt `Step::thirdPosition`; Auswertung `analyseTone` in neu `core/CalibrationTone.cpp` | pro Saite Tonhöhe und Ausklingzeit der leeren Saite, Klang-Fingerabdruck der 1. und der 3. Lage |
| Schätzer | neu `core/StringTone.h/.cpp`: `vm::tone`, `StringToneEstimator` | Saite, Lage und String-Brightness-Index des klingenden Tons |
| Piezo-EQ | neu `core/PiezoEq.h/.cpp`: `PiezoEq`; `Engine::renderVoices` | drei Filter auf dem Audio-Ausgang, gesteuert vom Index |

Die Messwerte stehen im Geigen-Preset, die beiden Regler im Sound-Preset; bedient wird im Fenster
„Audio-Harmonizer“. Tests: `tests/test_24e.h`, 10 Gruppen („tone 2.4“, „piezo EQ 2.4“,
„string data 2.4“).

### Der neue Einmess-Schritt „3. Lage auf jeder Saite“

- **Was gespielt wird:** auf jeder Saite außer E, von der tiefsten an, ein Lauf in der 3. Lage
  einmal hinauf und hinunter, von der Quarte bis zur Oktave über der leeren Saite (o + 5 … o + 12,
  o = Note der leeren Saite), ein Bogenstrich pro Ton, mittlere Lautstärke. Der Live-Zähler wartet
  auf 8 Töne zwischen o + 3,5 und o + 13,5; das Hörbeispiel spielt o + 5, 7, 9, 10 und 12. Für die
  E-Saite dienen die Aufnahmen von Schritt 7 (A5 bis E6) als 3. Lage. Ein 7-Saiter braucht damit
  sechs Aufnahmen mehr, etwa eine Minute.
- **Nummer und Reihenfolge:** Im Code ist der Schritt `Step::thirdPosition` mit dem Wert 9, am Ende
  der Aufzählung hinter den Doppelgriffen (`doubleStop` = 8, seit 2.2); `kStepMax = 9`. Auf der Seite
  zählt dagegen die Spielreihenfolge (`calib::stepOrder`, `stepCount`; der Ablauf der Aufnahmen
  rechnet in Stufen, `stageOf` und `stepAt`): Nach Schritt 7 zeigt der Assistent „Schritt 8 von 8“,
  im Profimodus folgen als Schritt 9 die Doppelgriffe. Die Einleitung nennt „8 Schritte · etwa
  11 Minuten“ bzw. „9 Schritte · etwa 12 Minuten“.
- **Schritt 1 geändert:** Die leere Saite etwa 4 Sekunden halten, dann den Bogen abheben und frei
  ausklingen lassen. Ist die Aufnahme vollständig, nimmt die Sitzung weiter auf, bis die Geige
  0,4 s still ist – bei Schritt 1 jetzt höchstens 4,5 s lang (`kRingOutLongSec`), sonst wie bisher
  höchstens 2,5 s. So ist die Ausklingzeit messbar.
- **Nicht für die Erkennungswerte:** Wie die Doppelgriffe gehen die neuen Aufnahmen weder in die
  Metriken noch in die Referenz oder die Klangwerte ein; sie dienen nur dem Fingerabdruck.

### Auswertung: Tonhöhe, Ausklingzeit, Klang-Fingerabdruck

`analyseTone` läuft am Ende von `Analyzer::run`, nach den Erkennungs- und Klangwerten, parallel pro
Saite (`parallelFor`) und abbrechbar. Sie benutzt die Messzeilen des ersten Durchlaufs; die
Aufnahmen der 3. Lage, die dieser auslässt, misst sie selbst. Pro Saite:

1. **Tonhöhe der leeren Saite** (`openHz`): Median der Tonhöhe aller klaren, lauten Frames von
   Schritt 1 (Klarheit ≥ 0,8, mindestens 20 dB über dem Grundrauschen, höchstens einen halben
   Halbton neben der leeren Saite, mindestens 50 Frames), sonst von Schritt 2.
2. **Ausklingzeit T40** (`decayMs`, `decayT40Ms`): pro Strich von Schritt 1 (nur ohne Ergebnis dort
   von Schritt 2). Der Pegel des Strichs ist das obere Quartil seiner ersten 300 ms. Der Bogen
   verlässt die Saite dort, wo der auf etwa 10 ms geglättete Pegel zum letzten Mal höchstens 3 dB
   darunter liegt. Durch den freien Abfall – von 6 dB unter dem Strich bis 43 dB darunter, bis zum
   Rauschboden oder bis zu einem neuen Anstieg um 6 dB; mindestens 10 dB und 80 ms – wird eine
   Ausgleichsgerade gelegt: T40 = 40 dB ÷ Steigung. Endet die Aufnahme vorher (der Abfall erreicht
   keine 42,5 dB), ist der Wert hochgerechnet (`decayExtrapolated`). Ergebnis ist der Median über
   die Striche, begrenzt auf 50 ms … 30 s.
3. **Klang-Fingerabdruck** (`tone::Print`): die 1. Lage aus Schritt 5 (détaché; sonst 4, 6 oder 1)
   für die Töne o … o + 7, die 3. Lage aus dem neuen Schritt (E-Saite: Schritt 7) für
   o + 4 … o + 13. Gemessen wird nur auf ruhigen Frames: Klarheit ≥ 0,85, die Tonhöhe seit 30 ms
   innerhalb eines Viertel-Halbtons gleich und höchstens 0,4 Halbtöne neben einer Note, ein Fenster
   alle 20 ms. Unter 10 Fenstern gilt die Lage als nicht gemessen.

Ein Fingerabdruck besteht aus (`core/StringTone.h`):

| Wert | Bedeutung |
|----------|---------------------------|
| `f0Hz` | Median der gemessenen Tonhöhen; 0 = nicht gemessen |
| `centroidHz` | spektraler Schwerpunkt der Teiltöne 1…8 (leistungsgewichtetes Mittel der Frequenz) |
| `hfRatioDb` | „High-Frequency Ratio“: Energie über 2,5 kHz hinter einem Butterworth-Hochpass 4. Ordnung, relativ zum Grundton |
| `harmonicDb[7]` | Pegel der Teiltöne 2 f0 … 8 f0 relativ zum Grundton (mindestens −80 dB) |

Gemessen wird mit `tone::measureWindow`: ein Hann-Fenster von etwa vier Perioden (23…90 ms),
Goertzel bei den Teiltönen 1…8, keine Allokation. Der Schätzer beim Spielen benutzt dieselbe
Funktion; Fingerabdruck und Live-Klang sind deshalb direkt vergleichbar.

**Ergebnis und Bericht:** Was gemessen wurde, ersetzt den Wert des Profils, das Übrige bleibt
(`detectionAfter.stringCal`, `detectionAfter.stringTone`; Kapitel 5.9). Der neue Befund
`string-data` (Bereich Klang, Urteil „ok“) nennt Tonhöhe und Ausklingzeit jeder Saite und wie viele
Saiten einen Fingerabdruck der 1. und der 3. Lage haben. Im Profimodus-Bericht bekommt jeder Eintrag
unter `measurements.strings` die Schlüssel `openHz`, `decayMs` (`null` = nicht gemessen),
`decayExtrapolated`, `tone1st` und `tone3rd` (je `f0Hz`, `centroidHz`, `hfRatioDb`, `harmonicsDb`
oder `null`).

### Saite und Lage beim Spielen: `StringToneEstimator`

- **Eingang:** das Rohsignal, jedes Sample, vor Verstärkung und Filtern (`push`, ein Ring von gut
  100 ms). Pro Hop ruft die Engine `hop` mit Note, Tonhöhe und Anschlagzähler des Trackers
  (`tracker.note()`, `trackedPitch()`, `attacks()`) – **nur, solange der Audio-Harmonizer läuft**.
  Ohne ihn melden die Messwerte keine Saite.
- **Kandidaten** bei jedem Notenbeginn (neue Note oder neuer Anschlag): die höchste Saite, die den
  Ton erreicht (1. Lage), und die Saite darunter, wenn der Ton höchstens eine Oktave über deren
  leerer Saite liegt (ihre 3. Lage bis zum 4. Finger). Die Saitenzahl folgt aus dem tiefsten Ton des
  Geigen-Presets.
- **Analyse:** alle 20 ms (`kAnalysisSec`), solange ein Ton klingt, aber nicht in seinen ersten
  30 ms (`kSettleSec`, der Anschlag): ein Fenster mit `measureWindow` auf der Tonhöhe des Trackers.
- **Entscheidung (A/B-Matrix):** Für die höhere Saite sprechen ein fester Vorschuss von 0,3
  (`kBiasHigh`: ohne andere Hinweise die 1. Lage), der Kontext und – wenn beide Fingerabdrücke
  gemessen sind – das Mittel der Klangvergleiche, je 2 × (Abstand zum Abdruck der 3. Lage der
  tieferen Saite − Abstand zum Abdruck der 1. Lage der höheren), begrenzt auf ±3. Der Abstand
  (`tone::distance`) ist die mittlere quadrierte Abweichung in Einheiten der erwarteten Streuung:
  Teiltöne 6 dB, Hochton-Anteil 5 dB (Gewicht 1,5), Schwerpunkt 0,6 Teiltöne. Aus der Summe wird
  eine Wahrscheinlichkeit; zur tieferen Saite wechselt die Schätzung erst unter 35 %, zurück erst
  über 65 %.
- **Kontext:** die letzten 5 Noten (`kContext`), die jüngste mit Gewicht 1, jede ältere × 0,8. Ein
  tiefer Ton auf der tieferen Saite (unter deren Quarte) und ein Ton, den nur die höhere Saite
  erreicht, sprechen für die höhere Saite; ein Ton im gemeinsamen Bereich zählt für die Saite, auf
  der er geschätzt wurde.
- **Ohne Fingerabdrücke** (etwa nach einer Einmessung vor 2.4) entscheiden nur Tonbereich und
  Kontext; die Anzeige sagt dann „nach Tonhöhe“ statt „Klangvergleich“.
- **Lage:** auf der tieferen Saite die 3.; auf der höheren bis zur Quinte die 1., bis zur Oktave
  die 3., darüber eine hohe Lage (Wert 5, angezeigt als „hohe Lage“).
- **String-Brightness-Index** (0…1): der Grundwert der Saite, `stringBase` = (o − 52) ÷ 24 begrenzt
  auf 0…1 – E 1,0, A 0,71, D 0,42, G 0,13, C, F und B♭ 0 –, plus bis zu ±0,15 aus der Abweichung
  des Hochton-Anteils vom Fingerabdruck dieser Saite und Lage (0,15 · tanh(Abweichung ÷ 6 dB); ein
  scharfer Strich ist heller, ein weicher dunkler). Geglättet über etwa 80 ms (`kSmoothSec`).
- **Echtzeit:** Puffer in `prepare`, keine Allokation. Der Kostentest misst 0,14 % der Echtzeit.

### Der Piezo-EQ: `PiezoEq`

Drei Filter 2. Ordnung (RBJ) hintereinander. Ihre Ziele berechnet `PiezoEq::target` aus dem Index,
`piezoTame` („Piezo Harshness Tame“, 0…1) und `lowPresenceDb` („Low-String Presence“, 0…+6 dB):

| Filter | Frequenz | Verstärkung | Wann |
|----------|------------|--------------|------------|
| Piezo-Harshness-Cut (Glocke, Q 2) | 2,8 kHz bei Index 0 bis 4,2 kHz bei Index 1 | 0 … −9 dB × Index × `piezoTame` | je heller, desto mehr |
| „Air“ (High-Shelf) | 6,5 kHz | 0 … −6 dB × `piezoTame` | ab Index 0,6, voll bei 1,0 |
| Low-String Presence (Peak, Q 1) | 1,8 kHz bei Index 0 bis 2,8 kHz bei Index 0,5 | 0 … +`lowPresenceDb`, fällt mit dem Index | nur unter Index 0,5 |

Mit den Werkswerten (65 %, +2 dB) und dem Grundwert der Saite ergibt das (ohne die Abweichung des
Strichs):

| Saite (Index) | Glocke | High-Shelf | Präsenz |
|----------|--------------|----------|--------------|
| E (1,0) | 4,2 kHz, −5,9 dB | −3,9 dB | – |
| A (0,71) | 3,8 kHz, −4,1 dB | −1,1 dB | – |
| D (0,42) | 3,4 kHz, −2,4 dB | – | 2,6 kHz, +0,3 dB |
| G (0,13) | 3,0 kHz, −0,7 dB | – | 2,05 kHz, +1,5 dB |
| C, F, B♭ (0) | – | – | 1,8 kHz, +2,0 dB |

- **Gleiten:** Die Band-Parameter folgen ihrem Ziel mit einem Tiefpass 1. Ordnung (20 ms,
  `kGlideSec`) in Unterblöcken von 32 Samples (`kSubBlock`); die Koeffizienten werden nur neu
  berechnet, solange sich etwas bewegt. Der Test springt den Index alle 50 ms um und findet keinen
  Knacks (der größte Sprung von Sample zu Sample bleibt unter dem Doppelten des Eingangs).
- **Aus ist eine Kopie:** Stehen alle drei Bänder bei 0 dB, kopiert `process` nur und löscht die
  Filterzustände. Mit `piezoTame` = 0 und `lowPresenceDb` = 0 ist der Audio-Ausgang bitgleich mit
  dem Stand ohne EQ.
- Keine Latenz, keine Allokation nach `prepare`. Beim Ein- und Ausschalten des Harmonizers wird der
  EQ zurückgesetzt.

### Wo der EQ im Signalweg liegt

`Engine::renderVoices` (neu) schickt den Eingang in Stücken von 512 Samples durch den EQ in einen
eigenen Puffer (`eqBuffer`) und gibt diese Kopie an `Harmonizer::process` bzw. – im
Double-String-Modus – an `OctaveShifter::process` (Kapitel 4). Der EQ sitzt also **vor** dem
Harmonizer, auf dessen Kopie des Eingangs:

- Die trockene Geige und alle Stimmen bekommen ihn, mit nur einem Mono-EQ.
- Erkennung und Schätzer lesen weiter das unveränderte Rohsignal; der EQ kann keine Note ändern.
- Der Limiter des Harmonizers bleibt die letzte Stufe.
- Bei der Überblendung von 20 ms zwischen Harmonizer und OctaveShifter (Double-String an/aus,
  `crossfadeModes`) bekommt auch der ausblendende Prozessor den entzerrten Eingang: Beim Umschalten
  kopiert die Engine den EQ samt Zustand (`fadeEq = piezo`), und diese Kopie füllt einen eigenen
  Puffer (`fadeIn`). Mit rohem Eingang hätte die Überblendung bei eingeschaltetem EQ einen Sprung
  im Klang und damit einen Knacks.
- Das Einmessen misst den Harmonizer mit neutralem EQ (`neutralised()` setzt `piezoTame` und
  `lowPresenceDb` auf 0), denn der EQ folgt der Note.

::: warum
**Warum vor dem Harmonizer und nicht hinter ihm?** Die Begründung aus der Integration nennt vier Punkte:
Geige und Stimmen bekommen den EQ in einem Durchgang; TD-PSOLA verschiebt die Tonhöhe, ohne die
spektrale Hüllkurve mitzunehmen (Kapitel 5.6), eine Absenkung bei 3,5 kHz bleibt also auch in den
Stimmen bei 3,5 kHz; der Limiter bleibt die letzte Stufe; und die Analyse behält ihr eigenes Signal,
wie seit 1.5 der Harmonizer selbst. Ein EQ vor der Erkennung hätte dagegen die Klarheitswerte und
damit alle eingemessenen Schwellen verschoben.
:::

### Speichern, Bedienung, Anzeige

- **Geigen-Preset:** `Settings::stringCal[7]` (`openHz`, `decayMs`) und neu
  `Settings::stringTone[7][2]` (Fingerabdruck pro Saite, 1. und 3. Lage). `ProfileValues` trägt
  beide (`of`, `applyTo`); sie sind keine Zeilen der Feldtabelle und keine der 19 `kProfileFields`.
  `clamped()` verwirft Unplausibles (Frequenz außerhalb 20…2000 Hz, Ausklingzeit außerhalb
  10…60 000 ms, nicht endliche Fingerabdrücke); `sameStringData` vergleicht auf 10⁻³ genau. Im
  Profil-JSON (`app/SettingsFields.cpp`) und in der Einstellungsdatei stehen sie unter `stringCal`
  („Hz:ms“ für alle sieben Saiten) und `stringTone` (pro gemessenem Abdruck
  „Saite/Lage:f0,Schwerpunkt,HF,h2,…,h8“). Ein Sound-Preset ändert sie nicht (`keepOnPresetLoad`).
  Ein Geigen-Preset von 2.3 hat keinen der beiden Schlüssel; seine Saiten gelten als nicht
  gemessen, bis neu eingemessen wird.
- **Je absoluter Saite:** Beide Felder zählen die Saiten absolut: Index 0 = B♭1, 1 = F2, … 6 = E5
  (`cal::kMaxStrings` = 7). Ein Instrument mit n Saiten benutzt die Indizes 7 − n … 6, eine
  4-saitige Geige also 3 (G) bis 6 (E). Das Einmessen schreibt an `kMaxStrings − inst.strings + s`
  (`CalibrationTone.cpp`); `BleedGuard::setOptions` und `StringToneEstimator::analyse`
  (`kAbs = 7 − strings`) lesen dort. Folge: Wird ein Fünfsaiter mit übersprungener C-Saite
  eingemessen und danach als Viersaiter gespielt, behält jede Saite ihre eigenen Werte; die
  C-Saite bleibt ohne Messung.
- **Sound-Preset:** `piezoTame` (Werk 0,65) und `lowPresenceDb` (Werk +2 dB) sind Zeilen der
  Feldtabelle; alte Presets laden die Werkswerte.
- **Fenster „Audio-Harmonizer“** (`app/AudioPanel.*`, 772 statt 700 Pixel hoch; passt das nicht
  auf den Bildschirm, wird es verkleinert, siehe unten): ein neues Band
  unten mit den Reglern „Piezo Harshness Tame“ (0–100 %) und „Low-String Presence“ (0 bis +6 dB in
  Schritten von 0,5 dB; Doppelklick stellt jeweils den Werkswert her) und der Zeile „Saite / Lage
  (geschätzt)“, etwa „D-Saite / 3. Lage“ mit dem Zusatz „Klangvergleich“ oder „nach Tonhöhe“; „–“,
  wenn nichts klingt oder der Harmonizer aus ist.
- **Verkleinert auf kleinen Bildschirmen:** `MainComponent::audioPanelFit` vergleicht die Höhe des
  Fensters (mal dem Maßstab des Vollbilds) mit der nutzbaren Höhe des Bildschirms abzüglich 52 Pixel
  für Titelleiste und Rand. Ist es zu hoch, steckt die App es in einen `FitHolder`, der es mit einer
  `AffineTransform` verkleinert darstellt, etwa auf 1280 × 800 mit Dock; sonst schnitte der
  Bildschirmrand genau das Band des Piezo-EQ ab. `audioPanelIn` findet das Fenster in beiden Fällen.
- **Messwerte:** `Engine::Meter` bekommt `toneOpen`, `tonePosition`, `toneIndex` und `toneSpectral`;
  sie wandern über `AudioHost::Meters` und `LiveFrame` zu `AudioPanel::setStringEstimate`.
- **MIDI:** „Piezo Harshness Tame (Audio)“ und „Low-String Presence (Audio)“ (Kapitel 6).

### Messungen und Grenzen

- **Tests** (10 Gruppen): Eine synthetische 4-saitige Sitzung mit verstimmten Saiten, Abfällen von
  10…30 dB/s und dunklerer 3. Lage ergibt die Tonhöhen auf 2 Cent und die Ausklingzeiten auf 15 %
  genau, das Merkmal „hochgerechnet“ und beide Fingerabdrücke. Ein heller C5 wird der A-Saite in
  der 1. Lage zugeordnet, ein warmer der D-Saite in der 3. Lage, auch auf einem Viersaiter (tiefster
  Ton G3), der die Fingerabdrücke an denselben absoluten Plätzen liest; ein Lauf in der 3. Lage hält
  einen neutralen C5 auf der D-Saite. Die Engine sendet mit und ohne EQ dasselbe MIDI. „string data 2.4:
  per absolute string“: Ein Fünfsaiter, dessen C-Saite beim Einmessen übersprungen wird, wird zum
  Viersaiter; jede seiner Saiten findet ihre eigene Tonhöhe und ihren Fingerabdruck, die C-Saite
  hat keinen Wert. „piezo EQ 2.4: no step when double-string mode switches“: Beim Umschalten in
  beide Richtungen ist der größte Sprung von Sample zu Sample an der Umschaltstelle höchstens das
  1,3-Fache des größten in den 50 ms davor (mit 0 %/0 dB, 65 %/+2 dB und 100 %/+6 dB; gemessen ist
  er jeweils etwas kleiner).
- **Einmess-Aufnahmen:** Die MIDI-Ausgabe aller 46 Aufnahmen (mit den Einstellungen vor und nach dem
  Einmessen) und des Diagnose-Mitschnitts bleibt gleich (gegen den Stand vor diesem Teil gemessen). Die Sitzung vom 30.11.2026 kennt den neuen
  Schritt nicht; ausgewertet ergibt sie:

  | Saite | B♭1 | F2 | C3 | G3 | D4 | A4 | E5 |
  |------|------|------|------|------|------|------|------|
  | Tonhöhe | 58,3 Hz | 87,1 Hz | 130,9 Hz | 195,4 Hz | 294,6 Hz | 440,2 Hz | 658,1 Hz |
  | Ausklingzeit T40 | 3,7 s | 3,7 s | 3,8 s | 1,5 s | 3,6 s | 2,0 s | 1,9 s |

  Alle Ausklingzeiten sind hochgerechnet: Die alte Sitzung nahm nach Schritt 1 höchstens 2,5 s
  weiter auf, und der Schritt verlangte noch kein freies Ausklingen. Fingerabdrücke der 1. Lage gibt
  es für alle 7 Saiten, der 3. Lage nur für E (aus Schritt 7). Weil E nie die tiefere von zwei
  Kandidaten ist, fehlt mit dieser Sitzung für jede A/B-Entscheidung ein Abdruck: Der Schätzer
  entscheidet „nach Tonhöhe“, die Abweichung des Strichs misst er an den Abdrücken der 1. Lage.
  Sonst gibt `violinmidi_calibrate` dasselbe aus wie vorher.
- **Klang:** Gegenüber ausgeschaltetem EQ ändert sich die Energie der Bänder (ganze Aufnahme, mono,
  in dB):

  | Aufnahme | Einstellung | 100–1000 Hz | 1,8–2,8 kHz | 2,8–4,2 kHz | 4,2–6,5 kHz | 6,5–12 kHz |
  |----------|----------|------|------|------|------|------|
  | E-Saite détaché | 65 %, +2 dB | −0,07 | −1,24 | −4,30 | −5,87 | −3,47 |
  | E-Saite détaché | 100 %, +6 dB | −0,13 | −1,84 | −6,42 | −9,01 | −5,38 |
  | Lauf D-Saite | 65 %, +2 dB | 0,00 | −0,13 | −1,12 | −1,36 | −0,25 |
  | Lauf D-Saite | 100 %, +6 dB | +0,02 | +0,28 | −1,20 | −1,70 | −0,21 |

  Auf der E-Saite liegt die Glocke nahe 4,2 kHz, darum verliert das Band 4,2–6,5 kHz am meisten. Auf
  der D-Saite ist der Schnitt mäßig und die Präsenz fast null: Ihr Index 0,42 liegt nahe der Grenze
  0,5; die Präsenz ist für G, C, F und B♭ gedacht. Die Latenz der Stimmen bleibt bei 5 Samples.
- **Kosten:** 0,111 s ohne und 0,115 s mit EQ und Schätzer für 14 s Audio, also +0,03 % der
  Echtzeit.
- **Ab Werk aktiv, mit Absicht:** Die Spezifikation legt die Werkswerte selbst fest: „Piezo
  Harshness Tame“ 65 % und „Low-String Presence“ +2 dB. Der Code übernimmt sie, und Presets ohne die
  neuen Schlüssel laden sie ebenfalls. Das ist eine bewusste, von der Spezifikation verlangte
  Ausnahme von der Regel, dass neue Funktionen mit dem alten Verhalten starten (Kapitel 7). Wer den
  Audio-Harmonizer benutzt, hört nach dem Update also einen anderen Klang; den von 2.3 ergeben
  0 % und 0 dB (bitgleich). Die Noten ändert der EQ nie.
- **Grenzen:** Schätzer und EQ laufen nur mit dem Audio-Harmonizer; die MIDI-Ausgabe berühren sie
  nie. Ohne Fingerabdruck der 3. Lage bleibt die Lage eine Schätzung aus Tonbereich und Kontext.
  Ob die Absenkung auf der eigenen Geige richtig klingt, kann nur der Geiger beurteilen.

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
  `scaleMode`); eine neue Wahl dort startet den Finder von ihr neu, mit leerem Fenster. Ebenso
  startet er neu, wenn Auto-Scale wieder als Harmonie-Quelle gewählt wird, nachdem eine andere
  gewählt war. Maßgebend ist dabei die Wahl des Nutzers (`autoChosen`, `autoWasChosen` in der
  Engine), nicht die vom Double-String-Modus eingeschränkte. Mit „Lock Scale“ bleibt die geltende
  Tonart, es wird nichts entschieden.
- **Lock Scale wird gelöst,** wenn der Nutzer eine andere Harmonie-Quelle als Auto-Scale wählt:
  `MainComponent::pushSettings` ruft dann `toggleScaleLock()`, denselben Weg wie der MIDI-Schalter,
  damit auch dessen Rückmeldung hinausgeht. Wieder gewählt, startet Auto-Scale also von der festen
  Tonart und folgt der Musik. Der Double-String-Modus ändert die Wahl des Nutzers nicht und löst den
  Lock deshalb nicht.
- **Was die Tonart behält:** `prepare()` (neue Abtastrate, neuer Puffer), `reset()`, der
  Hauptschalter aus (`silenceOutput`) und das Beenden (`shutdown`) lassen Fenster und gefundene
  Tonart stehen. Sie rufen `autoKey.forgetNote()`: Die Note, die der Finder gerade hörte, ist
  vergessen, denn ihr Ende sieht er nicht mehr.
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
  bei Auto-Scale nicht.
- **Double-String-Modus pausiert Auto-Scale nur.** `DoubleString::restrict` stellt die
  Harmonie-Quelle auf „Feste Tonart“ wie bei externen Chords; der Finder hört dann nichts und
  vergisst nur die laufende Note (`forgetNote`). Die gefundene Tonart und „Lock Scale“ bleiben, und
  nach dem Modus macht Auto-Scale mit ihnen weiter, ohne Neustart.
- **Neue Regel R5e:** Fällt ein Wechsel auf den Anfang einer Note, ruft die Engine vor
  `stage.process` `stage.keyFollowsNote()`. Dann tauscht R5a die ausklingende Harmonie nicht mehr
  aus; sie endet mit ihrer Note, und die Harmonie der neuen Note entsteht in der neuen Tonart. Ohne
  diese Regel entstünden Harmonienoten der Länge null.
- **R5e, wenn die alte Note weiterläuft:** Hat R5e die Harmonie der alten Tonart behalten, merkt
  sich `applySettings` das (`harmKeyStale`). Am Ende desselben `process()`-Aufrufs prüft die
  Ausgabestufe: Klingt noch eine Note mit Harmonie und passen deren Stimmen nicht zur neuen Tonart,
  endet die Harmonie und entsteht in der neuen Tonart neu (`endTriad`, `startTriad`). Das betrifft
  eine Note, die trotz neuem Anschlag weiterläuft, etwa wenn der Tonart-Filter den neuen Ton
  verschluckt und „Ton halten“ den alten stehen lässt, oder wenn die Glissando-Sperre ihn hält.
  Eine im selben Hop begonnene Note hat ihre Harmonie schon in der neuen Tonart; dann ändert sich
  nichts.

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
- **Akkordnamen in der gefundenen Tonart:** Bei Auto-Scale setzt `fillAutoMeter` den Messwert
  `keyTonic` auf die Tonmenge der gefundenen Tonart (`chord::homeCollection`), nach
  `fillChordMeter`. Die Live-Akkordnamen der klingenden Töne (Anzeige neben der Note und
  Performance-Ansicht) werden damit in der gefundenen Tonart erkannt und geschrieben (mit Kreuz-
  oder b-Vorzeichen), nicht in der Starttonart.
- **Speichern:** `autoScaleConfidence` und `autoScaleNotes` im Sound-Preset; „Lock Scale“ nicht,
  es ist wie die Freezes ein Zustand des Spiels. Beim Laden eines Sound-Presets
  (`PresetStore::load`) bleibt der Lock nur, wenn das bisherige und das geladene Preset beide
  Auto-Scale mit derselben Start-Tonart (`keyRoot`, `scaleMode`) nutzen; sonst wird er gelöst,
  denn die Harmonie wäre sonst auf die Start-Tonart des Presets eingerastet statt auf die Tonart,
  die der Spieler festgehalten hat. Eine Datei mit `harmonySource=2` lädt 2.3 als „Externe Chords“.

### Messungen und Grenzen

- **Tests** (8 Gruppen): Jede der sechs Skalen wird aus einer Phrase nach 7 bis 9 Noten gefunden
  (Sicherheit 0,88–0,99). C-Dur → G-Dur kippt bei Note 10 der Modulation (zwei Fis, Sicherheit
  0,89), aber nicht bei einem einzelnen Fis; chromatische Durchgänge wechseln nicht. Durch die ganze
  Engine: kein Fis in der Harmonie vor der Modulation, danach das letzte D mit Fis harmonisiert,
  keine Harmonienoten der Länge null, der Tonart-Filter lässt nach dem Wechsel Fis durch, die
  Audio-Stimme liegt +4 Halbtöne. Weiter: Ein B4 (H), das Tonart-Filter und „Ton halten“ stehen
  lassen, während C♯5 außerhalb von G-Dur verschluckt wird, bekommt nach dem Wechsel C-Dur → G-Dur
  die Harmonie B–D–F♯, mit R5e wie mit R5a. Die Akkordnamen stehen in der gefundenen Tonart; ein
  eingerastetes G-Dur übersteht den Double-String-Modus; erneut gewählt startet Auto-Scale von der
  festen Tonart.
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
  wenn das erste eine volle Periode hat. **Eingeschwungen** (`settled`) ist die Messung, sobald das
  erste Mittel voll ist, etwa 0,17 s nach Beginn eines Tons. Bis auch das zweite voll ist (weitere
  1/4,8 s, zusammen etwa 0,38 s), ist sie **vorläufig** (`provisional`): Mit dem ersten Mittel
  allein kann ein langsames Vibrato (4,5 bis 6 Hz) das Mittel noch um bis zu ein Drittel seiner
  Breite verschieben. Getrennt davon: der Ausschlag jetzt (`excursion`) und die Vibrato-Breite
  (halbe Spitze-Spitze aus einem Effektivwert mit 250 ms Glättung, `vibrato`). Die Glättung beginnt
  bei jedem Ton bei null; `vibWeight`, dieselbe Glättung einer Konstante 1, gleicht das aus, sonst
  wäre die Breite im ersten Viertel einer Sekunde nur etwa 55 bis 70 % der wahren.
- **Ausreißer** (`kStraySemis` = 1,5 Halbtöne): Ein Hop, der so weit vom Zielton liegt und keinen
  neuen Ton beginnt (etwa ein Oktav- oder Periodenfehler des Detectors für einige Millisekunden),
  geht weder ins Mittel noch in die Vibrato-Breite (an seiner Stelle zählt das Mittel selbst, wie in
  einer Lücke, siehe unten). Er zählt nur für die Frage, ob ein neuer Ton
  beginnt (nächster Punkt). Die Spitzen eines Vibratos bleiben weit darunter.
- **Zielton mit Hysterese:** sofort neu nach einer Pause über 120 ms, bei einem Anschlag des
  Trackers (`onset`), bei einem Sprung über 0,85 Halbtöne, der 20 ms hält, oder einem Schritt über
  0,7 Halbtöne, der 50 ms hält. Ein langsames Gleiten verschiebt ihn, sobald das Mittel 0,62
  Halbtöne entfernt ist. Ein Vibrato von ±40 Cent nahe der Halbtongrenze ändert nichts; Lücken bis
  120 ms behalten alles.
- **Ohne Audiogerät keine alte Messung:** Stoppt das Gerät, setzt `AudioHost::audioDeviceStopped`
  den Messwert auf 0 (`mTune`), und das Hauptfenster gibt ihn nur weiter, solange die Engine
  eingeschaltet ist und das Gerät läuft. Die Anzeige bleibt also nicht auf dem letzten Ton stehen.
- **Zustand:** „sauber“ innerhalb ±5 Cent (`kInTuneCents`), bleibt es bis 6 Cent (1 Cent
  Hysterese gegen Flackern), sonst „zu hoch“ oder „zu tief“.
- **Vorläufiges Urteil nur, wenn es eindeutig ist:** Solange die Messung vorläufig ist, rechnet
  `Intonation::classify` mit einem Spielraum (`Reading::slack()`) = Vibrato-Breite × 0,4
  (`kProvisionalShare`). „Sauber“ gilt dann nur, wenn |Cent| + Spielraum innerhalb der Grenze
  liegt, „zu hoch“ oder „zu tief“ nur, wenn |Cent| − Spielraum darüber liegt. Dazwischen bleibt
  ein schon gegebenes Urteil stehen, solange die Nadel auf seiner Seite der Grenze steht (so lässt
  ein kurzes Wackeln des Mittels es nicht aus- und angehen); sonst gibt es kein Urteil
  (`State::None`, die Nadel ist grau). Farbe und Pfeil widersprechen der Nadel also nie. Vor dem
  ersten vollen Mittel gibt es kein Urteil, in der Engine wie im Fenster; das Fenster beginnt bei
  jedem neuen Zielton von vorn, auch wenn es dessen Anfang nicht gesehen hat. Damit der
  Spielraum reicht, ist die Vibrato-Breite in dieser Zeit mindestens die halbe Spannweite der
  Tonhöhe über das letzte 1/6 s: Dieses Fenster enthält mindestens drei Viertel einer Periode
  (4,5 bis 7 Hz) und damit mindestens 0,85 der Breite; der Spielraum ist also mindestens 0,34 der
  Breite, das erste Mittel allein irrt höchstens um 0,30 (bei 4,5 Hz). Ohne Vibrato ist der
  Spielraum null: Farbe und Pfeil kommen nach etwa 0,17 s. Ein breites Vibrato nahe der
  ±5-Cent-Grenze wartet, bis das Urteil eindeutig ist, spätestens bis das zweite Mittel nach etwa
  0,38 s voll ist; dann ist der Spielraum null und jedes Urteil fällt.
- **Lücken im Ton** (ein Bogenwechsel, bis 120 ms): Die Mittel zählen Hops, nicht Zeit. Damit sie
  mit dem Vibrato im Takt bleiben, füllt `pushMean` jeden Hop der Lücke (und jeden Ausreißer) mit
  dem aktuellen Mittel. Was die Lücke vom Vibrato verpasst, verschiebt das Mittel noch, bis die
  Füllung beide Mittel verlassen hat; so lange (`unsureHops`, etwa 0,38 s ab 10 ms Lücke) ist die
  Messung wieder vorläufig, mit demselben Spielraum. Ohne das zeigten 1 589 von 9 072 Testtönen
  nach einer Lücke kurz ein falsches Urteil.
- **Grenzen:** Für ein Vibrato unter 4,5 Hz reicht der Spielraum nicht ganz (bei 4 Hz lässt das
  erste Mittel 0,41 der Breite übrig); das Urteil kann dort in der vorläufigen Zeit kurz falsch
  sein, folgt aber der Nadel. Bei einem Rutscher in den Ton oder einem Vibrato, das erst nach dem
  Anschlag einsetzt, hinkt das Mittel selbst hinterher; das Urteil folgt der Nadel, auch wenn
  beide dann kurz danebenliegen.
- **Bezug:** Die Engine misst immer temperiert und gibt zusätzlich den Abstand der reinen Stufe mit
  (`justOffset`); das Fenster wählt den Bezug. „Rein (Tonart)“ misst jede Skalenstufe als
  5-Limit-Intervall über dem Grundton der aktiven Tonart: 1/1, 16/15, 9/8, 6/5, 5/4, 4/3, 45/32,
  3/2, 8/5, 5/3, 9/5, 15/8. Töne außerhalb der Skala und Messungen ohne Tonart bleiben temperiert.
  Der Kammerton gilt: gemessen wird ab `a4Hz`, und die Zielfrequenz kommt von dort.
- **Aktive Tonart** (`Engine::intonationKey`): bei fester Tonart `keyRoot`/`scaleMode`; bei
  externen Chords die Akkord-Skala aus dem Kontext des `ChordTracker` (ihr Grundton ist die Tonika);
  bei **Auto-Scale die gefundene bzw. eingerastete Tonart** – vor dem ersten Lauf die feste.
- **Weg zum Fenster:** `Intonation::pack()` packt die Messung in ein `uint64_t` (Note, Merkmale
  einschließlich `provisional` in Bit 15, Grundton; Cent, reiner Abstand und Vibrato auf
  0,01 Cent). Es geht als `Engine::Meter::tune` → `AudioHost::Meters::tune` (ein Atomic) →
  `LiveFrame::tune` und kommt nie zerrissen an. Das Fenster (`IntonationMeter::show`) urteilt für
  den gewählten Bezug selbst, mit demselben Spielraum.
- **Kosten:** unter 0,1 µs pro Hop (gemessen 42 bis 94 ns, je nach Last des Testrechners); in der
  vorläufigen Zeit kommt die Spannweite über das erste Mittel dazu (125 Vergleiche, etwa 0,17 µs
  pro Hop).

::: hinweis
**Warum in der Engine und nicht im Fenster:** Vor der Integration lag nahe, die Anzeige im
Message-Thread aus den 30 Bildern pro Sekunde zu rechnen. Jedes Bild trägt aber nur den Messwert
des *letzten* Hops; ein Vibrato von 6 Hz, mit 30 Hz und schwankendem Takt abgetastet, lässt sich
nicht sauber mitteln, und ein Tonwechsel käme bis zu ein Bild plus Wartezeit später. In der Engine
kostet dieselbe Rechnung ein paar Dutzend Operationen pro Hop.
:::

### Die Anzeige

- **Skala** −50…+50 Cent mit einem Fenster ±5 Cent. Die Nadel zeigt das vibratofreie Mittel:
  smaragdgrün, wenn sauber, bernsteinfarben sonst, grau, solange es kein Urteil gibt (nicht
  eingeschwungen oder vorläufig und noch nicht eindeutig); jenseits von
  ±50 Cent eine Pfeilspitze am Rand. Das helle Band um die Nadel ist die Vibrato-Breite.
- **Wertzeile:** ▲ „zu hoch“ / ▼ „zu tief“ / ● „sauber“ (gezeichnet, keine Schriftzeichen) und die
  Cent-Zahl groß in der Zustandsfarbe. **Infozeile:** der Bezug („Temperiert“, „Rein über C“,
  „Temperiert (außer Tonart)“, „Rein: keine Tonart“; mit Bezug „Rein“ und noch ohne Messung
  „Rein (Tonart)“, denn die Tonart steht erst mit dem ersten Ton fest), „Vibrato ±NN ct“, wo Platz
  ist, und die Zielfrequenz.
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

- **Tests** (8 Gruppen): stehende Töne (+3 Cent sauber, ±12 Cent zu hoch/tief) haben ihr Urteil ab
  0,2 s; mit Spielraum urteilt `classify` nur eindeutig (3 Cent mit 1,5 Cent Spielraum sauber, mit
  4 Cent kein Urteil; −20 Cent mit 8 Cent zu tief; 9 Cent mit 5 Cent kein Urteil). Ein Raster aus
  24 990 Tönen (Vibrato 4,5 bis 7 Hz in sechs Stufen, Breite 0 bis ±50 Cent, Abweichung −12 bis
  +12 Cent in halben Cent, 12 Startphasen) zeigt kein eingeschwungenes Urteil, dem die gespielte
  Abweichung widerspricht, keines gegen die Nadel, und jeden Ton bis 0,385 s beurteilt; stehende
  Töne nach dem ersten Mittel. 4 838 der Töne haben ihr Urteil vor 0,2 s (vor allem ohne oder mit
  schmalem Vibrato); bei 4 fällt es kurz zurück auf „kein Urteil“, weil die Nadel selbst über die
  Grenze wandert. Vor dieser Korrektur zeigte dasselbe Raster 32 Töne mit kurz falschem und 3 802
  mit zurückgenommenem Urteil. 2 700 Töne mit Rutscher in den Ton (−40 Cent über 100 ms) oder
  wachsendem Vibrato: kein Urteil gegen die Nadel. 9 072 Töne mit einer Lücke von 30, 60 oder
  100 ms mitten im Vibrato: kein falsches Urteil. Vibrato 4,5–7 Hz
  ±40 Cent ohne Flackern und mit der Breite auf 15 % genau; ein Namenwechsel nach 18,7 ms bei
  Sprüngen und nach 49,3 ms bei einem 25 Cent zu tiefen Halbtonschritt, mit genau einem Neustart.
  Kurze Fehler des Detectors (eine Oktave hinauf, eine Oktave oder 19 Halbtöne hinunter; je 1 Hop,
  4, 12 und 15 ms) ändern weder den Zielton noch die Nadel (unter 1 Cent) noch die Vibrato-Breite
  (unter 5 Cent). Bei einem Vibrato um einen sauberen Ton zeigt kein eingeschwungener Hop „zu hoch“
  oder „zu tief“ (noch kein Urteil ist erlaubt), und ab 0,4 s ist jeder Hop „sauber“. Rein: E4 in
  C-Dur liegt 13,7 Cent unter temperiert, ein
  reines E4 zeigt „Rein“ 0 Cent. Kammerton 442: ein Ton mit 442 Hz zeigt 0 Cent, mit 440 als
  Kammerton +7,85 Cent. Durch die ganze Engine: Ein Vibrato-E4 mit +2 Cent ist in jedem Block sauber,
  der Schritt E4 → Fis4 wird nach 21,3 ms gelesen.
- **Unverändert:** Die Messung sendet nichts; die MIDI-Ausgabe der Einmess-Aufnahmen ist byte-gleich
  mit der Basis.
- **„Verzögerungsfrei“** heißt im Code: Der **Name** folgt nach 20 ms (Sprung) bzw. 50 ms (Schritt)
  oder sofort bei einem Anschlag. Die **Nadel** zeigt ein Mittel über etwa eine Vibrato-Periode
  (Gruppenlaufzeit ≈ 190 ms), wie es die Spezifikation mit dem „gleitenden Mittelwert“ verlangt.
  Farbe und Pfeil kommen nach etwa 0,17 s, wenn das Urteil eindeutig ist, sonst spätestens nach
  etwa 0,38 s; bis dahin ist die Nadel grau.
- **Grenzfall:** Ein Vibrato breiter als ±45 Cent, dessen Mitte mehr als etwa 40 Cent neben der
  Note liegt, kann den Zielton gelegentlich kippen; der Ton ist dann ohnehin fast einen Viertelton
  daneben.
- **Rein** ist 5-Limit über der Tonika: die kleine Septime 9/5, der Tritonus 45/32. Mit externen
  Chords ist die Tonika der Grundton der Akkord-Skala; die Ziele sind also auf den klingenden Akkord
  gestimmt.
- Die Anzeige ist **ab Werk eingeschaltet**; sie ändert nichts am Klang.

## Was noch aussteht

- **Am Instrument zu prüfen** (der Code ist nur synthetisch und mit Aufnahmen geprüft): ein neues
  Einmessen mit Schritt 8 und frei ausklingenden Saiten in Schritt 1 – danach erst arbeitet die
  Leersaiten-Unterdrückung mit ±15 Cent und skalierten Fenstern, und der Schätzer vergleicht den
  Klang; ob die Anzeige „Saite / Lage“ beim selben Ton in der 1. und 3. Lage wechselt; wie der
  Piezo-EQ auf der eigenen Geige klingt (E-Saite mit 0, 65 und 100 %, Präsenz auf den tiefen
  Saiten) und ob er bei schnellen Saitenwechseln ruhig bleibt; ob die Auto-Scale-Wechsel zur Musik
  passen und wie schnell sie einer Modulation folgen; ob die Nadel bei weitem Vibrato ruhig bleibt
  und auf der Bühne lesbar ist; wie sich Stärke, Abklingfenster und Re-Trigger anfühlen.
- **In der App zu prüfen:** das Fenster „Audio-Harmonizer“ ist jetzt 772 Pixel hoch und wird auf
  kleinen Bildschirmen verkleinert; ob es dort lesbar und bedienbar bleibt; der Assistent einmal von Schritt 7 über Schritt 8
  bis zum Ende (Profimodus bis Schritt 9).
- Danach: `tools/build-docs.sh` neu ausführen.
