# Version 2.4 {#version-24}

::: spez
**Stand: Spezifikation, wird nach der Integration ergänzt.** Dieses Kapitel beschreibt Version 2.4
nach ihrer technischen Spezifikation und nach der Basis im Repository (Commit „2.4 base: settings
for open-string suppression, piezo EQ and Auto-Scale“), in der bisher nur die Einstellungsfelder
angelegt sind. Die Algorithmen werden parallel entwickelt; Abschnitte, die sich auf deren Code
beziehen, sind nach der Integration zu prüfen und zu ergänzen (Dateinamen, Konstanten, Messwerte).
:::

Version 2.4 hat vier Schwerpunkte: eine stärkere **Leersaiten-Unterdrückung** mit
Summenfrequenz-Rechnung, ein **Einmessen der 1. und 3. Lage** mit einem lagenabhängigen
**Piezo-EQ** auf dem Audio-Ausgang, **Auto-Scale** (die Tonart aus den gespielten Noten) und eine
**Zielton- und Intonationsanzeige**. Dazu kommt diese Dokumentation.

## Was die Basis bereits festlegt

Die neuen Felder stehen schon in `core/Types.h` und bestimmen damit Namen, Bereiche und
Voreinstellungen:

| Feld | Bereich, Voreinstellung | Bedeutung |
|---|---|---|
| `HarmonySource::AutoScale` | Wert 2 | dritte Wahl der „Harmonie-Quelle“ |
| `StringCal { openHz, decayMs }`, `Settings::stringCal[7]` | 0 = nicht gemessen | pro Saite des Geigen-Presets (Index 0 = tiefste): exakte Tonhöhe der leeren Saite und Ausklingzeit (Abfall um 40 dB); ungemessen gilt die Nennstimmung |
| `bleedStrength` | 0…1, 0,75 | „Open-String Suppression Strength“: Tiefe des Kammfilters auf der leeren Saite und Gewicht der Summenfrequenz-Rechnung |
| `bleedWindowMs` | 100…2500 ms, 900 | „Open-String Decay Window“, pro Saite mit `stringCal[].decayMs` skaliert |
| `bleedRetrigger` | 0/1/2 (Low/Medium/High), 1 | „Re-Trigger Sensitivity“: wie leise ein neuer Strich auf der leeren Saite selbst sein darf, um die Sperre aufzuheben |
| `piezoTame` | 0…1, 0,65 | „Piezo Harshness Tame“: Glockenfilter 2,8–4,2 kHz bis −9 dB und Höhen-Shelf ab 6,5 kHz |
| `lowPresenceDb` | 0…+6 dB, +2 | „Low-String Presence“: Anhebung 1,8–2,8 kHz, invers zum String-Brightness-Index |
| `autoScaleConfidence` | 0,3…0,95, 0,6 | wie sicher die Tonart-Erkennung sein muss, bevor die Harmonie wechselt |
| `autoScaleNotes` | 8…16, 12 | Noten im Analysefenster |
| `autoScaleLock` | an/aus, nicht gespeichert | „Lock Scale“: die gefundene Tonart bleibt (wie die Freezes nicht im Preset) |

Die Bleed-Felder wirken nur mit eingeschalteter Leersaiten-Dämpfung (`bleedSuppression`). Der
Piezo-EQ wirkt **nur auf den Audio-Ausgang** (trockener Klang und Harmonizer-Stimmen); die
Erkennung bekommt weiterhin das rohe Signal.

## Leersaiten-Unterdrückung mit Summenfrequenz

**Problem:** Nachschwingende leere Saiten überlagern den neu gegriffenen Ton. Die Dämpfung von 2.3
(Kapitel 5.7) reicht nicht in allen Fällen: Der Tracker hängt am abklingenden Grundton der leeren
Saite oder springt zwischen beiden Frequenzen.

**Aktivierung (Zustandsautomat):** Nur wenn der unmittelbar vorherige Ton innerhalb ±15 Cent einer
*eingemessenen* leeren Saite (f_open, je nach Saitenzahl 4 bis 7) lag und ein neuer Einsatz oder
Bogenwechsel erkannt wird. Solange der Pegel der leeren Saite im Ausklingfenster über dem
Grundrauschen liegt, gilt f_open als bekannte Störfrequenz.

**DSP-Logik:**

1. **Kammfilter-Sperre:** Im Ausklingfenster werden f_open und ihre Obertöne 2·, 3·, 4·f_open stark
   gedämpft – außer bei einem neuen, isolierten Anschlag genau auf f_open.
2. **Summenfrequenz:** Überlagern sich leere Saite und neuer Ton im Piezo-Signal, entstehen durch
   Nichtlinearitäten am Steg Kombinationstöne (f_sum = f_open + f_target, f_diff = |f_target − f_open|).
   Findet die Spektralanalyse eine dominante Summenfrequenz, wird der Zielton direkt berechnet:

   ```
   f_target = f_sum − f_open
   ```

3. **Gegenprobe:** f_target wird gegen das Restspektrum (Grundton f_target und 2·f_target) und den
   Tonumfang des Instruments geprüft. Stimmt es, wird f_open ausgesperrt und sofort die Note für
   f_target ausgegeben.
4. **Protokoll:** In der Diagnose-Aufnahme werden pro Hop `OpenStringDecayActive`,
   `DetectedFOpen`, `DetectedFSum` und `CalculatedFTarget` (Hz) mitgeschrieben.

::: inferenz
**Einordnung in den bestehenden Code** (nach der Spezifikation und der Basis, vor der Integration):
Die Aktivierung entspricht dem „Scharf schalten“ des `BleedGuard` (bisher ±0,35 Halbtöne = 35 Cent
um die *nominale* leere Saite; neu ±15 Cent um die *eingemessene* Frequenz aus `stringCal`). Der
Kammfilter existiert bereits (d[n] = y[n] − y[n − P]); `bleedStrength` macht seine Tiefe einstellbar.
Die Summenfrequenz-Rechnung ist ein zusätzlicher Weg neben dem zweiten Detector: Dieser findet den
neuen Ton über seine eigene Periode, die Summenfrequenz über ein Spektrum. Dass beide Verfahren
gegeneinander abgewogen werden müssen (welches gewinnt bei Widerspruch?), ist eine Frage für die
Integration. Die Diagnose-Felder erweitern die Hop-Zeile von `DiagRing` (bisher 72 Byte).
:::

## Einmessen der 1. und 3. Lage und Piezo-EQ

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

## Auto-Scale

Ein gleitendes Analysefenster – ein Tonklassen-Histogramm der letzten 8 bis 16 Noten
(`autoScaleNotes`), gewichtet nach Dauer und Betonung – bestimmt laufend die wahrscheinlichste
Tonart und Skala (Dur, Moll, dorisch, mixolydisch, harmonisch und melodisch Moll). Mit
`harmonySource = AutoScale` folgen die diatonischen Harmoniestimmen (MIDI und Audio) automatisch
Tonartwechseln und Modulationen. Eine Konfidenzschwelle (`autoScaleConfidence`) und eine Hysterese
verhindern Springen bei Durchgangs- und chromatischen Tönen. Die erkannte Tonart wird angezeigt und
kann per Klick eingerastet werden (`autoScaleLock`, „Lock Scale“).

::: inferenz
Im bestehenden Code bietet sich der Weg der externen Chords an: Die Ausgabestufe bekommt über
`setChord` einen `chord::Context` mit Skala und Pentatonik (R9). Auto-Scale kann denselben Kontext
liefern – ohne Akkordtöne, nur mit Skalenmaske – und damit Filter, Harmonie und Umstimmen (R9c/d)
wiederverwenden. Die Hysterese hat ein Vorbild im Tonart-Kontext des `ChordTracker`
(`kSwitchMargin = 1.25`, `kDecay = 0.8`). Die Skalen der Spezifikation sind alle in `scale::kScales`
vorhanden (Indizes 0, 5, 1, 4, 7, 8). Wichtig für die Echtzeit: Das Histogramm sollte nur bei
Notenwechseln aktualisiert werden (wie die Akkord-Erkennung nur beim Abschluss eines Anschlags).
:::

## Zielton- und Intonationsanzeige

Eine kontrastreiche, verzögerungsfreie Anzeige zeigt den erkannten Zielton (Notenname und Oktave)
und die Abweichung in Cent – zum temperierten oder zum Skalenton der aktiven Tonart. Gegen Flackern
bei Vibrato trennt sie den schnellen Vibrato-Hub vom gleitenden Mittel der Tonhöhe. Im Fenster
±5 Cent leuchtet sie ruhig grün; Abweichungen nach oben oder unten zeigen klare
Richtungs-Indikatoren.

::: inferenz
Die Daten dafür sind bereits da: `Engine::Meter::pitch` (gebrochene MIDI-Note, pro Hop) und der
Kammerton. Die Vibrato-Trennung kann dem Muster des NoteTrackers folgen (`Smoothed`: gleitendes
Mittel, Totzone) oder dem 60-ms-Mittel der Glide-Erkennung. Die Anzeige läuft im Message-Thread mit
30 Hz; „verzögerungsfrei“ heißt hier: ohne zusätzliche Glättung über das Vibrato-Mittel hinaus.
:::

## Was nach der Integration zu ergänzen ist

- Dateien, Klassen und Konstanten der vier Bereiche (Kapitel 2 Modultabelle, Anhang B Dateikarte).
- Die Reihenfolge in `Engine::analyseHop` (Kapitel 4) und die Kosten im Audio-Thread (Kapitel 3).
- Die Einmess-Schritte der 3. Lage (Kapitel 5.9) und das Schema des Profimodus-Berichts.
- Die neuen Bedienelemente und MIDI-Parameter (Kapitel 6), die Diagnose-Spalten (Kapitel 5.13).
- Messwerte der Einmess-Aufnahmen vor/nach (wie in Kapitel 7), CHANGELOG-Eintrag 2.4.0.
- Danach: `tools/build-docs.sh` neu ausführen.
