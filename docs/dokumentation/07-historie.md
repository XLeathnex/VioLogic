# Versions- und Funktionshistorie {#historie}

::: kapitelvorspann
VioLogic ist in drei Wochen von einem Pitch-to-MIDI-Wandler zu einem Bühnenwerkzeug mit Harmonizer,
Kamera und Einmessen gewachsen. Dieses Kapitel zeigt für jede Version, was dazukam, wo es im Code
steht und warum. Quellen sind `CHANGELOG.md` (der Abschnitt einer Version erscheint in der App unter
Einstellungen, wenn man die Version auswählt) und die Commit-Geschichte.
:::

```{=html}
<figure>
<svg viewBox="0 0 680 150" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="9">
  <line x1="20" y1="70" x2="660" y2="70" stroke="#47494e" stroke-width="1.5"/>
  <g font-weight="600">
  <circle cx="40" cy="70" r="5" fill="#9aa0a8"/><text x="40" y="58" text-anchor="middle">1.0</text>
  <circle cx="75" cy="70" r="5" fill="#9aa0a8"/><text x="75" y="58" text-anchor="middle">1.1</text>
  <circle cx="110" cy="70" r="5" fill="#f07a24"/><text x="110" y="58" text-anchor="middle">1.2</text>
  <circle cx="145" cy="70" r="5" fill="#f07a24"/><text x="145" y="58" text-anchor="middle">1.3</text>
  <circle cx="195" cy="70" r="5" fill="#f07a24"/><text x="195" y="58" text-anchor="middle">1.4</text>
  <circle cx="245" cy="70" r="5" fill="#f07a24"/><text x="245" y="58" text-anchor="middle">1.5</text>
  <circle cx="345" cy="70" r="6" fill="#d2224a"/><text x="345" y="58" text-anchor="middle">2.0 / 2.1</text>
  <circle cx="460" cy="70" r="6" fill="#d2224a"/><text x="460" y="58" text-anchor="middle">2.2</text>
  <circle cx="560" cy="70" r="6" fill="#d2224a"/><text x="560" y="58" text-anchor="middle">2.3 / 2.3.1</text>
  <circle cx="640" cy="70" r="6" fill="#d2224a"/><text x="640" y="58" text-anchor="middle">2.4</text>
  </g>
  <g fill="#5d626b" font-size="8.5">
  <text x="57" y="90" text-anchor="middle">21.11.</text><text x="160" y="90" text-anchor="middle">21.–22.11.</text><text x="245" y="90" text-anchor="middle">23.11.</text>
  <text x="345" y="90" text-anchor="middle">28.11.</text><text x="460" y="90" text-anchor="middle">4.12.</text><text x="560" y="90" text-anchor="middle">12.12.</text><text x="640" y="90" text-anchor="middle">13.12.</text>
  </g>
  <text x="40" y="118" fill="#5d626b">ViolinMIDI</text><text x="160" y="118" fill="#f07a24">Archet</text><text x="460" y="118" fill="#d2224a">VioLogic</text>
  <text x="20" y="140" fill="#5d626b" font-size="8">Alle Daten 2026. Grau: ViolinMIDI, Orange: Archet, Rot: VioLogic.</text>
</svg>
<figcaption><b>Abbildung 7.1</b> – Zeitleiste der Versionen.</figcaption>
</figure>
```

## 1.0 bis 1.1: der Wandler (ViolinMIDI)

**1.0.0 (21.11.2026)** – Erste Version: Tonhöhe der Geige als MIDI, drei Modi für das Tonziehen
(`BendMode`), laufende Lautstärke über Expression. Im Code: `Engine`, `PitchDetector` (NSDF mit
wachsendem Fenster), `NoteTracker` (Legato, Neuanschlag, Bend), `AudioHost` mit virtuellem Port,
die Werkzeuge `violinmidi_wav`, der Test-Harness mit synthetischen Geigentönen (`tests/Synth.h`),
Selbsttest (`--selftest`) und Stresstest. Lizenz AGPLv3.

**1.1.0** – MIDI-Kanal wählbar (`midiChannel`), Update-Knopf und Versionsliste mit „Diese Version
verwenden“ (`app/Updater.*`; Versionen unter `Application Support/ViolinMIDI/Versions`).
**1.1.1** – Die Versionsliste wird als einfache Datei geladen (`versions.json`); die GitHub-API hatte
Abfragen in geteilten Netzen zeitweise abgelehnt.

## 1.2 bis 1.5: das Werkzeug (Archet)

**1.2.0 (21.11.)** – Neuer Name Archet, Icon, neue Oberfläche, zentrale Einstellungen
(`SettingsStore` mit Schema). Das CHANGELOG führt diese Punkte unter 1.3.0; im Repository ist 1.2.0
eine eigene Release („Release 1.2.0: Archet – new name, icon and interface, central settings“).
Bundle und MIDI-Port behalten den Namen ViolinMIDI, damit Updates und die MainStage-Einrichtung
bleiben.

**1.3.0 (21.11.)** – Tonart und **Tonart-Filter** (`keyFilter`, `pentatonic`, „Pentatonik-Ton
halten“), **Dreiklang** auf einem zweiten Kanal (Vorläufer der Harmonie, `triad`), Pitch-Bend-Bereich
bis ±0,2 Halbtöne, stufenlose Vibrato-Glättung, **MIDI-Fernsteuerung** mit Lernen
(`app/MidiRemote.*`), Hauptschalter (Leertaste), sofortiges Speichern für jede Version. Technisch
wichtig: MIDI wird **alle 256 Samples** gesendet (`kChunk`, Kapitel 3). Die Ausgabestufe entsteht als
Filter hinter dem Tracker; `SpscRing` kommt für die Fernsteuerung.

**1.4.0 (22.11.)** – Der große Harmonie-Ausbau: **Voicings** (`scale::kVoicings`, freies Voicing bis
10 Stimmen von −24 bis +24), Harmonie-Modus diatonisch/chromatisch, neue Skalen (harmonisch und
melodisch Moll, phrygisch-dominant, Pentatoniken, Blues), **Freeze** für Solo und Harmonie (R7),
**MPE** (R6), **Presets** mit Programmwechsel (`app/PresetStore.*`), **zwei Schwellen** In/Out
statt einer, einzeln schaltbare Oktav-Wächter in Millisekunden, Dynamik-Ziel und -Glättung,
**Artikulation**. Behoben: Akkorde blieben beim Gleiten nicht in der Tonart – seither richtet sich
der Grundton nach der klingenden Tonhöhe (R4a). 46 Testgruppen.

**1.5.0 (23.11.)** – Latenz: Der Audio-Puffer fiel unbemerkt auf 512 Samples zurück (jetzt klein,
solange nicht gewählt, `bufferChosen`), und die Harmonie kam in 1.4.0 bis zu 29 ms nach dem Soloton
(jetzt im selben Augenblick). Werks-Preset **„Lowest Latenz“**. **Tracking-Filter**: Sprung-Wächter
und Überbrückung (`jumpGuard`, `bridgeMs`). **Nachklingen** (R8: Spiel-Überlappung, Ausklingen).
**Harmonie-Offset**. Erster **Audio-Harmonizer** (Korpus-Erhalt, Bogen-Variation, Vibrato-Kopplung,
Stereo, Piezo-Glättung, Dry-Kill). Erste **Kamera-Steuerung** (Höhe des Geigenhalses als Controller,
Nicken und Kopfschütteln als Schalter). 61 Testgruppen.

## 2.0 und 2.1: VioLogic

**2.0.0 (28.11.)** – Neuer Name **VioLogic**, Logo, Farbkonzept aus dem Logo (Anthrazit,
Karmesinrot, Silber; `app/Brand.h`), Start-Animation, Tooltips überall. Der MIDI-Ausgang heißt jetzt
„VioLogic“ (in MainStage einmal neu zuordnen). Echtzeit-Grafik mit Pegelkurve und Zoom.
**Voicing-Matrix** für jede Harmonieart („FV“), diatonisch auch im freien Voicing. Der
**Harmonizer** wurde neu geschrieben: eigenes Fenster, **Formant- und High-Cut-Kurven** über der
Tonhöhe (`core/Curve.h`), **Drop Voicing**, **Ensemble-Entkopplung**. Kamera als **XY-Pad** mit
Totzone und Fadenkreuz. Behoben: Zwei Versionen konnten gleichzeitig laufen und jede Note doppelt
senden.

**2.1.0 (28.11.)** – **Externe Chords** (`ChordTracker`, `chord::`, R9, `app/ChordInput.*`),
„Nur Pentatonik-Töne“, „Ton halten“ für jeden Filter, **automatisches Einmessen** (`vm::calib`,
Normal- und Profimodus), **Instrumenten-Profile** (Erkennungswerte gehören zur Geige), Harmonizer-
Ausgabegerät und Kanalpaar im Harmonizer-Fenster (`OutputRouting`), Kamera mit **Farbmarker**,
**Schnecken-Geste** für Chord Freeze und **Bogenhand** (Regeln B1–B7), Grafik 75/25, Vollbild,
**kein Rückfall auf eine alte Version** (`UpdatePolicy`). Umbenennungen: „Ausklingen“,
„Anschlagstärke“, „Ton halten“.

**2.1.1 und 2.1.2 (28.11.)** – Vollbild-Korrekturen: 2.1.0 ließ sich nicht bedienen, wenn es im
Vollbild startete. 2.1.1 benutzte den macOS-Vollbildmodus, 2.1.2 kehrte zu einem eigenen Vollbild
zurück, das den Bildschirm zwischen Menüleiste und Dock füllt (`WindowLayout`, `WindowRoot`). Lehre:
Der native Vollbildmodus von macOS (eigener Space) verträgt sich nicht mit einer App, die neben
MainStage bedient wird.

## 2.2: Erkennung, Effizienz, Bühne (4.12.)

- **Erkennung D1–D5** (Kapitel 5.3): Fehltöne 176 → 78, Geistertöne 59 → 13, Oktavfehler 90 → 58
  in den Einmess-Aufnahmen; „Halbtöne“ ohne Zwischen-Halbtöne; Neuanstrich aus langsamem Abfall.
- **Rechenzeit:** Detector bei B♭1 etwa ¼, bei G3 etwa ½; mit Harmonizer insgesamt etwa ⅓.
  Minimiert zeichnet VioLogic nichts, die Kamera rechnet nur, wenn ihr Fenster sichtbar ist.
- **Zwei Preset-Ebenen:** Geigen-Preset und Sound-Presets; Saitenwahl 4/5/6/7.
- **Grundton in Harmonien**, **Glissando-Sperre** (`GlissDetector`), **MIDI-Hauptstimme** und
  **MIDI-Harmonien** getrennt schaltbar, kein Pitch Bend auf dem Harmonie-Kanal, kein Nachklingen
  unter 50 ms.
- **Harmonizer:** Knackser beim Bogenwechsel 101 → 29, kein Anschwellen beim Absetzen, Formant und
  High-Cut je Stimme.
- **Double-String-Erkennung (Beta)**, **Performance-Ansicht**, Akkordanzeige aller klingenden Töne,
  Notenrolle in der Grafik, **MIDI-Rückmeldung** (`StatusFeedback`), Kamera-Zuordnungen im Preset,
  **Hörbeispiele** im Einmessen, Pegel der Harmonien pro Saite.

## 2.3 und 2.3.1: Sicherheit und Diagnose (12.12.)

**2.3.0:**

- Harmonizer-Knackser bei Saiten- und Oktavsprüngen behoben (`AudioPitchGuard`): Die Stimmen folgten
  während des Sprungschutzes jeder einzelnen Schätzung.
- **„Ganz sicher“** (C1–C3, `CertainGate`): Fehltöne 127 → 76, Geistertöne 53 → 11, Oktavfehler
  5 → 2 gegenüber „Sicher“.
- **Leersaiten-Dämpfung** (`BleedGuard`), **Double-String repariert** (künstliche Doppelgriffe ohne
  Hauptnote 11 von 60 → 0) und **2. Ton auf eigenem Kanal**.
- **Grafik mit Ebenen** (orange MIDI, grün Audio, rot „still mit Grund“, `Silent`).
- **Diagnose-Aufnahme** (10 min, `DiagRing`), **Harmonie halten** mit Step-Modus (`ChordFreeze`),
  **eigene Voicings**, Schalter **„MIDI an/aus“**, **Tonhöhen-Glättung** des Harmonizers.
- Kompatibilität: Mit den Standardwerten sendet 2.3 in den Einmess-Aufnahmen genau dieselben Noten
  wie 2.2.

**2.3.1:** Ringing Hold – die Harmonie flatterte bei „Ganz sicher“, während ein Ton zwischen In und
Out ausklang (124 → 14 falsche Töne im Ausklang); ein Ton behält beim Ausklingen seine Tonhöhe, wenn
die Erkennung auf einen Oberton springt. Behoben: Bei gezupften leeren Saiten mit nachklingender
Nachbarsaite im Quintabstand las die Erkennung die gemeinsame Periode eine Oktave unter der tieferen
Saite (Kapitel 5.1). Neuer Test für feste Harmonien (FV) mit ausgeschalteten MIDI-Ausgängen.

## 2.4: Leersaiten, Lage, Tonart, Intonation (13.12.)

**2.4.0 (13.12.2026)** – Stand dieser Dokumentation (Kapitel 8).

- **Leersaiten-Unterdrückung** erweitert (`BleedGuard`, neu `core/Fft.h`): eingemessene Saiten mit
  ±15 Cent, „Stärke“, „Abklingfenster“ (begrenzt nur den neuen Teil; die Dämpfung von 2.3 läuft
  bis zum Verklingen), „Re-Trigger“, Summenfrequenz mit Gegenprobe, vier
  Protokollwerte und fünf neue Spalten in `tracking.csv`; die drei Optionen gehören wie der
  Schalter zum Geigen-Preset. Mit nicht eingemessenen Saiten klingt sie wie 2.3 (Einmess-Aufnahmen
  mit den Einstellungen des Geigers: weiter 41 Fehltöne auf den Leersaiten-Aufnahmen).
- **Einmessen der 1. und 3. Lage, Piezo-EQ** (`CalibrationTone.cpp`, `StringTone`, `PiezoEq`): neuer
  Schritt 8 „3. Lage auf jeder Saite“, in Schritt 1 freies Ausklingen; pro Saite Tonhöhe und
  Ausklingzeit der leeren Saite (`stringCal`) und Klang-Fingerabdrücke der 1. und 3. Lage
  (`stringTone`) im Geigen-Preset. Beim Spielen schätzt VioLogic Saite und Lage und steuert damit
  einen Piezo-EQ auf dem Audio-Ausgang („Piezo Harshness Tame“, „Low-String Presence“, Anzeige
  „Saite / Lage (geschätzt)“), nur mit dem Audio-Harmonizer.
- **Auto-Scale** (`AutoScale`, Regel R5e): dritte Harmonie-Quelle; die Tonart der letzten 8–16 Noten
  bestimmt Harmonie und Filter, „Lock Scale“ hält sie fest.
- **Zielton- und Intonationsanzeige** (`Intonation`, `IntonationView`): Zielton, vibratofreie
  Abweichung in Cent, grün innerhalb ±5 Cent, temperiert oder rein in der Tonart.
- **Programmdokumentation** als PDF (`docs/dokumentation/`, `tools/build-docs.sh`).
- Kompatibilität: Mit den Werkseinstellungen ist die MIDI-Ausgabe aller 46 Einmess-Aufnahmen
  byte-gleich mit 2.3.1; Leersaiten-Dämpfung und Audio-Harmonizer sind ab Werk aus. Der Piezo-EQ
  ändert nie die Noten, startet aber mit den Werkswerten, die die Spezifikation festlegt (65 % und
  +2 dB), auch in alten Presets. Das ist eine bewusste, von der Spezifikation verlangte Ausnahme
  von der Regel „neue Funktionen starten mit dem alten Verhalten“: Mit eingeschaltetem
  Audio-Harmonizer klingt 2.4 anders als 2.3; auf 0 % und 0 dB ist der Audio-Ausgang bitgleich mit
  dem Stand ohne EQ.
  Alte Dateien laden die Voreinstellungen der neuen Felder, ein Geigen-Preset von 2.3 gilt als
  nicht eingemessen; 2.3 liest die Harmonie-Quelle „Auto-Scale“ als „Externe Chords“. Die
  Intonationsanzeige ist ab Werk eingeschaltet – sie ändert nichts am Klang.

## Was über alle Versionen gleich blieb

| Konstante | Seit | Warum |
|---|---|---|
| Bundle `ViolinMIDI.app`, ID `app.violinmidi.ViolinMIDI` | 1.0 | Updates und Mikrofon-Freigabe |
| Kern ohne Abhängigkeiten, Engine-Schnittstelle `process(input, n, settings, out)` | 1.0 | Testbarkeit, gleiche Engine in App und Werkzeugen |
| Einstellungs-Schlüssel bleiben, neue kommen dazu; alte Dateien laden mit altem Verhalten | 1.3 | jede Version muss zu jeder anderen wechseln können |
| Indizes von Skalen und Voicings | 1.4 | stehen in Presets |
| Neue Funktionen starten „aus“ bzw. mit dem alten Verhalten (Ausnahme in 2.4: der Piezo-EQ, dessen Werkswerte die Spezifikation festlegt) | 2.1 | ein Update ändert nie unbemerkt den Klang |

::: warum
**Warum so konsequent abwärtskompatibel?** Weil Musiker Versionen wechseln – vor einem Auftritt
zurück zur vertrauten, danach wieder vor. Die Versionsliste in der App erlaubt das ausdrücklich.
Jede Version muss deshalb die Dateien jeder anderen lesen können, ohne etwas zu verlieren
(`ProfileStore` übernimmt unbekannte Schlüssel späterer Versionen unverändert), und ein Update darf
den Klang eines bestehenden Presets nur dort ändern, wo das CHANGELOG es ausdrücklich sagt.
:::
