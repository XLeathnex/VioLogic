# Funktionen und ihr Zusammenspiel {#funktionen}

::: kapitelvorspann
Dieses Kapitel geht vom Bedienelement aus: Für jedes Element des Hauptfensters und der
Nebenfenster steht hier, welches Feld es steuert, wo es im Code wirkt und mit welchen anderen
Funktionen es zusammenspielt. Die MIDI-steuerbaren Parameter sind in `app/Params.cpp` an einer
Stelle definiert (Kennung, Name, Art, Feld); dieselbe Liste speist das MIDI-Lernen, die
Statusrückmeldung und die Zuordnungs-Übersicht (`app/MappingPanel.*`).
:::

## Das Hauptfenster

Das Fenster (Voreinstellung 1260 × 724 Punkte) hat oben die **Live-Anzeige** (300 Punkte hoch,
große Notenanzeige links, Zeitleiste rechts: oben drei Viertel Tonhöhe, unten ein Viertel Pegel),
darunter sechs Spalten mit Bedienelementen und unten eine Statuszeile (Gerät, Puffer, Last,
Aussetzer, Latenz, „Diagnose speichern …“). Seit 2.1 gibt es einen eigenen Vollbildmodus (nicht den
von macOS, der sich mit MainStage nicht vertrug: 2.1.1/2.1.2) und eine Performance-Ansicht (2.2)
mit großen Schaltflächen für die Bühne.

```{=html}
<figure>
<svg viewBox="0 0 680 250" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="9">
  <rect x="5" y="5" width="670" height="240" rx="6" fill="#1b1c1f"/>
  <rect x="14" y="14" width="652" height="92" rx="4" fill="#131417"/>
  <text x="60" y="66" fill="#e9edf2" font-size="26" font-weight="700" text-anchor="middle">A4</text>
  <text x="60" y="84" fill="#c8cdd4" font-size="8" text-anchor="middle">+3 ct · Harmonie C–E</text>
  <path d="M120,70 C 170,68 190,40 240,42 C 300,44 320,60 370,58 C 430,56 470,30 520,32 C 570,34 600,50 655,48" fill="none" stroke="#d2224a" stroke-width="2"/>
  <path d="M120,80 C 170,78 190,50 240,52 C 300,54 320,70 370,68" fill="none" stroke="#22b07c" stroke-width="1.2"/>
  <rect x="120" y="88" width="535" height="3" fill="#f07a24"/>
  <path d="M120,104 L180,96 L260,98 L340,95 L420,99 L520,94 L655,97" fill="none" stroke="#c8cdd4" stroke-width="1"/>
  <text x="125" y="26" fill="#c8cdd4" font-size="8">Tonhöhe (¾) · Stimmen grün · MIDI orange · Pegel (¼)</text>
  <g fill="#e9edf2" font-weight="600">
    <text x="20" y="124">Eingang</text><text x="130" y="124">Erkennung</text><text x="240" y="124">Tonhöhe</text>
    <text x="350" y="124">Tonart</text><text x="460" y="124">Harmonie</text><text x="570" y="124">MIDI</text>
  </g>
  <g fill="#c8cdd4" font-size="8">
    <text x="20" y="140">Geigen-Preset</text><text x="20" y="154">Pegel</text><text x="20" y="168">Verstärkung</text><text x="20" y="182">In-Schwelle</text><text x="20" y="196">Out-Schwelle</text>
    <text x="130" y="140">Ansprache</text><text x="130" y="154">Saiten / Tiefster Ton</text><text x="130" y="168">Kammerton</text><text x="130" y="182">Tracking-Filter</text><text x="130" y="196">Artikulation</text>
    <text x="240" y="140">Bewegung</text><text x="240" y="154">Pitch-Bend-Bereich</text><text x="240" y="168">Vibrato-Glättung</text><text x="240" y="182">Spiel-Überlappung</text><text x="240" y="196">Ausklingen</text>
    <text x="350" y="140">Harmonie-Quelle</text><text x="350" y="154">Tonart / Skala</text><text x="350" y="168">Nur Töne der Tonart</text><text x="350" y="182">Nur Pentatonik-Töne</text><text x="350" y="196">Ton halten</text>
    <text x="460" y="140">Harmonie / Grundton</text><text x="460" y="154">Voicing</text><text x="460" y="168">Harmonie-Modus</text><text x="460" y="182">Glissando-Sperre / Double</text><text x="460" y="196">Harmonie-Offset</text>
    <text x="570" y="140">MIDI-Kanal</text><text x="570" y="154">Double: 2. Ton</text><text x="570" y="168">Dynamik</text><text x="570" y="182">Dynamik-Ziel</text><text x="570" y="196">Dynamik-Glättung</text>
  </g>
  <rect x="14" y="214" width="652" height="22" rx="3" fill="#131417"/>
  <text x="22" y="229" fill="#c8cdd4" font-size="8">Presets · Profile · Harmonizer … · Kamera … · Einmessen … · Alle Noten aus · Statuszeile: Gerät, Puffer, Last, Latenz · Diagnose speichern …</text>
</svg>
<figcaption><b>Abbildung 6.1</b> – Schema des Hauptfensters (Farben aus <code>app/Brand.h</code>): Live-Anzeige oben, sechs Spalten, Leiste unten.</figcaption>
</figure>
```

### Spalte „Eingang“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Geigen-Preset | `ProfileStore`, `ProfileValues` | wählt das Profil; lädt die 16 Profilwerte. Ein Sound-Preset ändert sie nicht. |
| Pegel | `Meter::levelDb`, Eingangsspitze | Anzeige mit In-/Out-Marken |
| Verstärkung | `inputGainDb` | nur Analyse; nicht der Harmonizer (`harmonyTrimDb`) |
| In-Schwelle | `gateDb` (−45 dBFS) | über ihr darf eine Note beginnen; Leerlauf-Abschaltung 18 dB darunter |
| Out-Schwelle | `gateOffDb` (−51 dBFS) | unter ihr endet eine Note; nie über In. Mit „Ton halten“ und Ausklingen die Grenze des Haltens. |

### Spalte „Erkennung“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Ansprache | `response` (Schnell/Normal/Sicher/Ganz sicher) | Fenster des Detectors und alle Bestätigungen (5.3); „Ganz sicher“ auch `CertainGate` im Harmonizer |
| Saiten / Tiefster Ton | `lowestNote` (34) | Suchbereich, Hochpass, leere Saiten (Leersaiten-Prüfung, BleedGuard, Einmessen); 4–7 Saiten |
| Kammerton | `a4Hz` (440, UI 430–450) | alle Umrechnungen Hz ↔ Note |
| Tracking-Filter | `octaveAttackGuard/Ms`, `octaveSustainGuard/Ms`, `jumpGuard` + 3 Werte, `bridgeMs`, `bleedSuppression` | fünf Schutzfunktionen in einem Feld (Kapitel 5.3, 5.7); alle im Geigen-Preset |
| Artikulation | `articulation` (Aus/Sanft/Stark) | Anschlagstärke aus der Steigung des Einsatzes |

### Spalte „Tonhöhe“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Bewegung | `bendMode` | Stufenlos / Geglättet / Halbtöne (5.3). Mit MPE und Harmonie: Harmonie-Kanal nie gebogen (R4e). |
| Pitch-Bend-Bereich | `bendRangeSemis` (±2) | muss zum Instrument passen; mit MPE fest 48 |
| Vibrato-Glättung | `vibratoSmoothing` (0,5) | nur „Geglättet“: Fensterlänge bis 360 ms |
| Spiel-Überlappung | `overlapMs` (0–1500) | R8a; im Harmonizer Schicht-Überblendung |
| Ausklingen | `releaseMs` (0–3000) | R8b; im Harmonizer Schleife mit Ausblendung |

### Spalte „Tonart“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Harmonie-Quelle | `harmonySource` | feste Tonart / Externe Chords (Eingang unter „…“) / 2.4 Auto-Scale |
| Tonart, Skala | `keyRoot`, `scaleMode` | Filter (R1) und diatonische Harmonie; bei externen Chords die Start-Tonart |
| Nur Töne der Tonart | `keyFilter` (+ `pentatonic`) | R1 |
| Nur Pentatonik-Töne | `pentaFilter` | R1; bei externen Chords die Pentatonik des Akkords |
| Ton halten | `pentaSustain` | R1c; nur mit einem der Filter |

### Spalte „Harmonie“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Harmonie | `triad`, `triadChannel` (2) | R4; mit `audioHarmony` auch als Klang |
| Grundton in Harmonien | `rootInHarmony` | R4h; im Harmonizer `Frame::root` |
| Voicing | `voicing`, `voicingVoices`, `freeVoicing`, `voicingEdited` | Matrix im Harmonizer-Fenster, „FV“ |
| Harmonie-Modus | `harmonyMode` bzw. `chordMode` | diatonisch/chromatisch; bei externen Chords Pentatonik/Diatonisch/Hybrid A/B |
| Glissando-Sperre | `glissLock` | R4g, MIDI und Audio |
| Double | `doubleString` | Beta; schränkt andere Funktionen ein (`DoubleString::restrict`) |
| Harmonie-Offset | `harmonyOffset` (−0,5…0) | Stimmen leiser (Anschlag und Dynamik) |

### Spalte „MIDI“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| MIDI-Kanal | `midiChannel`, `mpe` | mit MPE Kanäle 2–16 (R6) |
| Double: 2. Ton | `doubleChannel` | 0 = Hauptkanal, sonst eigener Kanal (R10) |
| Dynamik | `dynamics` | Anschlag und Verlauf / Nur Anschlag / Feste Stärke (`fixedVelocity`) |
| Dynamik-Ziel | `dynamicsTarget` | CC11 / CC1 / CC2 / CC1+CC11 |
| Dynamik-Glättung / Anschlagstärke | `dynamicsSmoothingMs` bzw. `fixedVelocity` | derselbe Platz, je nach Dynamik-Modus |

## Nebenfenster

| Fenster | Datei | Inhalt |
|---|---|---|
| Harmonizer … | `app/VoicingPanel.*`, `app/CurveEditor.*` | Audio-Harmonizer an/aus, Pegel, Trim, Kurven (Formant, High-Cut, Pegel), Voicing-Matrix, Drop Voicing, Ensemble, Stereo, Vibrato-Kopplung, Tonhöhen-Glättung, Nur Harmoniestimmen, Ausgabegerät und Kanalpaar |
| Externe Chords („…“) | `app/ChordPanel.*` | MIDI-Eingang, Trenn-Note, ganzes Keyboard, Latch, Hybrid-B-Zeit, Akkord zurücksetzen |
| Kamera … | `app/CameraPanel.*` | Kamera wählen, Vorschau, Pad (Achsen, Controller, Totzone, Kurven), Marker-Pipette, Gesten, Bogenhand, Kamera-Presets |
| Einmessen … | `app/CalibrationWizard.*` | Normal- oder Profimodus, Schritte mit Beispielen, Bericht, Übernehmen |
| Einstellungen … | `app/SettingsPanel.*`, `app/AudioPanel.*`, `app/MappingPanel.*`, `app/DiagnosisPage.h`, `app/AboutPanel.*` | Audio-Gerät und Puffer, MIDI-Ports, Fernsteuerung und Rückmeldung, Zuordnungen, Diagnose, Versionen |
| Performance-Ansicht | `app/PerformanceView.*` | große Schaltflächen und Anzeigen (Freeze, Presets, Last, Akkord) |

## MIDI-steuerbare Parameter

Die folgende Liste ist `app/Params.cpp` entnommen (Reihenfolge wie dort). Art: S = Schalter,
A = Auswahl, R = Regler, T = Aktion (Taster).

| Kennung | Name | Art | Feld |
|----------|------------|--|----------|
| `enabled` | Tonhöhenerkennung | S | `enabled` |
| `keyFilter` | Nur Töne der Tonart | S | `keyFilter` |
| `pentaFilter` | Nur Pentatonik-Töne | S | `pentaFilter` |
| `keyRoot` | Grundton | A | `keyRoot` |
| `scaleMode` | Skala | A | `scaleMode` |
| `pentaSustain` | Ton halten | S | `pentaSustain` |
| `triad` | Harmonie | S | `triad` |
| `voicing` | Voicing | A | `voicing` |
| `harmonyMode` | Harmonie-Modus | A | `harmonyMode` |
| `chordMode` | Harmonie-Modus (Externe Chords) | A | `chordMode` |
| `triadChannel` | Harmonie-Kanal | A | `triadChannel` |
| `harmonyOffset` | Harmonie-Offset | R | `harmonyOffset` |
| `rootInHarmony` | Grundton in Harmonien | S | `rootInHarmony` |
| `glissLock` | Glissando-Sperre | S | `glissLock` |
| `doubleString` | Double-String-Erkennung (Beta) | S | `doubleString` |
| `doubleChannel` | Double-String: Kanal 2. Ton | A | `doubleChannel` |
| `midiMain` | MIDI-Hauptstimme | S | `midiMain` |
| `midiHarmony` | MIDI-Harmonien | S | `midiHarmony` |
| `audioHarmony` | Audio-Harmonizer | S | `audioHarmony` |
| `harmonyGain` | Harmonie-Pegel (Audio) | R | `harmonyGainDb` |
| `harmonyTrim` | Harmonizer-Eingang (Trim) | R | `harmonyTrimDb` |
| `dropVoicing` | Drop-Voicing (Audio) | S | `dropVoicing` |
| `ensemble` | Ensemble-Entkopplung | R | `ensemble` |
| `harmonyPitchSmoothing` | Tonhöhen-Glättung (Audio) | R | `harmonyPitchSmoothing` |
| `dryKill` | Nur Harmoniestimmen (Wet) | S | `dryKill` |
| `freezeSolo` | Freeze Solo | S | `freezeSolo` |
| `freezeHarmony` | Freeze Harmonie | S | `freezeHarmony` |
| `freezeHarmonyButton` | Harmonie halten (Taster, 4 s = Step) | S | `freezeHarmony` über `ChordFreeze` |
| `bendMode` | Bewegung | A | `bendMode` |
| `vibratoSmoothing` | Vibrato-Glättung | R | `vibratoSmoothing` |
| `octaveAttackGuard` | Anstreich-Schutz | S | `octaveAttackGuard` |
| `octaveSustainGuard` | Oktavsprung-Sperre | S | `octaveSustainGuard` |
| `articulation` | Artikulation | A | `articulation` |
| `jumpGuard` | Sprungschutz | S | `jumpGuard` |
| `bleedSuppression` | Leersaiten-Dämpfung | S | `bleedSuppression` |
| `bridge` | Überbrückung | R | `bridgeMs` |
| `overlap` | Spiel-Überlappung | R | `overlapMs` |
| `release` | Ausklingen | R | `releaseMs` |
| `gate`, `gateOff` | In-/Out-Schwelle | R | `gateDb`, `gateOffDb` |
| `gain` | Verstärkung | R | `inputGainDb` |
| `dynamics`, `dynamicsTarget` | Dynamik, Dynamik-Ziel | A | `dynamics`, `dynamicsTarget` |
| `dynamicsSmoothing` | Dynamik-Glättung | R | `dynamicsSmoothingMs` |
| `midiChannel` | MIDI-Kanal | A | `midiChannel` |
| `mpe` | MPE-Modus | S | `mpe` |
| `lowestNote` | Tiefster Ton | A | `lowestNote` |
| `tuning` | Kammerton | R | `a4Hz` |
| `presetNext`, `presetPrevious` | Nächstes/Vorheriges Preset | T | `PresetStore` |
| `profileNext`, `profilePrevious` | Nächstes/Vorheriges Geigen-Preset | T | `ProfileStore` |
| `panic` | Alle Noten aus | T | `AudioHost::requestAllNotesOff` |
| `chordReset` | Akkord zurücksetzen | T | `Engine::chordReset` |
| `padZero`, `padCentre` | Kamera: Nullpunkt / Totzone mittig | T | `CameraLogic` |
| `gestureNod`, `gestureShake` | Kamera: Kopfnicken/-schütteln an/aus | T | `CameraSettings` |
| `performanceView` | Performance-Ansicht an/aus | T | `MainComponent` |
| `freezeStep` | Freeze Harmonie: Step-Modus an/aus | T | `ChordFreeze` |
| `midiOutputs` | MIDI an/aus | T | `midiMain`, `midiHarmony` (merkt sich den vorigen Zustand) |

## Wie die Funktionen ineinandergreifen

Die meisten Fragen von Nutzern und Entwicklern betreffen nicht eine Funktion, sondern ihr
Zusammenspiel. Die wichtigsten Wechselwirkungen:

| Wenn … | dann … | Ort |
|--------|----------------|-------|
| der Hauptschalter aus ist | endet alles einmal (CC123), danach nur Pegelmessung; Akkord-Keyboard läuft weiter | `Engine::analyseHop`, `silenceOutput` |
| MIDI-Hauptstimme aus ist | läuft alles weiter (auch Harmonie, Harmonizer, Freeze); nur die Ausgabe wird abgeschnitten, beim Einschalten werden Controller nachgesendet | `Engine::filterMidiOutputs` |
| MPE an ist | Bend-Bereich 48, Kanäle 2–16, Harmonie-Kanal wird übersprungen, Ausblenden auch über Channel Pressure, kein Double-String-Ton | `Engine::effective`, R6, R8c, R10 |
| Double-String an ist | Sprung-Wächter aus, Harmonie nur Oktaven, Harmonizer → OctaveShifter (20 ms Überblendung) | `DoubleString::restrict`, R4h, `kModeFadeMs` |
| „Ganz sicher“ gewählt ist | Detector-Fenster wie „Sicher“, C1–C3 im Tracker, `CertainGate` stummt den Harmonizer bei Zweifel | 5.3, 5.6 |
| externe Chords aktiv sind | Filter-Maske = Akkord-Skala, Stimmen nach Chord-Modus, neue Akkorde stimmen um (MIDI und Audio gleiten) | R9, `Frame::revoice` |
| Glissando-Sperre an ist | MIDI-Harmonie und Audio-Stimmen bleiben bei Rutschern auf dem letzten Anschlag | R4g, `GlissDetector`, `Engine::updateHarmonizerFrame` |
| Freeze Harmonie scharf ist, aber nichts klingt | die nächste Harmonie wird eingefroren; im Audio erst nach 0,25 s Ton | R7a, `kFreezeLeadInSec` |
| Ton halten an ist | gehaltene Noten werden nicht gebogen, klingen nicht nach (R8f) und enden unter Out | R1c, R2, R8f |
| die Kamera eine Bogenumkehr ankündigt | genügt ein flacherer Einbruch für einen neuen Strich; ohne Kamera exakt 2.0-Verhalten | B1–B7 |
| ein Sound-Preset geladen wird | bleiben Geigen-Preset-Werte und Verkabelung; Freezes und Auto-Scale-Lock werden nicht gespeichert | `keepOnPresetLoad`, `SettingsText` |
| die Leersaiten-Dämpfung aus ist | läuft nichts davon, Verhalten exakt wie 2.2 | `BleedGuard` |
