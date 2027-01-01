# Datenfluss {#datenfluss}

::: kapitelvorspann
Dieses Kapitel verfolgt ein Sample vom Audio-Interface bis zur MIDI-Note und zum Harmonizer-Klang.
Es gibt drei Takte: den **Sample-Takt** (Filter, Harmonizer), den **Hop-Takt** (alle 64 Samples bei
48 kHz: Analyse und alle Entscheidungen) und den **Block-Takt** des Audio-Callbacks (MIDI senden,
Einstellungen übernehmen, Messwerte veröffentlichen).
:::

## Die Signalkette

```{=html}
<figure>
<svg viewBox="0 0 680 430" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="10">
  <defs>
    <marker id="pf4" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#47494e"/></marker>
    <marker id="pf4g" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#22b07c"/></marker>
    <marker id="pf4o" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#f07a24"/></marker>
  </defs>
  <text x="10" y="16" font-weight="700" fill="#5d626b">Sample-Takt (Eingangsrate)</text>
  <rect x="10" y="26" width="76" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="48" y="43" text-anchor="middle" font-weight="600">Eingang</text><text x="48" y="57" text-anchor="middle" font-size="8.5">Eingangskanal</text>
  <rect x="104" y="26" width="86" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="147" y="43" text-anchor="middle" font-weight="600">Verstärkung</text><text x="147" y="57" text-anchor="middle" font-size="8.5">inputGainDb</text>
  <rect x="208" y="26" width="86" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="251" y="43" text-anchor="middle" font-weight="600">NaN-Schutz</text><text x="251" y="57" text-anchor="middle" font-size="8.5">|x| &lt; 10⁶</text>
  <rect x="312" y="26" width="104" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="364" y="43" text-anchor="middle" font-weight="600">Tiefpass 4. Ord.</text><text x="364" y="57" text-anchor="middle" font-size="8.5">min(5 kHz, 0,4 fs)</text>
  <rect x="434" y="26" width="90" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="479" y="43" text-anchor="middle" font-weight="600">Dezimierung</text><text x="479" y="57" text-anchor="middle" font-size="8.5">auf ≤ 48 kHz</text>
  <rect x="542" y="26" width="128" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="606" y="43" text-anchor="middle" font-weight="600">Hochpass</text><text x="606" y="57" text-anchor="middle" font-size="8.5">0,6 × tiefster Ton</text>
  <line x1="86" y1="46" x2="102" y2="46" stroke="#47494e" marker-end="url(#pf4)"/>
  <line x1="190" y1="46" x2="206" y2="46" stroke="#47494e" marker-end="url(#pf4)"/>
  <line x1="294" y1="46" x2="310" y2="46" stroke="#47494e" marker-end="url(#pf4)"/>
  <line x1="416" y1="46" x2="432" y2="46" stroke="#47494e" marker-end="url(#pf4)"/>
  <line x1="524" y1="46" x2="540" y2="46" stroke="#47494e" marker-end="url(#pf4)"/>
  <line x1="606" y1="66" x2="606" y2="96" stroke="#47494e" marker-end="url(#pf4)"/>
  <text x="614" y="86" font-size="8.5">Hop-Puffer (64)</text>
  <text x="10" y="112" font-weight="700" fill="#5d626b">Hop-Takt (≈ 1,33 ms)</text>
  <rect x="470" y="98" width="200" height="36" rx="5" fill="#fff" stroke="#d2224a" stroke-width="1.4"/><text x="570" y="114" text-anchor="middle" font-weight="600">PitchDetector</text><text x="570" y="127" text-anchor="middle" font-size="8.5">Periode, Klarheit, Oktav-/Leersaiten-Infos</text>
  <rect x="250" y="98" width="190" height="36" rx="5" fill="#fff" stroke="#9aa0a8"/><text x="345" y="114" text-anchor="middle" font-weight="600">BleedGuard (optional)</text><text x="345" y="127" text-anchor="middle" font-size="8.5">ersetzt/maskiert eine leere Saite</text>
  <line x1="470" y1="116" x2="442" y2="116" stroke="#47494e" marker-end="url(#pf4)"/>
  <rect x="250" y="150" width="190" height="36" rx="5" fill="#fff" stroke="#9aa0a8"/><text x="345" y="166" text-anchor="middle" font-weight="600">Pegelmessung</text><text x="345" y="179" text-anchor="middle" font-size="8.5">Effektivwert über ganze Perioden</text>
  <rect x="20" y="124" width="200" height="62" rx="5" fill="#fff" stroke="#d2224a" stroke-width="1.4"/><text x="120" y="142" text-anchor="middle" font-weight="600">NoteTracker</text><text x="120" y="156" text-anchor="middle" font-size="8.5">Input: Tonhöhe, Klarheit, Pegel, Hinweise</text><text x="120" y="170" text-anchor="middle" font-size="8.5">→ Note-on/off, Bend, Controller</text>
  <line x1="250" y1="116" x2="222" y2="140" stroke="#47494e" marker-end="url(#pf4)"/>
  <line x1="250" y1="168" x2="222" y2="166" stroke="#47494e" marker-end="url(#pf4)"/>
  <rect x="20" y="210" width="200" height="62" rx="5" fill="#fff" stroke="#d2224a" stroke-width="1.4"/><text x="120" y="228" text-anchor="middle" font-weight="600">OutputStage</text><text x="120" y="242" text-anchor="middle" font-size="8.5">Tonart, Harmonie, Freeze, MPE,</text><text x="120" y="256" text-anchor="middle" font-size="8.5">Nachklingen, externe Akkorde</text>
  <line x1="120" y1="186" x2="120" y2="208" stroke="#47494e" marker-end="url(#pf4)"/>
  <rect x="250" y="210" width="190" height="36" rx="5" fill="#fff" stroke="#9aa0a8"/><text x="345" y="226" text-anchor="middle" font-weight="600">ChordTracker</text><text x="345" y="239" text-anchor="middle" font-size="8.5">Keyboard → Akkord-Kontext</text>
  <line x1="250" y1="228" x2="222" y2="232" stroke="#47494e" marker-end="url(#pf4)"/>
  <rect x="20" y="300" width="200" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="120" y="317" text-anchor="middle" font-weight="600">MIDI-Schalter</text><text x="120" y="331" text-anchor="middle" font-size="8.5">MIDI Solo und MIDI Akkorde</text>
  <line x1="120" y1="272" x2="120" y2="298" stroke="#47494e" marker-end="url(#pf4)"/>
  <rect x="20" y="370" width="200" height="40" rx="5" fill="#fff" stroke="#f07a24" stroke-width="1.4"/><text x="120" y="387" text-anchor="middle" font-weight="600">MIDI-Port „VioLogic“</text><text x="120" y="401" text-anchor="middle" font-size="8.5">nach jedem 256er-Stück</text>
  <line x1="120" y1="340" x2="120" y2="368" stroke="#f07a24" stroke-width="1.5" marker-end="url(#pf4o)"/>
  <rect x="470" y="210" width="200" height="62" rx="5" fill="#fff" stroke="#9aa0a8"/><text x="570" y="228" text-anchor="middle" font-weight="600">updateHarmonizerFrame</text><text x="570" y="242" text-anchor="middle" font-size="8.5">Stimmen, Anschlag, Freeze, Drop,</text><text x="570" y="256" text-anchor="middle" font-size="8.5">PitchGuard, CertainGate, Glättung</text>
  <line x1="222" y1="236" x2="468" y2="244" stroke="#47494e" stroke-dasharray="4 2" marker-end="url(#pf4)"/>
  <rect x="470" y="300" width="200" height="40" rx="5" fill="#fff" stroke="#22b07c" stroke-width="1.4"/><text x="570" y="317" text-anchor="middle" font-weight="600">Harmonizer und Effektkette</text><text x="570" y="331" text-anchor="middle" font-size="8.5">Audio Solo und Audio Akkorde</text>
  <line x1="570" y1="272" x2="570" y2="298" stroke="#47494e" marker-end="url(#pf4)"/>
  <rect x="470" y="370" width="200" height="40" rx="5" fill="#fff" stroke="#22b07c" stroke-width="1.4"/><text x="570" y="387" text-anchor="middle" font-weight="600">Audio-Ausgänge</text><text x="570" y="401" text-anchor="middle" font-size="8.5">Stereosumme oder vier Stereopaare</text>
  <line x1="570" y1="340" x2="570" y2="368" stroke="#22b07c" stroke-width="1.5" marker-end="url(#pf4g)"/>
  <path d="M 30 66 C 30 290, 440 280, 468 320" fill="none" stroke="#22b07c" stroke-dasharray="4 3" marker-end="url(#pf4g)"/>
  <text x="250" y="292" font-size="8.5" fill="#22b07c">Rohsignal (vor der Verstärkung, in voller Rate)</text>
  <rect x="250" y="370" width="190" height="40" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="345" y="387" text-anchor="middle" font-weight="600">Engine::Meter</text><text x="345" y="401" text-anchor="middle" font-size="8.5">→ Atomics → Anzeige, Diagnose</text>
</svg>
<figcaption><b>Abbildung 4.1</b> – Der Weg eines Samples. Oben der Sample-Takt der Analyse, in der Mitte die Entscheidungen pro Hop, unten die Ausgänge. Der Harmonizer bekommt das Rohsignal in voller Rate (seit 2.4 durch den Piezo-EQ), aber die Steuerdaten pro Hop.</figcaption>
</figure>
```

## Vorverarbeitung im Sample-Takt

`Engine::process` (`core/Engine.cpp`) läuft für jedes Sample des Eingangsblocks:

1. **Verstärkung** (`inputGainDb`, linear umgerechnet). Sie wirkt auf die Analyse und den
   getrennten Soloweg. Der Harmonizer hat einen eigenen Trim (`harmonyTrimDb`).
2. **Schutz vor ungültigen Werten:** Ist ein Sample NaN, unendlich oder |x| ≥ 10⁶, wird es zu 0.
3. Die optionalen **Frequenzfilter** in **03 Filter** bearbeiten nur das Signal der Erkennung.
   `InputFilter` schaltet Brummfilter, Hochpass und Tiefpass in dieser Reihenfolge.
   Es folgt der **Tiefpass 4. Ordnung** (Butterworth aus zwei Biquads mit Q = 0,5412 und Q = 1,3066) bei
   min(5 kHz, 0,4 · fs). Er entfernt Bogengeräusch und die schrillen Piezo-Anteile, die der
   Tonhöhenerkennung nichts nützen, und dient gleichzeitig als Anti-Aliasing-Filter für:
4. **Dezimierung** auf höchstens 48 kHz: `decim = round(fs_in / 48000)`; bei 96 kHz wird jedes
   zweite Sample genommen. Die interne Rate `fs` ist dann 48 kHz (bei 44,1 oder 48 kHz ist
   `decim = 1`).
5. **Hochpass** 2. Ordnung (Q 0,7071) bei 0,6 × Frequenz des tiefsten eingestellten Tons. Er
   entfernt Trittschall und Rumpeln, ohne die tiefste Saite zu berühren.
6. **Hop-Puffer:** Sind `hop` Samples gesammelt (`hop = max(16, round(fs / 750))`, also 64 bei
   48 kHz und 59 bei 44,1 kHz), wird `analyseHop` aufgerufen.

::: warum
**Warum 750 Analysen pro Sekunde?** Ein Hop von 1,33 ms ist feiner als jede musikalisch relevante
Zeitspanne und viel feiner als das Analysefenster (3 bis 17 ms). Ein kleinerer Hop würde mehr
Rechenzeit kosten, ohne die Latenz merklich zu senken – die Latenz wird vom Fenster und von den
Bestätigungs-Hops bestimmt. Ein größerer Hop würde dagegen die Zeitauflösung der Bogenwechsel- und
Anschlagserkennung (Pegelanstieg in 40 ms, Einbruch um 9 dB) vergröbern. Dass der Hop in Samples
der internen Rate gerechnet wird, macht alle Zeitkonstanten von der Abtastrate unabhängig.

**Warum herunterrechnen?** Die höchste Note (C8, 4186 Hz) braucht keine 96 kHz; der Detector rechnet
pro Hop über alle Lags zwischen kürzester und längster Periode, und deren Anzahl in Samples wächst
linear mit der Rate. Bei 96 kHz würde die Analyse ohne Dezimierung das Doppelte kosten.
:::

## Ein Hop: die Reihenfolge in `Engine::analyseHop`

Die Reihenfolge ist wichtig, weil spätere Stufen die Ergebnisse früherer im selben Hop brauchen.
Einmal pro Audioblock, vor dem ersten Hop, ruft `Engine::process` `configure(settings)` und seit 2.4,
wenn die Leersaiten-Dämpfung an ist, `bleed.setOptions(settings)` (Stärke, Abklingfenster,
Re-Trigger, eingemessene Saiten; ohne Änderung nur ein Vergleich). Dann pro Hop:

| # | Schritt | Code | Ergebnis |
|-|--------------|----------|----------|
| 1 | Hop in die Historie des Detectors | `detector.push` | Ringpuffer der letzten ~40 ms |
| 2 | Akkord-Keyboard fortschreiben, Akkord an die Ausgabestufe | `chords.advance`, `stage.setChord` | läuft auch bei ausgeschalteter Erkennung, damit der Akkord sofort da ist |
| 3 | Hauptschalter aus? → einmal alles beenden, dann nur Pegel messen | `silenceOutput` | Tracker beendet, Ausgabestufe entlassen, CC123; 2.4: Intonationsmessung zurückgesetzt, Auto-Scale vergisst die laufende Note (Tonart bleibt) |
| 4 | Hinweis-Periode aus der klingenden Note | `tracker.trackedPitch()` | Hint für den Detector |
| 5 | Leerlauf-Prüfung: kein Ton und Kurzpegel < In-Schwelle − 18 dB → Analyse überspringen | `kIdleSkipDb` | spart Rechenzeit |
| 6 | Leersaiten-Dämpfung: Hop in den Kammfilter | `bleed.push` | nur wenn eingeschaltet |
| 7 | Periodenschätzung | `detector.analyse(hint, wantsHint)` | `PitchDetector::Result` |
| 8 | Leersaiten-Dämpfung: Ergebnis ersetzen oder maskieren | `bleed.decide` | |
| 9 | Pegel über ganze Perioden (≥ 5 ms; bei klingender Note deren Periode) | `detector.meanSquare` | `levelDb` |
| 10 | Eingabe für den Tracker füllen | `NoteTracker::Input` | Tonhöhe, Klarheit, Pegel, Hinweise, Bogen-Cue |
| 11 | Nachklang einer leeren Saite prüfen | `bleed.rejectTail` | Bei einem erkannten Nachklang erhält der Tracker eine Pause. |
| 12 | Noten-Entscheidung | `tracker.process` | Ereignisse dieses Hops |
| 13 | „Ganz sicher“-Tor für den Harmonizer | `updateCertainGate` | |
| 14 | Tonhöhe für die Glissando-Sperre an die Ausgabestufe übermitteln | `stage.setGlide` | |
| 15 | 2.4: Auto-Scale – Noten des Hops in den Tonart-Finder, *vor* dem Tonart-Filter; Wechsel mit Notenbeginn → `stage.keyFollowsNote()` (R5e) | `autoScaleHop(s, levelDb)` | gefundene Tonart |
| 16 | Ausgabestufe; mit Auto-Scale eine Kopie der Einstellungen mit der gefundenen Tonart | `stage.process(…, keyed(s), …)` | MIDI-Ereignisse in `out` |
| 17 | Messwerte füllen, 2.4 auch die Protokollwerte der Leersaiten-Unterdrückung; Akkord-Messwerte | `currentMeter`, `fillChordMeter` | Anzeige, Diagnose |
| 18 | 2.4: Intonationsmessung auf der Tonhöhe dieses Hops, dann die Auto-Scale-Messwerte | `tuneHop`, `fillAutoMeter` | `Meter::tune`, `autoRoot` … |
| 19 | Trace und Telemetrie | `pushTrace`, `telemetry->push` | Werkzeuge, Einmessen |
| 20 | MIDI-Ausgänge filtern und Effekte anwenden | `filterMidiOutputs`, `midiEffects.hop`, `mpeOutput.hop` | MIDI-Ereignisse für den Ausgang |
| 21 | Saite, Lage und Helligkeitsindex des Tons bei aktiver Audioausgabe | `toneEst.hop` | `Meter::toneOpen` … |
| 22 | Harmonizer-Rahmen | `updateHarmonizerFrame` | gilt ab dem nächsten Sample |
| 23 | Diagnose-Tap | `tapHop` → `hopTap->hop(offset, meter)` | Diagnose-Ring |

Die Schritte 20 bis 23 stehen in `Engine::process` direkt hinter dem Aufruf von `analyseHop`.
Zwischen 21 und 22 rechnet der Harmonizer den Abschnitt bis zu diesem Sample (nächster Abschnitt).

## Zwischen den Hops: der Harmonizer

Der Harmonizer läuft im Sample-Takt, aber er wird nicht Sample für Sample aufgerufen.
`Engine::process` teilt den Eingangsblock an den Hop-Grenzen: Zwischen zwei Hops rechnet
`Harmonizer::process` den ganzen Abschnitt
mit dem zuletzt gesetzten `Harmonizer::Frame`. Er bekommt dabei das **Rohsignal** vor der
Verstärkung und in der vollen Rate des Interfaces – die Filter der Analyse würden den Klang
verfälschen.

Seit 2.4 geht dieser Aufruf über `Engine::renderVoices`: Der Abschnitt läuft in Stücken von 512
Samples durch den **Piezo-EQ** (`PiezoEq`, Kapitel 8.3) in den Puffer `eqBuffer`, und erst diese
Kopie geht an den Harmonizer. Der EQ folgt dem String-Brightness-Index, den der
`StringToneEstimator` in Schritt 21 bestimmt hat; der Schätzer selbst bekommt jedes Sample des
Rohsignals (`toneEst.push`, vor der Verstärkung) und rechnet bei aktiver Audioausgabe. Die Analyse sieht vom EQ nichts.

Die Rumpelsperre und der Krächzfilter wirken auf den bearbeiteten Audioweg.
Bei getrennter Ausgabe oder aktiver Effektkette stellt `Engine::mixBuses` vier
Stereopaare bereit. **Solo Dry** bleibt live. **Solo Wet** kann den Ton vor den
weiteren Effekten halten. Die beiden Akkordausgänge greifen den Klang vor und
nach den vier frei belegbaren Effektplätzen ab. Siehe [Effektwege](#effektwege).

## Was aus der Engine herauskommt

Am Ende von `Engine::process` stehen drei Ergebnisse:

1. **MIDI-Ereignisse** in der Liste des Aufrufers, mit `sampleOffset` im Eingangsblock. Vorher
   filtert `Engine::filterMidiOutputs` nach den Schaltern „MIDI Solo“ und „MIDI Akkorde“
   (2.2): Wird ein Schalter ausgeschaltet, gehen am Blockanfang die Note-offs der noch klingenden
   Noten dieses Ausgangs hinaus; wird er eingeschaltet, werden die zwischenzeitlich verpassten
   Controller-Werte nachgesendet. Dafür merkt sich die Engine pro Kanal, welche Noten gesendet
   klingen (`outNote[16][128]`) und welche Controller-Werte gesendet bzw. gewünscht sind
   (`outSent`, `outWant`).
2. **Audio** als Stereosumme in `left`/`right` oder zusätzlich als vier Paare in `AudioBuses`.
3. **Messwerte** (`meter()`), die der `AudioHost` in Atomics kopiert.

::: warum
**Warum werden die MIDI-Ausgänge erst am Ende gefiltert und nicht schon in der Ausgabestufe?** Weil
die Harmonie- und Freeze-Logik auch bei ausgeschaltetem MIDI weiterlaufen muss: Der Audio-Harmonizer
spielt dieselben Stimmen, und beim Wiedereinschalten soll sofort der richtige Zustand gesendet werden.
Die Ausgabestufe weiß also nichts von den Schaltern; die Engine schneidet nur die Ausgabe ab und
gleicht beim Umschalten aus. So bleiben MIDI und Audio auch dann synchron, wenn MIDI aus ist.
:::

## Wie die Einstellungen fließen

```{=html}
<figure>
<svg viewBox="0 0 680 210" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="10">
  <defs><marker id="pf5" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#47494e"/></marker></defs>
  <rect x="10" y="20" width="130" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="75" y="38" text-anchor="middle" font-weight="600">Bedienelement</text><text x="75" y="53" text-anchor="middle" font-size="8.5">Maus, Taste, MIDI-Lernen</text>
  <rect x="10" y="80" width="130" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="75" y="98" text-anchor="middle" font-weight="600">Preset / Profil</text><text x="75" y="113" text-anchor="middle" font-size="8.5">laden (Programmwechsel)</text>
  <rect x="10" y="140" width="130" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="75" y="158" text-anchor="middle" font-weight="600">Kamera / Freeze</text><text x="75" y="173" text-anchor="middle" font-size="8.5">Gesten, Taster</text>
  <rect x="190" y="70" width="150" height="64" rx="6" fill="#fff" stroke="#d2224a" stroke-width="1.5"/><text x="265" y="92" text-anchor="middle" font-weight="700">MainComponent</text><text x="265" y="107" text-anchor="middle" font-size="8.5">vm::Settings (Message-Thread)</text><text x="265" y="121" text-anchor="middle" font-size="8.5">+ AppSettings (App-weit)</text>
  <rect x="390" y="20" width="130" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="455" y="38" text-anchor="middle" font-weight="600">SettingsStore</text><text x="455" y="53" text-anchor="middle" font-size="8.5">ViolinMIDI.settings, 500 ms</text>
  <rect x="390" y="80" width="130" height="44" rx="5" fill="#fff" stroke="#47494e"/><text x="455" y="98" text-anchor="middle" font-weight="600">AudioHost</text><text x="455" y="113" text-anchor="middle" font-size="8.5">setSettings (SpinLock)</text>
  <rect x="390" y="140" width="130" height="44" rx="5" fill="#f4f5f7" stroke="#47494e"/><text x="455" y="158" text-anchor="middle" font-weight="600">StatusFeedback</text><text x="455" y="173" text-anchor="middle" font-size="8.5">Änderungen → MIDI</text>
  <rect x="560" y="80" width="110" height="44" rx="5" fill="#fff" stroke="#d2224a"/><text x="615" y="98" text-anchor="middle" font-weight="600">Engine</text><text x="615" y="113" text-anchor="middle" font-size="8.5">Kopie pro Block</text>
  <line x1="140" y1="42" x2="188" y2="88" stroke="#47494e" marker-end="url(#pf5)"/>
  <line x1="140" y1="102" x2="188" y2="102" stroke="#47494e" marker-end="url(#pf5)"/>
  <line x1="140" y1="162" x2="188" y2="118" stroke="#47494e" marker-end="url(#pf5)"/>
  <line x1="340" y1="88" x2="388" y2="44" stroke="#47494e" marker-end="url(#pf5)"/>
  <line x1="340" y1="102" x2="388" y2="102" stroke="#47494e" marker-end="url(#pf5)"/>
  <line x1="340" y1="118" x2="388" y2="160" stroke="#47494e" marker-end="url(#pf5)"/>
  <line x1="520" y1="102" x2="558" y2="102" stroke="#47494e" marker-end="url(#pf5)"/>
  <text x="530" y="96" font-size="8.5" fill="#5d626b">Try-Lock</text>
</svg>
<figcaption><b>Abbildung 4.2</b> – Einstellungen: Alle Quellen ändern das eine <code>Settings</code>-Exemplar im Message-Thread; von dort gehen Kopien an den Speicher, die Audio-Engine und die Statusrückmeldung.</figcaption>
</figure>
```

Es gibt genau **ein maßgebliches `Settings`-Exemplar**, das der `MainComponent` im Message-Thread.
Alle Quellen ändern dieses Exemplar: die Maus, die MIDI-Fernsteuerung (über den Message-Thread), das
Laden eines Presets oder Geigen-Presets, die Kamera-Gesten und die Freeze-Taster. Nach jeder Änderung
gehen Kopien an den `AudioHost` (für die Engine), an den `SettingsStore` (verzögert auf die Platte)
und an die Statusrückmeldung. Einige Felder sind „App-weit“ und gehören nicht in Presets
(`enabled` und die Keyboard-Einstellungen `chordSplit`, `chordWholeKeyboard`, `chordLatch` – „das
Setup des Keyboarders“); die App setzt sie aus ihren `AppSettings` (`app/SettingsStore.h`), bevor die
Kopie an die Engine geht. Ebenfalls nur App-weit sind MIDI-Ports, Fernsteuerungs-Zuordnungen,
Kamera, Profile, Harmonizer-Ausgabegerät, eigene Voicings und die Diagnose-Aufnahme.

Die Engine passt die Kopie über `Engine::effective` an. Bei MPE gilt ein Bend-Bereich
von 48 Halbtönen (`kMpeBendRange`). Im Audiomodus **Solo + Akkorde** sperrt der
Phasenschutz den separaten Soloausgang und die alten Solo-Effektwege. Ändern
sich Felder, die die Analyse selbst betreffen (Tonumfang, Kammerton, Ansprache, Leersaiten), ruft
die Engine `configure` auf und stellt Detector-Bereich, Fenstergrößen und Leersaiten neu ein – im
Audio-Thread, aber ohne Allokation, weil alle Puffer für den größten Bereich angelegt sind.
