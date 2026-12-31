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
mit großen Schaltflächen für die Bühne. Seit 2.4 liegt unter der großen Note die
**Intonationsanzeige** (Zielton, Nadel, Cent; Kapitel 8.5); ein Klick darauf wählt den Bezug oder
blendet sie aus.

```{=html}
<figure>
<svg viewBox="0 0 680 250" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="9">
  <rect x="5" y="5" width="670" height="240" rx="6" fill="#1b1c1f"/>
  <rect x="14" y="14" width="652" height="92" rx="4" fill="#131417"/>
  <text x="60" y="66" fill="#e9edf2" font-size="26" font-weight="700" text-anchor="middle">A4</text>
  <rect x="22" y="72" width="76" height="28" rx="3" fill="#1f2024" stroke="#3a3d43"/>
  <line x1="28" y1="80" x2="92" y2="80" stroke="#5d626b"/>
  <rect x="56.8" y="76" width="6.4" height="8" fill="#22b07c" opacity="0.35"/>
  <line x1="61.9" y1="75" x2="61.9" y2="85" stroke="#22b07c" stroke-width="2"/>
  <text x="60" y="95" fill="#c8cdd4" font-size="7" text-anchor="middle">● sauber +3 ct</text>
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
    <text x="240" y="140">Bewegung</text><text x="240" y="154">Pitch-Bend-Bereich</text><text x="240" y="168">Vibrato-Glättung</text><text x="240" y="182">Krächz-Filter</text><text x="240" y="196">Hall / Crazy-Grains</text>
    <text x="350" y="140">Harmonie-Quelle</text><text x="350" y="154">Tonart / Skala</text><text x="350" y="168">Nur Töne der Tonart</text><text x="350" y="182">Nur Pentatonik-Töne</text><text x="350" y="196">Ton halten</text>
    <text x="460" y="140">Harmonie / Grundton</text><text x="460" y="154">Voicing</text><text x="460" y="168">Harmonie-Modus</text><text x="460" y="182">Glissando-Sperre / Double</text><text x="460" y="196">Harmonie-Offset</text>
    <text x="570" y="140">MIDI-Kanal</text><text x="570" y="154">Double: 2. Ton</text><text x="570" y="168">Dynamik</text><text x="570" y="182">Dynamik-Ziel</text><text x="570" y="196">Dynamik-Glättung</text>
  </g>
  <rect x="14" y="214" width="652" height="22" rx="3" fill="#131417"/>
  <text x="22" y="229" fill="#c8cdd4" font-size="8">Presets · Profile · Harmonizer … · Kamera … · Einmessen … · Alle Noten aus · Statuszeile: Gerät, Puffer, Last, Latenz · Diagnose speichern …</text>
</svg>
<figcaption><b>Abbildung 6.1</b> – Schema des Hauptfensters (Farben aus <code>app/Brand.h</code>): Live-Anzeige oben mit der Intonationsanzeige unter der großen Note (2.4), sechs Spalten, Leiste unten.</figcaption>
</figure>
```

### Spalte „Eingang“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Geigen-Preset | `ProfileStore`, `ProfileValues` | wählt das Profil; lädt die 19 Profilwerte und (2.4) die Saitendaten des Einmessens. Ein Sound-Preset ändert sie nicht. |
| Pegel | `Meter::levelDb`, Eingangsspitze | Anzeige mit In-/Out-Marken |
| Verstärkung | `inputGainDb` | nur Analyse; nicht der Harmonizer (`harmonyTrimDb`) |
| In-Schwelle | `gateDb` (−45 dBFS) | über ihr darf eine Note beginnen; Leerlauf-Abschaltung 18 dB darunter |
| Out-Schwelle | `gateOffDb` (−51 dBFS) | unter ihr endet eine Note; nie über In. Mit „Ton halten“ die Grenze des Haltens. |

### Spalte „Erkennung“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Ansprache | `response` (Schnell/Normal/Sicher/Ganz sicher) | Fenster des Detectors und alle Bestätigungen (5.3); „Ganz sicher“ auch `CertainGate` im Harmonizer |
| Saiten / Tiefster Ton | `lowestNote` (34) | Suchbereich, Hochpass, leere Saiten (Leersaiten-Prüfung, BleedGuard, Einmessen); 4–7 Saiten |
| Kammerton | `a4Hz` (440, UI 430–450) | alle Umrechnungen Hz ↔ Note |
| Tracking-Filter | `octaveAttackGuard/Ms`, `octaveSustainGuard/Ms`, `jumpGuard` + 3 Werte, `bridgeMs`, `bleedSuppression`; 2.4 `bleedStrength`, `bleedWindowMs`, `bleedRetrigger` | fünf Schutzfunktionen in einem Feld (Kapitel 5.3, 5.7); im Geigen-Preset, seit 2.4 samt den drei Optionen der Leersaiten-Dämpfung (Kapitel 8.2) |
| Artikulation | `articulation` (Aus/Sanft/Stark) | Anschlagstärke aus der Steigung des Einsatzes |

### Spalte „Tonhöhe“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Bewegung | `bendMode` | Stufenlos / Geglättet / Halbtöne (5.3). Mit MPE und Harmonie: Harmonie-Kanal nie gebogen (R4e). |
| Pitch-Bend-Bereich | `bendRangeSemis` (±2) | muss zum Instrument passen; mit MPE fest 48 |
| Vibrato-Glättung | `vibratoSmoothing` (0,5) | nur „Geglättet“: Fensterlänge bis 360 ms |
| Krächz-Filter | `artifactGate`, `artifactStrength`, `artifactThreshold`, `artifactRumble` | Öffnet die Dämpfung vor der Stimmenbildung mit Aktivitätsanzeige und optionaler Rumpelsperre. |
| Hall / Crazy-Grains | `hallEnabled`, `crazyGrains` | Gemeinsame Zielwahl für Solo und Harmonien je Ausgabeweg. Audio rendert die Effekte, MIDI sendet CC 91 und Partikelnoten. |

### Spalte „Tonart“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Harmonie-Quelle | `harmonySource` | Feste Tonart / Externe Chords (Eingang unter „…“) / 2.4 Auto-Scale (Einstellungen unter „…“). Bei Auto-Scale steht daneben die gefundene Tonart („D-Dur · 82 %“); Klick = Lock Scale (Kapitel 8.4) |
| Tonart, Skala | `keyRoot`, `scaleMode` | Filter (R1) und diatonische Harmonie; bei externen Chords und Auto-Scale die Start-Tonart |
| Nur Töne der Tonart | `keyFilter` (+ `pentatonic`) | R1; bei Auto-Scale in der gefundenen Tonart |
| Nur Pentatonik-Töne | `pentaFilter` | R1; bei externen Chords die Pentatonik des Akkords, bei Auto-Scale die der gefundenen Tonart |
| Ton halten | `pentaSustain` | R1c; nur mit einem der Filter |

### Spalte „Harmonie“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| Harmonie | `triad`, `triadChannel` (2) | R4; mit `audioHarmony` auch als Klang |
| Grundton in Harmonien | `rootInHarmony` | R4h; im Harmonizer `Frame::root` |
| Voicing | `voicing`, `voicingVoices`, `freeVoicing`, `voicingEdited` | Matrix unter dem Voicing-Menü („…“), „FV“ |
| Smart Voicing | `smartVoicing`, `SmartVoicingPanel` | R11, für MIDI und Audio mit fester Tonart oder Auto-Scale |
| Harmonie halten · Hold / Step | `freezeStepMode` | R7, speichert Modus und Mute-Toleranz im Sound-Preset |
| Harmonie-Modus | `harmonyMode` bzw. `chordMode` | diatonisch/chromatisch; bei externen Chords Pentatonik/Diatonisch/Hybrid A/B |
| Glissando-Sperre | `glissLock` | R4g, MIDI und Audio |
| Double | `doubleString` | Beta; schränkt andere Funktionen ein (`DoubleString::restrict`) |
| Harmonie-Offset | `harmonyOffset` (−0,5…0) | Begleitstimmen in MIDI und Audio leiser, gespielter Ton unverändert (R4i) |

### Spalte „MIDI“

| Element | Feld / Ort | Wirkung und Zusammenspiel |
|---|---|---|
| MIDI-Kanal | `midiChannel`, `mpe`, `mpeLower`, `mpeTimbre` | Kanal 1–16, MPE alt (R6), MPE Lower Zone mit oder ohne CC 74 (R12) |
| Double: 2. Ton | `doubleChannel` | 0 = Hauptkanal, sonst eigener Kanal (R10) |
| Dynamik | `dynamics` | Anschlag und Verlauf / Nur Anschlag / Feste Stärke (`fixedVelocity`) |
| Dynamik-Ziel | `dynamicsTarget` | CC11 / CC1 / CC2 / CC1+CC11 |
| Dynamik-Glättung / Anschlagstärke | `dynamicsSmoothingMs` bzw. `fixedVelocity` | derselbe Platz, je nach Dynamik-Modus |

## Nebenfenster

| Fenster | Datei | Inhalt |
|----|-----|----------|
| Harmonizer → Klang | `app/AudioPanel.*`, `app/CurveEditor.*` | Audio-Harmonizer an/aus, Pegel, Trim, Kurven (Formant, High-Cut, Pegel), Drop Voicing, Ensemble, Stereo, Vibrato-Kopplung, Tonhöhen-Glättung, Nur Harmoniestimmen, Ausgabegerät und Kanalpaar; 2.4 unten der Piezo-EQ: „Piezo Harshness Tame“ (0–100 %, 65 %), „Low-String Presence“ (0 bis +6 dB, +2 dB) und „Saite / Lage (geschätzt)“ (Kapitel 8.3); passt das Fenster nicht auf den Bildschirm, wird es verkleinert (`audioPanelFit`) |
| Harmonizer → Krächz-Filter | `app/AudioPanel.*`, `core/ArtifactGate.h` | Schalter, Rumpelsperre, Stärke, Schwelle und aktuelle Dämpfung |
| Harmonizer → Hall / Crazy-Grains | `app/AudioPanel.*`, `core/HarmonyEffects.*`, `core/HallPresets.h` | Gemeinsamer Hall, fünf Partikel-Modi, vier Klangvorlagen. Die Einstellungen gehören zum Sound-Preset. |
| Voicing-Matrix („…“ am Voicing-Menü) | `app/VoicingPanel.*` | Stimmen der Harmonieart von −24 bis +24 Halbtönen, bis zu 10 Stimmen; verändert: „FV“ |
| Smart Voicing („…“ am Voicing-Menü) | `app/VoicingPanel.*` | Dreiklang oder Powerchord, Freigaben, Klangfarbe, Melodierolle, Stimmführung, Drop-2, Bass, Register und RMS-Schwelle |
| Tracking-Filter („…“) | `app/TrackingPanel.*` | Anstreich-Schutz, Oktavsprung-Sperre, Sprungschutz, Überbrückung, Leersaiten-Dämpfung mit Stärke, Abklingfenster und Re-Trigger, Mute-Toleranz für Step |
| Externe Chords („…“) | `app/ChordPanel.*` | MIDI-Eingang, Trenn-Note, ganzes Keyboard, Latch, Hybrid-B-Zeit, Akkord zurücksetzen |
| Auto-Scale („…“, 2.4) | `app/AutoScalePanel.*` | Confidence-Schwelle, Analysefenster, Lock Scale, „Erkannt: …“ |
| Intonationsanzeige (Klick, 2.4) | `app/IntonationView.*` | Bezug Temperiert / Rein (Tonart), ein- und ausblenden |
| Kamera … | `app/CameraPanel.*` | Kamera wählen, Vorschau, Pad (Achsen, Controller, Totzone, Kurven), Marker-Pipette, Gesten, Bogenhand, Kamera-Presets |
| Einmessen … | `app/CalibrationWizard.*` | Normal- oder Profimodus, Schritte mit Beispielen, Bericht, Übernehmen |
| Einstellungen … | `app/SettingsPanel.*`, `app/MappingPanel.*`, `app/DiagnosisPage.h`, `app/AboutPanel.*` | Audio-Gerät und Puffer, MIDI-Ports, Fernsteuerung und Rückmeldung, Zuordnungen, Diagnose, Versionen |
| Performance-Ansicht | `app/PerformanceView.*` | große Schaltflächen und Anzeigen (Freeze, Presets, Last, Akkord; 2.4 Intonationsanzeige und Auto-Scale-Tonart) |

## MIDI-steuerbare Parameter

Die folgende Liste ist `app/Params.cpp` entnommen, in der Reihenfolge der Zuordnungs-Übersicht
(113 Einträge in 2.7, verwandte Paare stehen in einer Zeile). Art: S = Schalter,
A = Auswahl, R = Regler, T = Aktion (Taster). Neu in 2.4 sind die mit † markierten.

| Kennung | Name | Art | Feld |
|----------|------------|--|----------|
| `enabled` | Tonhöhenerkennung | S | `enabled` |
| `keyFilter` | Nur Töne der Tonart | S | `keyFilter` |
| `pentaFilter` | Nur Pentatonik-Töne | S | `pentaFilter` |
| `keyRoot` | Grundton | A | `keyRoot` |
| `scaleMode` | Skala | A | `scaleMode` |
| `harmonySource` | Externe Chords | S | `harmonySource`: an = Externe Chords; aus = feste Tonart, aber nur aus Externe Chords (Auto-Scale bleibt) |
| `harmonySourceChoice` † | Harmonie-Quelle (Fest / Extern / Auto-Scale) | A | `harmonySource` (alle drei Werte) |
| `autoScaleLock` † | Lock Scale (Auto-Scale) | S | `autoScaleLock` |
| `pentaSustain` | Ton halten | S | `pentaSustain` |
| `triad` | Harmonie | S | `triad` |
| `voicing` | Voicing | A | `voicing` (setzt `voicingVoices` zurück) |
| `smartVoicing` | Smart Voicing | S | `smartVoicing` |
| `smartChord` | Smart Voicing – Einzelfreigabe (2.6) | A | bisherige CC-Bereiche für Dreiklang oder eine der fünf Erweiterungen |
| `smartPower` | Smart Voicing – Powerchord | S | `smartChord` (Dreiklang oder Powerchord) |
| `smartMelodyTop` | Smart Voicing – Oberstimme (2.6) | S | `smartRole` (Grundton oder Oberstimme) |
| `smartRole` | Smart Voicing – Melodierolle | A | `smartRole` (Grundton, Oberstimme, Automatisch, Terz, Quinte). Der bisherige Preset-Schlüssel `smartMelodyTop` behält 0 und 1 für Grundton und Oberstimme. |
| `smartSus2` | Smart Voicing – sus2 | S | `smartSus2` |
| `smartSus4` | Smart Voicing – sus4 | S | `smartSus4` |
| `smartSeventh` | Smart Voicing – 7 | S | `smartSeventh` |
| `smartNinth` | Smart Voicing – 7/9 | S | `smartNinth` |
| `smartAdd9` | Smart Voicing – add9 | S | `smartAdd9` |
| `smartColour` | Smart Voicing – Klangfarbe | A | `smartColour` (0 bis 100 %) |
| `smartBass` | Smart Voicing – Grundton im Bass | S | `smartBass` |
| `smartLow` | Smart Voicing – Tiefster Ton | A | `smartLow` (MIDI 0 bis 127) |
| `smartHigh` | Smart Voicing – Höchster Ton | A | `smartHigh` (MIDI 0 bis 127) |
| `smartLeading` | Smart Voicing – Stimmführung | S | `smartLeading` |
| `smartDrop2` | Smart Voicing – Drop-2 | S | `smartDrop2` |
| `smartDynamics` | Smart Voicing – Dynamik | S | `smartDynamics` |
| `smartThresholdDb` | Smart Voicing – RMS-Schwelle | R | `smartThresholdDb` (−60 bis 0 dBFS) |
| `harmonyMode` | Harmonie-Modus | A | `harmonyMode` |
| `chordMode` | Harmonie-Modus (Externe Chords) | A | `chordMode` |
| `triadChannel` | Harmonie-Kanal | A | `triadChannel` |
| `harmonyOffset` | Harmonie-Offset | R | `harmonyOffset` |
| `rootInHarmony` | Grundton in Harmonien | S | `rootInHarmony` |
| `glissLock` | Glissando-Sperre | S | `glissLock` |
| `doubleString` | Double-String-Erkennung (Beta) | S | `doubleString` |
| `doubleChannel` | Double-String: Kanal 2. Ton (0 = Hauptkanal) | A | `doubleChannel` |
| `midiMain` | MIDI-Hauptstimme | S | `midiMain` |
| `midiHarmony` | MIDI-Harmonien | S | `midiHarmony` |
| `audioHarmony` | Audio-Harmonizer | S | `audioHarmony` |
| `harmonyGain` | Harmonie-Pegel (Audio) | R | `harmonyGainDb` |
| `harmonyTrim` | Harmonizer-Eingang (Trim) | R | `harmonyTrimDb` |
| `dropVoicing` | Drop-Voicing (Audio) | S | `dropVoicing` |
| `ensemble` | Ensemble-Entkopplung | R | `ensemble` |
| `harmonyPitchSmoothing` | Tonhöhen-Glättung (Audio) | R | `harmonyPitchSmoothing` |
| `piezoTame` † | Piezo Harshness Tame (Audio) | R | `piezoTame` (0…1) |
| `lowPresenceDb` † | Low-String Presence (Audio) | R | `lowPresenceDb` (0…6 dB) |
| `dryKill` | Nur Harmoniestimmen (Wet) | S | `dryKill` |
| `freezeSolo` | Freeze Solo | S | `freezeSolo` |
| `freezeHarmony` | Freeze Harmonie | S | `freezeHarmony`. Auf CC 25 löst 127 einmal aus, 0 gibt den Taster frei. Andere CCs schalten in Hold direkt an und aus. |
| `presetNext`, `presetPrevious` | Nächstes/Vorheriges Preset | T | `PresetStore` |
| `continuous` | Stufenlos | S | `bendMode`: an = Stufenlos, aus = Halbtöne |
| `bendMode` | Bewegung | A | `bendMode` |
| `vibratoSmoothing` | Vibrato-Glättung | R | `vibratoSmoothing` |
| `bendRange` | Pitch-Bend-Bereich | A | `bendRangeSemis` (Stufen aus `SettingsStore`) |
| `response` | Ansprache | A | `response`: Schnell, Normal, Sicher |
| `octaveAttackGuard` | Anstreich-Schutz | S | `octaveAttackGuard` |
| `octaveSustainGuard` | Oktavsprung-Sperre | S | `octaveSustainGuard` |
| `articulation` | Artikulation | A | `articulation` |
| `jumpGuard` | Sprungschutz | S | `jumpGuard` |
| `artifactGate`, `artifactRumble` | Krächz-Filter, Rumpelsperre | S | `artifactGate`, `artifactRumble` |
| `artifactStrength`, `artifactThreshold` | Stärke, Schwelle | R | `artifactStrength`, `artifactThreshold` |
| `bleedSuppression` | Leersaiten-Dämpfung | S | `bleedSuppression` |
| `bleedStrength` † | Leersaiten-Dämpfung: Stärke | R | `bleedStrength` (0…1) |
| `bleedWindowMs` † | Leersaiten-Dämpfung: Abklingfenster | R | `bleedWindowMs` (100…2500 ms) |
| `bleedRetrigger` † | Leersaiten-Dämpfung: Re-Trigger | A | `bleedRetrigger` (Niedrig/Mittel/Hoch) |
| `bridge` | Überbrückung | R | `bridgeMs` |
| `gate`, `gateOff` | In-/Out-Schwelle | R | `gateDb`, `gateOffDb` |
| `gain` | Verstärkung | R | `inputGainDb` |
| `dynamics`, `dynamicsTarget` | Dynamik, Dynamik-Ziel | A | `dynamics`, `dynamicsTarget` |
| `dynamicsSmoothing` | Dynamik-Glättung | R | `dynamicsSmoothingMs` |
| `fixedVelocity` | Feste Anschlagstärke | R | `fixedVelocity` (1…127) |
| `midiChannel` | MIDI-Kanal | A | `midiChannel` |
| `mpe` | MPE-Modus | S | `mpe` |
| `lowestNote` | Tiefster Ton | A | `lowestNote` |
| `tuning` | Kammerton | R | `a4Hz` |
| `panic` | Alle Noten aus | T | `AudioHost::requestAllNotesOff` |
| `chordLatch` | Akkord halten (Auto-Latch) | S | `AppSettings::chordLatch` |
| `chordReset` | Akkord zurücksetzen | T | `Engine::chordReset` |
| `padZero`, `padCentre` | Kamera: Nullpunkt / Totzone mittig | T | `CameraLogic` |
| `profileNext`, `profilePrevious` | Nächstes/Vorheriges Geigen-Preset | T | `ProfileStore` |
| `gestureNod`, `gestureShake` | Kamera: Kopfnicken/-schütteln an/aus | T | `CameraSettings` |
| `performanceView` | Performance-Ansicht an/aus | T | `MainComponent` |
| `freezeStep` | Freeze Harmonie: Step-Modus an/aus | T | `freezeStepMode` |
| `midiOutputs` | MIDI an/aus | T | `midiMain`, `midiHarmony` (merkt sich den vorigen Zustand) |
| `freezeHarmonyButton` | Harmonie halten (Taster) | S | `freezeHarmony` über `ChordFreeze` |
| `responseCertain` | Ansprache: Ganz sicher an/aus | S | `response`: an = Ganz sicher, aus = zurück zu Sicher |
| `intonationShow` † | Intonationsanzeige | S | `AppSettings::intonationShow` |
| `intonationReference` † | Intonation: Bezug (Temperiert / Rein) | A | `AppSettings::intonationReference` |
| `freezeGraceMs` | Step · Mute-Toleranz | R | `freezeGraceMs` (0–300 ms) |
| `fxAudioSolo`, `fxAudioHarmony` | Effekte für Audio | S | Solo, Harmonien |
| `fxMidiSolo`, `fxMidiHarmony` | Effekte für MIDI | S | Solo, Harmonien |
| `grainDucking` | Crazy-Grains · Ducking | R | `grainDucking` (0–1) |
| `hallEnabled` | Diffuser Hall | S | `hallEnabled` |
| `hallMix`, `hallDecaySec` | Hall-Mix, Dauer | R | `hallMix`, `hallDecaySec` |
| `crazyGrains` | Crazy-Grains | S | `crazyGrains` |
| `grainMode` | Modus | A | `grainMode` |
| `grainTimeMs`, `grainRepeat` | Time, Repeat | R | `grainTimeMs`, `grainRepeat` |
| `grainMix`, `grainSpace` | Mix, Space | R | `grainMix`, `grainSpace` |
| `grainActivity` | Bling-Bling | R | `grainActivity` |

Zwei Kennungen behalten bewusst ihre alte Bedeutung, damit Zuweisungen aus früheren Versionen
gleich wirken: `response` teilt einen Controller weiter in drei Stufen („Ganz sicher“ hat seit 2.3
eine eigene Kennung), und `harmonySource` bleibt der Fußschalter „Externe Chords“ von 2.1 – ein
Controller auf 127 darf mit einer alten Zuweisung nicht Auto-Scale wählen.

## Wie die Funktionen ineinandergreifen

Die meisten Fragen von Nutzern und Entwicklern betreffen nicht eine Funktion, sondern ihr
Zusammenspiel. Die wichtigsten Wechselwirkungen:

| Wenn … | dann … | Ort |
|--------|----------------|-------|
| der Hauptschalter aus ist | endet alles einmal (CC123), danach nur Pegelmessung; Akkord-Keyboard läuft weiter | `Engine::analyseHop`, `silenceOutput` |
| MIDI-Hauptstimme aus ist | läuft alles weiter (auch Harmonie, Harmonizer, Freeze); nur die Ausgabe wird abgeschnitten, beim Einschalten werden Controller nachgesendet | `Engine::filterMidiOutputs` |
| MPE an ist | ±48 Halbtöne auf Kanal 2–16, kein zweiter Double-String-Ton. MPE alt hält den Harmonie-Kanal frei. Die Lower Zone verteilt auch die Harmoniestimmen einzeln. | `Engine::effective`, `MpeOutput`, R6, R10, R12 |
| Double-String an ist | Sprung-Wächter aus, Harmonie nur Oktaven, Harmonizer → OctaveShifter (20 ms Überblendung); Auto-Scale pausiert, gefundene Tonart und Lock bleiben | `DoubleString::restrict`, R4h, `kModeFadeMs`, `autoScaleHop` |
| „Ganz sicher“ gewählt ist | Detector-Fenster wie „Sicher“, C1–C3 im Tracker, `CertainGate` stummt den Harmonizer bei Zweifel | 5.3, 5.6 |
| externe Chords aktiv sind | Filter-Maske = Akkord-Skala, Stimmen nach Chord-Modus, neue Akkorde stimmen um (MIDI und Audio gleiten) | R9, `Frame::revoice` |
| Glissando-Sperre an ist | MIDI-Harmonie und Audio-Stimmen bleiben bei Rutschern auf dem letzten Anschlag | R4g, `GlissDetector`, `Engine::updateHarmonizerFrame` |
| Hold in einer Pause ausgelöst wird | die nächste Harmonie wird eingefroren, im Audio erst nach 0,25 s Ton | R7a, `kFreezeLeadInSec` |
| Step in einer Pause ausgelöst wird | Step wartet bis zu 300 ms auf den neuen Akkord. Bleibt es still, endet die Harmonie | R7g, `freezeHarmonyStep` |
| Ton halten an ist | gehaltene Noten werden nicht gebogen und enden unter Out | R1c, R2 |
| die Kamera eine Bogenumkehr ankündigt | genügt ein flacherer Einbruch für einen neuen Strich; ohne Kamera exakt 2.0-Verhalten | B1–B7 |
| ein Sound-Preset geladen wird | bleiben Geigen-Preset-Werte (seit 2.4 auch die Optionen der Leersaiten-Dämpfung und die Saitendaten) und Verkabelung; Freezes und Auto-Scale-Lock werden nicht gespeichert; die Freezes bleiben, wie sie sind, der Lock nur, wenn beide Presets Auto-Scale mit derselben Start-Tonart nutzen, sonst wird er gelöst; der Piezo-EQ kommt aus dem Preset | `keepOnPresetLoad`, `SettingsText`, `PresetStore::load` |
| die Leersaiten-Dämpfung aus ist | läuft nichts davon, Verhalten exakt wie 2.2 | `BleedGuard` |
| der Audio-Harmonizer läuft | schätzt VioLogic Saite und Lage und führt den Piezo-EQ nach; Geige und Stimmen bekommen ihn, die Erkennung nie; ohne Harmonizer rechnet beides nicht | `Engine::renderVoices`, `StringToneEstimator` |
| Auto-Scale die Harmonie-Quelle ist | rechnet die Ausgabestufe mit der gefundenen Tonart: Harmonie, Tonart- und Pentatonik-Filter, damit auch die Audio-Stimmen; der Finder hört vor dem Filter; externe Chords wirken nicht; Live-Akkordnamen in der gefundenen Tonart; mit Double-String pausiert; eine andere Harmonie-Quelle löst Lock Scale, erneut gewählt startet er von der festen Tonart | `Engine::keyed`, `autoScaleHop`, `fillAutoMeter`, R5e |
| die Intonationsanzeige „Rein (Tonart)“ zeigt | zählen die Stufen der aktiven Tonart: feste Tonart, Akkord-Skala der externen Chords oder die Tonart von Auto-Scale | `Engine::intonationKey` |
