# Funktionen und ihr Zusammenspiel {#funktionen}

::: kapitelvorspann
Die [Bedienanleitung für VioLogic 3.1](#praxis31) erklärt das Spielen mit der
Einschaltmatrix und den Effektplätzen. Hier findest du die Bedienelemente nach
Register geordnet, ihre Einstellungen im Code und die Kennungen für die
[MIDI-Fernsteuerung](#midi-parameter). Die Zuordnungsübersicht und die
Statusrückmeldung verwenden dieselbe Parameterliste aus `app/Params.cpp`.
:::

## Das Hauptfenster

Oben links stehen die gespielte Note, die Intonation und die **Einschaltmatrix**.
Die Grafik rechts zeigt den Verlauf von Tonhöhe und Pegel. Beides bleibt sichtbar,
wenn du unten links eines der sechs Register wählst. Die zugehörigen Einstellungen
erscheinen rechts daneben. Den Sprachschalter findest du in der Kopfzeile.

```{=html}
<figure>
<svg viewBox="0 0 680 342" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="9" fill="#e9edf2">
  <rect x="4" y="4" width="672" height="334" rx="6" fill="#1b1c1f"/>
  <text x="16" y="21" font-size="11" font-weight="700">VioLogic</text>
  <text x="95" y="21" fill="#c8cdd4">Sound-Preset</text>
  <text x="218" y="21">Speichern</text><text x="346" y="21">Einmessen …</text><text x="466" y="21">Kamera …</text>
  <text x="535" y="21">Klassisch Pur</text><text x="642" y="21">DE</text>
  <rect x="12" y="30" width="656" height="142" fill="#131417"/>
  <text x="22" y="53" font-size="22" font-weight="700">A4</text>
  <text x="76" y="51" fill="#c8cdd4">440 Hz · 0 ct</text>
  <line x1="20" x2="151" y1="61" y2="61" stroke="#47494e"/>
  <line x1="86" x2="86" y1="56" y2="66" stroke="#22b07c" stroke-width="2"/>
  <rect x="19" y="72" width="79" height="14" rx="3" fill="#17694c"/>
  <rect x="101" y="72" width="52" height="14" rx="3" fill="#17694c"/>
  <text x="28" y="82">Erkennung an</text><text x="109" y="82">MIDI an</text>
  <rect x="19" y="90" width="134" height="76" rx="3" fill="#1f2125"/>
  <rect x="19" y="105" width="134" height="20" fill="#1d2836"/>
  <rect x="19" y="125" width="134" height="20" fill="#332319"/>
  <rect x="19" y="105" width="2" height="20" fill="#579ceb"/>
  <rect x="19" y="125" width="2" height="20" fill="#f07a24"/>
  <g font-size="8">
    <text x="68" y="101">Solo</text><text x="110" y="101">Akkorde</text>
    <text x="24" y="118">Audio</text><text x="24" y="138">MIDI</text><text x="24" y="158">Freeze</text>
    <rect x="58" y="108" width="37" height="14" rx="3" fill="#17694c"/>
    <rect x="109" y="108" width="37" height="14" rx="3" fill="#17694c"/>
    <rect x="58" y="128" width="37" height="14" rx="3" fill="#7d1a2f"/>
    <rect x="109" y="128" width="37" height="14" rx="3" fill="#17694c"/>
    <text x="71" y="118">An</text><text x="122" y="118">An</text>
    <text x="69" y="138">Aus</text><text x="122" y="138">An</text>
    <rect x="53" y="148" width="23" height="14" rx="2" fill="#17694c"/>
    <rect x="128" y="148" width="23" height="14" rx="2" fill="#17694c"/>
    <text x="56" y="158">Hold</text><text x="80" y="158">Step</text>
    <text x="106" y="158">Hold</text><text x="131" y="158">Step</text>
  </g>
  <g stroke="#2c2e33">
    <path d="M170,64 H658 M170,87 H658 M170,110 H658 M170,133 H658 M170,155 H658"/>
    <path d="M251,39 V165 M332,39 V165 M413,39 V165 M494,39 V165 M575,39 V165"/>
  </g>
  <text x="174" y="46" fill="#c8cdd4">Tonhöhe</text>
  <path d="M174,67 H282 M294,57 H398 M411,78 H526 M545,67 H657" fill="none" stroke="#22b07c" stroke-width="3"/>
  <path d="M174,84 H282 M294,74 H398 M411,95 H526 M545,84 H657" fill="none" stroke="#f07a24" stroke-width="3"/>
  <path d="M174,108 Q215,106 278,108 L294,98 Q368,96 398,99 L410,117 H526 Q540,105 545,108 H657" fill="none" stroke="#e9edf2" stroke-width="1.6"/>
  <text x="174" y="145" fill="#c8cdd4">Pegel</text>
  <path d="M174,157 L201,151 L260,153 L290,160 L340,146 L401,148 L446,153 L511,151 L532,160 L563,149 L657,154" fill="none" stroke="#f07a24" stroke-width="1.6"/>
  <rect x="16" y="269" width="120" height="21" rx="2" fill="#313237"/>
  <rect x="16" y="269" width="2" height="21" fill="#d2224a"/>
  <g fill="#c8cdd4" font-size="10">
    <text x="25" y="194">01   Eingang</text><text x="25" y="216">02   Erkennung</text>
    <text x="25" y="238">03   Filter</text><text x="25" y="260">04   Tonart</text>
    <text x="25" y="283" fill="#e9edf2" font-weight="700">05   Akkorde</text><text x="25" y="305">06   Effekte</text>
  </g>
  <path d="M144,172 V314 M12,314 H668" stroke="#47494e"/>
  <g font-weight="600">
    <text x="157" y="193">MIDI + Audio · Akkorde</text><text x="290" y="193">Audio · Akkordkanal</text>
    <text x="290" y="257">MIDI · Akkordkanal</text><text x="445" y="193">Audio · Pegel / Panorama</text>
  </g>
  <g fill="#c8cdd4">
    <text x="157" y="215">Voicing</text><text x="157" y="248">Akkordmodus</text><text x="157" y="282">Glissando-Sperre</text>
    <rect x="286" y="201" width="140" height="19" rx="3" fill="#28292d"/>
    <rect x="359" y="201" width="67" height="19" rx="3" fill="#17694c"/>
    <text x="290" y="214">Solo + Akkorde</text><text x="364" y="214">Nur Akkorde</text>
    <text x="290" y="234" fill="#989ea7">Audio · Akkord-Offset</text>
    <rect x="286" y="265" width="140" height="19" rx="3" fill="#28292d"/>
    <rect x="286" y="265" width="73" height="19" rx="3" fill="#17694c"/>
    <text x="290" y="278">Solo + Akkorde</text><text x="364" y="278">Nur Akkorde</text>
    <text x="290" y="299">MIDI · Akkord-Offset</text>
  </g>
  <g fill="#c8cdd4" font-size="8.5">
    <text x="446" y="214">1</text><text x="446" y="234">2</text><text x="446" y="254">3</text><text x="446" y="274">4</text><text x="446" y="294">5</text>
    <text x="557" y="214">6</text><text x="557" y="234">7</text><text x="557" y="254">8</text><text x="557" y="274">9</text><text x="554" y="294">10</text>
    <path d="M458,211 h39 m6,0 h37 M458,231 h39 m6,0 h37 M458,251 h39 m6,0 h37 M458,271 h39 m6,0 h37 M458,291 h39 m6,0 h37 M569,211 h39 m6,0 h37 M569,231 h39 m6,0 h37 M569,251 h39 m6,0 h37 M569,271 h39 m6,0 h37 M569,291 h39 m6,0 h37" stroke="#989ea7" stroke-width="2" fill="none"/>
    <path d="M458,211 h28 M458,231 h23 M458,251 h26 M458,271 h22 M458,291 h28 M569,211 h22 M569,231 h30 M569,251 h28 M569,271 h25 M569,291 h28" stroke="#d2224a" stroke-width="2" fill="none"/>
    <path d="M516,207 v8 M528,227 v8 M522,247 v8 M522,267 v8 M522,287 v8 M631,207 v8 M631,227 v8 M631,247 v8 M631,267 v8 M631,287 v8" stroke="#e9edf2" stroke-width="2" fill="none"/>
  </g>
  <text x="16" y="329" fill="#c8cdd4">Gerät · Puffer · Last · Latenz</text>
  <text x="413" y="329" fill="#c8cdd4">Diagnose speichern …</text><text x="530" y="329">Einstellungen …</text><text x="614" y="329">Alle Noten aus</text>
</svg>
<figcaption><b>Abbildung 6.1</b> – Hauptfenster in 3.1, schematisch. In diesem Beispiel läuft die Geige auf Audio Solo. Auf MIDI ist sie Teil des Akkords.</figcaption>
</figure>
```

### Live-Anzeige und Matrix

| Bedienelement | Feld / Ort | Wirkung |
|---|---|---|
| Erkennung | `enabled` | Ausschalten beendet die gespielten und gehaltenen Noten. |
| Audio Solo und Akkorde | `audioSolo`, `audioHarmony` | Schaltet das Abhören der Geige und die vom Harmonizer erzeugten Stimmen. Für zwei getrennte Wege unter 05 Akkorde den Audio-Modus „Nur Akkorde“ wählen. |
| MIDI Solo und Akkorde | `midiMain`, `midiHarmony` | Schaltet die MIDI-Ausgabe beider Spuren einzeln. Der Schalter oberhalb der Matrix merkt sich die Kombination beim gemeinsamen Ausschalten. |
| Freeze · Hold / Step | `freezeSoloStepMode`, `freezeStepMode` | Ein Druck wählt den Modus. Ein Druck auf den bereits gewählten Modus löst ihn aus. Gehaltene Stimmen erkennst du im Diagramm. |
| Intonation | `IntonationView` | Ein Klick unter der großen Note wählt den Bezug oder blendet die Anzeige aus. |

### 01 Eingang

Wähle die Quelle und das Geigen-Preset. Spiele leise und kräftig und vergleiche
Spitzenpegel und Effektivwert (RMS). Setze die In-Schwelle oberhalb des
Ruhepegels. Lass genug Abstand zur Out-Schwelle, damit leise Noten ausklingen.

| Element | Feld / Ort | Wirkung |
|---|---|---|
| Geigen-Preset | `ProfileStore`, `ProfileValues` | Lädt das Profil einschließlich eingemessener Saitendaten. Ein Sound-Preset lässt diese Daten bestehen. |
| Verstärkung | `inputGainDb` | Regelt den Pegel für die Erkennung und den getrennten Soloweg. Den Eingang des Audio-Harmonizers regelt der Trim auf Platz 01. |
| In- und Out-Schwelle | `gateDb`, `gateOffDb` | Oberhalb von In darf eine Note beginnen. Unterhalb von Out endet sie. Out liegt höchstens auf dem Wert von In. |
| Direktes Abhören | `audioSolo` | Entspricht dem Schalter Audio Solo in der Matrix. |

### 02 Erkennung

| Element | Feld / Ort | Wirkung |
|---|---|---|
| Ansprache | `response` | Schnell, Normal, Sicher oder Ganz sicher. „Ganz sicher“ dämpft auch unsichere Akkordstimmen im Audio. |
| Artikulation | `articulation` | Aus, Sanft oder Stark. Beeinflusst die Anschlagstärke anhand des Tonbeginns. |
| Saiten und tiefster Ton | `lowestNote` | Bestimmt Suchbereich, Hochpass und Leersaiten für Instrumente mit vier bis sieben Saiten. |
| Kammerton | `a4Hz` | Bezug aller Tonhöhen, einstellbar von 430 bis 450 Hz. |
| Mute-Toleranz für Step | `freezeSoloGraceMs`, `freezeGraceMs` | Getrennte Wartezeit von 0 bis 300 ms für Solo und Akkorde. Bei 0 ms beendet ein Druck in einer Pause das Halten sofort. |
| MIDI · Tonhöhe | `bendMode`, `bendRangeSemis`, `vibratoSmoothing` | Stufenlos, Geglättet oder Halbtöne. Der Bend-Bereich muss zum Klangerzeuger passen. MPE verwendet ±48 Halbtöne. |
| MIDI · Dynamik | `dynamics`, `dynamicsTarget`, `dynamicsSmoothingMs`, `fixedVelocity` | Dynamik als Anschlag, Verlauf oder feste Stärke. Als Ziel stehen CC11, CC1, CC2 und CC1+CC11 bereit. |
| MIDI-Einstellungen | `midiChannel`, `triadChannel`, `mpe`, `mpeLower`, `mpeTimbre` | Öffnet die Kanalwahl unter Einstellungen. Hier liegen die MIDI-Kanäle für Solo und Akkorde sowie die MPE-Modi. |

### 03 Filter

Die Filter sind nach ihrem Einsatz im Signalweg angeordnet. Schalte zum
Vergleichen jeweils nur einen Filter um.

| Bereich | Felder | Wirkung |
|---|---|---|
| Frequenzfilter der Erkennung | `preNotch`, `preNotchHz`, `preNotchQ`, `preHighPass`, `preLowPass` | Brummfilter mit Frequenz und Güte, danach Hoch- und Tiefpass. Diese Filter wirken nur auf die Analyse. |
| Audio-Störfilter | `artifactRumble`, `artifactGate`, `artifactStrength`, `artifactThreshold` | Rumpelsperre und Krächzfilter mit Stärke, Schwelle und aktueller Dämpfung in Prozent. Solo Dry bleibt unbeeinflusst. |
| Tonbeginn und Oktaven | `octaveAttackGuard`, `octaveSustainGuard` | Prüft unsichere Anstriche und Oktavsprünge mit getrennten Zeiten. |
| Sprungschutz | `jumpGuard`, `jumpIntervalSemis`, `jumpWindowMs`, `jumpLockMs`, `bridgeMs` | Intervall, Fenster, Sperrzeit und Überbrückung kurzer Erkennungslücken. |
| Leersaiten-Dämpfung | `bleedSuppression`, `bleedStrength`, `bleedWindowMs`, `bleedRetrigger` | Stärke, Abklingfenster und Re-Trigger für nachklingende Leersaiten. |

Die **theoretische Latenz** ist eine Schätzung für MIDI und Audio-Akkorde.
Ohne erkannten Ton rechnet VioLogic mit A4. Meldet der Treiber Latenzen, fließen
sie in die Anzeige ein. Die Kennzeichnung „DSP“ steht für die reine Rechenstrecke.

### 04 Tonart

| Element | Feld / Ort | Wirkung |
|---|---|---|
| Akkordquelle | `harmonySource` | Feste Tonart, externe Akkorde vom Keyboard oder Auto-Scale. Bei Auto-Scale lässt sich die erkannte Tonart festhalten. |
| Grundton und Skala | `keyRoot`, `scaleMode` | Bestimmen die diatonischen Begleitstimmen und Tonartfilter. Bei externen Akkorden und Auto-Scale bilden sie die Starttonart. |
| Nur Töne der Tonart | `keyFilter` | Lässt nur Töne der aktiven Skala durch. |
| Nur Pentatonik-Töne | `pentaFilter` | Begrenzt die Auswahl auf die Pentatonik der Skala oder des externen Akkords. |
| Ton halten | `pentaSustain` | Hält die letzte erlaubte Note über ausgefilterte Töne hinweg, solange der Pegel über Out bleibt. |

### 05 Akkorde

Wähle für **Audio** und **MIDI** jeweils **Solo + Akkorde** oder **Nur Akkorde**.
Die Einstellung bestimmt, ob der Akkordkanal auch die gespielte Note enthält.
Die Schalter zum Ein- und Ausschalten liegen oben in der Matrix.

| Element | Feld / Ort | Wirkung |
|---|---|---|
| Voicing | `voicing`, `voicingVoices`, `freeVoicing` | Öffne mit „…“ die Intervallauswahl oder die Einstellungen für Smart Voicing. |
| Akkordmodus | `harmonyMode`, `chordMode` | Diatonisch oder chromatisch. Für externe Akkorde stehen Pentatonik, Diatonisch und die beiden Hybridmodi bereit. |
| Glissando-Sperre | `glissLock` | Hält beim Rutschen den letzten angeschlagenen Akkord in Audio und MIDI. |
| Audio · Akkordkanal | `audioChordsWithSolo` | „Solo + Akkorde“ sperrt den separaten Audio-Soloweg zum Phasenschutz. |
| MIDI · Akkordkanal | `rootInHarmony` | Fügt die gespielte Note auf Wunsch den MIDI-Akkorden hinzu. Auf demselben Kanal wird sie nur einmal gesendet. |
| Akkord-Offset | `audioChordsOffset`, `harmonyOffset` | Senkt die zusätzlichen Stimmen je Signalweg um bis zu 50 % ab. Der Audio-Regler ist nur bei „Solo + Akkorde“ aktiv. |
| Einzelstimmen | `voiceMute`, `voiceGainDb`, `voicePan` | Bis zu zehn Begleitstimmen einzeln stummschalten, in der Lautstärke anpassen und im Stereobild platzieren. |

### 06 Effekte {#effekte31}

Wähle einen Platz in der Übersicht, um rechts die Parameter zu sehen. Der
Mischregler bleibt in jeder Zeile erreichbar. Über die Zielschalter bestimmst du,
auf welche der eingeschalteten Spuren der Effekt wirkt.

| Element | Feld / Ort | Wirkung |
|---|---|---|
| 01 Harmonizer | `app/AudioPanel.*` | Klang der Akkorde, Eingangstrim, Pegel, Ensemble, Stereo, Vibrato, Glättung, Drop-Voicing, Piezo-EQ und Anzeige von Saite und Lage. |
| Formanten, High-Cut und Pegel | `formantEnabled`, `hiCutEnabled`, `levelCurveEnabled` | Öffne über „…“ den jeweiligen Kurveneditor. Die Schalter umgehen einzelne Kurven und erhalten deren Punkte. |
| Plätze 02 bis 05 | `app/RackPanel.*`, `core/EffectRack.*` | Effekt auswählen, einstellen oder in der Reihenfolge verschieben. Der Harmonizer bleibt auf Platz 01. |
| Hall und Crazy-Grains | `app/FxPresets.*` | Die Detailansicht des gewählten Effekts enthält die passenden Regler und Klangvorlagen. |
| Effekt-Preset | `app/FxPresets.*` | Speichert die Effektkette unabhängig vom Sound-Preset in der Kopfzeile. |

## Nebenfenster

| Fenster | Datei | Inhalt |
|----|-----|----------|
| Voicing-Matrix („…“ am Voicing-Menü) | `app/VoicingPanel.*` | Stimmen der Harmonieart von −24 bis +24 Halbtönen, bis zu 10 Stimmen; verändert: „FV“ |
| Smart Voicing („…“ am Voicing-Menü) | `app/VoicingPanel.*` | Dreiklang oder Powerchord, Freigaben, Klangfarbe, Melodierolle, Stimmführung, Drop-2, Bass, Register und RMS-Schwelle |
| Externe Chords („…“) | `app/ChordPanel.*` | MIDI-Eingang, Trenn-Note, ganzes Keyboard, Latch, Hybrid-B-Zeit, Akkord zurücksetzen |
| Auto-Scale („…“, 2.4) | `app/AutoScalePanel.*` | Confidence-Schwelle, Analysefenster, Lock Scale, „Erkannt: …“ |
| Intonationsanzeige (Klick, 2.4) | `app/IntonationView.*` | Bezug Temperiert / Rein (Tonart), ein- und ausblenden |
| Kamera … | `app/CameraPanel.*` | Kamera wählen, Vorschau, Pad (Achsen, Controller, Totzone, Kurven), Marker-Pipette, Gesten, Bogenhand, Kamera-Presets |
| Einmessen … | `app/CalibrationWizard.*` | Normal- oder Profimodus, Schritte mit Beispielen, Bericht, Übernehmen |
| Einstellungen … | `app/SettingsPanel.*`, `app/MappingPanel.*`, `app/DiagnosisPage.h`, `app/AboutPanel.*` | Audio-Gerät und Puffer, MIDI-Ports, Fernsteuerung und Rückmeldung, Zuordnungen, Diagnose, Versionen |
| Performance-Ansicht | `app/PerformanceView.*` | große Schaltflächen und Anzeigen (Freeze, Presets, Last, Akkord; 2.4 Intonationsanzeige und Auto-Scale-Tonart) |

## MIDI-steuerbare Parameter {#midi-parameter}

Die Tabelle folgt den Kennungen aus `app/Params.cpp` und fasst verwandte
Bedienelemente zusammen. S steht für Schalter, A für Auswahl, R für Regler und T
für Aktion. Ein † kennzeichnet die Ergänzungen aus 2.4.

| Kennung | Name | Art | Feld |
|----------|------------|--|----------|
| `enabled` | Tonhöhenerkennung | S | `enabled` |
| `keyFilter` | Nur Töne der Tonart | S | `keyFilter` |
| `pentaFilter` | Nur Pentatonik-Töne | S | `pentaFilter` |
| `keyRoot` | Grundton | A | `keyRoot` |
| `scaleMode` | Skala | A | `scaleMode` |
| `harmonySource` | Externe Chords | S | `harmonySource`: an = Externe Chords; aus = feste Tonart, aber nur aus Externe Chords (Auto-Scale bleibt) |
| `harmonySourceChoice` † | Akkordquelle (Fest / Extern / Auto-Scale) | A | `harmonySource` (alle drei Werte) |
| `autoScaleLock` † | Lock Scale (Auto-Scale) | S | `autoScaleLock` |
| `pentaSustain` | Ton halten | S | `pentaSustain` |
| `triad` | Akkorde | S | `triad` für bestehende Zuweisungen |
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
| `harmonyMode` | Akkordmodus | A | `harmonyMode` |
| `chordMode` | Akkordmodus für externe Akkorde | A | `chordMode` |
| `triadChannel` | MIDI-Akkordkanal | A | `triadChannel` |
| `harmonyOffset` | MIDI · Akkord-Offset | R | `harmonyOffset` |
| `rootInHarmony` | MIDI · Solo + Akkorde | S | `rootInHarmony` |
| `audioChordsWithSolo` | Audio · Solo + Akkorde | S | `audioChordsWithSolo` |
| `audioChordsOffset` | Audio · Akkord-Offset | R | `audioChordsOffset` |
| `glissLock` | Glissando-Sperre | S | `glissLock` |
| `midiMain`, `midiHarmony` | MIDI Solo, MIDI Akkorde | S | Schalter der MIDI-Zeile |
| `audioSolo`, `audioHarmony` | Audio Solo, Audio Akkorde | S | Schalter der Audiozeile, einschließlich Phasenschutz |
| `harmonyGain` | Akkordpegel (Audio) | R | `harmonyGainDb` |
| `harmonyTrim` | Harmonizer-Eingang (Trim) | R | `harmonyTrimDb` |
| `dropVoicing` | Drop-Voicing (Audio) | S | `dropVoicing` |
| `ensemble` | Ensemble-Entkopplung | R | `ensemble` |
| `harmonyPitchSmoothing` | Tonhöhen-Glättung (Audio) | R | `harmonyPitchSmoothing` |
| `piezoTame` † | Piezo Harshness Tame (Audio) | R | `piezoTame` (0…1) |
| `lowPresenceDb` † | Low-String Presence (Audio) | R | `lowPresenceDb` (0…6 dB) |
| `dryKill` | Nur Harmoniestimmen (Wet) | S | `dryKill` |
| `freezeSolo` | Solo Freeze | S | `freezeSolo` |
| `freezeSoloStepMode` | Solo · Step-Modus | S | `freezeSoloStepMode` |
| `freezeSoloGraceMs` | Solo · Mute-Toleranz | R | `freezeSoloGraceMs` (0–300 ms) |
| `freezeHarmony` | Chord Freeze | S | `freezeHarmony` |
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
| `freezeStep` | Akkorde · Step-Modus an/aus | T | `freezeStepMode` |
| `midiOutputs` | MIDI an/aus | T | `midiMain`, `midiHarmony` (merkt sich den vorigen Zustand) |
| `freezeHarmonyButton` | Akkorde halten (Taster) | S | `freezeHarmony` über `ChordFreeze` |
| `responseCertain` | Ansprache: Ganz sicher an/aus | S | `response`: an = Ganz sicher, aus = zurück zu Sicher |
| `intonationShow` † | Intonationsanzeige | S | `AppSettings::intonationShow` |
| `intonationReference` † | Intonation: Bezug (Temperiert / Rein) | A | `AppSettings::intonationReference` |
| `freezeGraceMs` | Akkorde · Mute-Toleranz | R | `freezeGraceMs` (0–300 ms) |
| `fxAudioSolo`, `fxAudioHarmony` | Effekte für Audio | S | Solo, Akkorde |
| `fxMidiSolo`, `fxMidiHarmony` | Effekte für MIDI | S | Solo, Akkorde |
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

Die folgenden Beispiele zeigen, wie sich mehrere Einstellungen gemeinsam auswirken.

| Wenn … | dann … | Ort |
|--------|----------------|-------|
| der Hauptschalter aus ist | endet alles einmal (CC123), danach nur Pegelmessung; Akkord-Keyboard läuft weiter | `Engine::analyseHop`, `silenceOutput` |
| MIDI Solo aus ist | bleiben die anderen Spuren aktiv. Im MIDI-Modus „Solo + Akkorde“ sendet der Akkordkanal weiterhin die gespielte Note | `Engine::filterMidiOutputs` |
| Audio Solo gesperrt ist | führt der Audio-Akkordkanal die gespielte Note. Für getrenntes Abhören unter 05 Akkorde „Nur Akkorde“ wählen | `audioSoloBlocked`, `Engine::mixBuses` |
| MPE an ist | gilt ein Bend-Bereich von ±48 Halbtönen. MPE alt hält den Akkordkanal frei. Die Lower Zone verteilt auch die Akkordstimmen einzeln. | `Engine::effective`, `MpeOutput`, R6, R12 |
| „Ganz sicher“ gewählt ist | Detector-Fenster wie „Sicher“, C1–C3 im Tracker, `CertainGate` stummt den Harmonizer bei Zweifel | 5.3, 5.6 |
| externe Chords aktiv sind | Filter-Maske = Akkord-Skala, Stimmen nach Chord-Modus, neue Akkorde stimmen um (MIDI und Audio gleiten) | R9, `Frame::revoice` |
| Glissando-Sperre an ist | MIDI-Harmonie und Audio-Stimmen bleiben bei Rutschern auf dem letzten Anschlag | R4g, `GlissDetector`, `Engine::updateHarmonizerFrame` |
| Hold in einer Pause ausgelöst wird | wartet die gewählte Spur auf den nächsten Ton oder Akkord. | R7a, R7h |
| Step in einer Pause ausgelöst wird | wartet die gewählte Spur bis zum Ablauf ihrer Mute-Toleranz. Bleibt es still, gibt sie die gehaltenen Stimmen frei. | R7g, R7h |
| Ton halten an ist | gehaltene Noten werden nicht gebogen und enden unter Out | R1c, R2 |
| die Kamera eine Bogenumkehr ankündigt | genügt ein flacherer Einbruch für einen neuen Strich; ohne Kamera exakt 2.0-Verhalten | B1–B7 |
| ein Sound-Preset geladen wird | bleiben Geigen-Preset-Werte (seit 2.4 auch die Optionen der Leersaiten-Dämpfung und die Saitendaten) und Verkabelung; Freezes und Auto-Scale-Lock werden nicht gespeichert; die Freezes bleiben, wie sie sind, der Lock nur, wenn beide Presets Auto-Scale mit derselben Start-Tonart nutzen, sonst wird er gelöst; der Piezo-EQ kommt aus dem Preset | `keepOnPresetLoad`, `SettingsText`, `PresetStore::load` |
| die Leersaiten-Dämpfung aus ist | läuft nichts davon, Verhalten exakt wie 2.2 | `BleedGuard` |
| die Audioausgabe läuft | schätzt VioLogic Saite und Lage für den Piezo-EQ. Erkennung und Solo Dry umgehen den EQ. | `Engine::renderVoices`, `StringToneEstimator` |
| Auto-Scale die Akkordquelle ist | folgen die Akkorde und Tonartfilter der erkannten Tonart. Eine andere Akkordquelle löst Lock Scale. | `Engine::keyed`, `autoScaleHop`, `fillAutoMeter`, R5e |
| die Intonationsanzeige „Rein (Tonart)“ zeigt | zählen die Stufen der aktiven Tonart: feste Tonart, Akkord-Skala der externen Chords oder die Tonart von Auto-Scale | `Engine::intonationKey` |
