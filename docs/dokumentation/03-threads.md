# Threads und Echtzeit {#threads}

::: kapitelvorspann
VioLogic ist ein Echtzeit-Programm: Alle 1,3 bis 2,7 ms (64 bzw. 128 Samples bei 48 kHz) ruft
macOS den Audio-Callback auf, und wenn er nicht rechtzeitig fertig wird, entsteht ein Aussetzer im
Audio-Ausgang und eine verspätete Note. Dieses Kapitel zeigt, welche Threads es gibt, wie sie Daten
austauschen, ohne einander zu blockieren, welche Regeln im Audio-Thread gelten und woraus sich die
Latenz zusammensetzt.
:::

## Die Threads im Überblick

```{=html}
<figure>
<svg viewBox="0 0 680 360" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="10.5">
  <defs><marker id="pf3" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#47494e"/></marker></defs>
  <rect x="250" y="20" width="180" height="120" rx="8" fill="#fff" stroke="#d2224a" stroke-width="1.8"/>
  <text x="340" y="40" text-anchor="middle" font-weight="700" fill="#d2224a">Audio-Thread</text>
  <text x="340" y="58" text-anchor="middle" font-size="9.5">AudioHost::audioDevice…Callback</text>
  <text x="340" y="74" text-anchor="middle" font-size="9.5">Engine::process (256er-Stücke)</text>
  <text x="340" y="90" text-anchor="middle" font-size="9.5">MIDI senden (sendMessageNow)</text>
  <text x="340" y="106" text-anchor="middle" font-size="9.5">Messwerte → Atomics</text>
  <text x="340" y="122" text-anchor="middle" font-size="9.5">Diagnose-Ring, Einmess-Ringe</text>
  <rect x="250" y="230" width="180" height="110" rx="8" fill="#f4f5f7" stroke="#47494e" stroke-width="1.4"/>
  <text x="340" y="250" text-anchor="middle" font-weight="700">Message-Thread</text>
  <text x="340" y="268" text-anchor="middle" font-size="9.5">MainComponent, Timer 30 Hz</text>
  <text x="340" y="284" text-anchor="middle" font-size="9.5">Bedienung, Presets, Dateien</text>
  <text x="340" y="300" text-anchor="middle" font-size="9.5">Statusrückmeldung, Lernen</text>
  <text x="340" y="316" text-anchor="middle" font-size="9.5">Kamera-Ergebnisse auswerten</text>
  <rect x="14" y="20" width="170" height="54" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="99" y="40" text-anchor="middle" font-weight="600">CoreMIDI: Fernsteuerung</text>
  <text x="99" y="56" text-anchor="middle" font-size="9">MidiRemote (MIDI-Eingang)</text>
  <rect x="14" y="92" width="170" height="54" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="99" y="112" text-anchor="middle" font-weight="600">CoreMIDI: Keyboard</text>
  <text x="99" y="128" text-anchor="middle" font-size="9">ChordInput (Externe Chords)</text>
  <rect x="14" y="230" width="170" height="54" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="99" y="250" text-anchor="middle" font-weight="600">Kamera-Queue</text>
  <text x="99" y="266" text-anchor="middle" font-size="9">AVFoundation + Vision, ~15 fps</text>
  <rect x="496" y="20" width="170" height="54" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="581" y="40" text-anchor="middle" font-weight="600">Einmessen</text>
  <text x="581" y="56" text-anchor="middle" font-size="9">Aufnahme-Thread + Analyse-Worker</text>
  <rect x="496" y="92" width="170" height="54" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="581" y="112" text-anchor="middle" font-weight="600">Diagnose-Export</text>
  <text x="581" y="128" text-anchor="middle" font-size="9">Hintergrund: WAV, CSV, MIDI</text>
  <rect x="496" y="230" width="170" height="54" rx="6" fill="#f4f5f7" stroke="#47494e"/>
  <text x="581" y="250" text-anchor="middle" font-weight="600">UpdateManager</text>
  <text x="581" y="266" text-anchor="middle" font-size="9">juce::Thread: prüfen, laden</text>
  <g font-size="8.8" fill="#5d626b">
  <line x1="184" y1="47" x2="250" y2="250" stroke="#47494e" marker-end="url(#pf3)"/>
  <text x="196" y="160" transform="rotate(72 196 160)">lock-freie Queue + AsyncUpdater</text>
  <line x1="184" y1="119" x2="248" y2="100" stroke="#47494e" marker-end="url(#pf3)"/>
  <text x="188" y="98">SpscRing&lt;MidiEvent&gt;(1024)</text>
  <line x1="184" y1="257" x2="248" y2="280" stroke="#47494e" marker-end="url(#pf3)"/>
  <text x="188" y="288">callAsync</text>
  <path d="M 184 245 C 220 200, 230 150, 250 130" fill="none" stroke="#f07a24" marker-end="url(#pf3)"/>
  <text x="196" y="205" fill="#f07a24">Bogen-Cue (atomic 64 Bit)</text>
  <line x1="320" y1="228" x2="320" y2="142" stroke="#47494e" marker-end="url(#pf3)"/>
  <text x="270" y="190">Settings (SpinLock)</text>
  <line x1="360" y1="142" x2="360" y2="228" stroke="#22b07c" marker-end="url(#pf3)"/>
  <text x="366" y="180" fill="#22b07c">Messwerte (Atomics)</text>
  <text x="366" y="194" fill="#22b07c">takeMeters()</text>
  <line x1="430" y1="40" x2="494" y2="44" stroke="#47494e" marker-end="url(#pf3)"/>
  <text x="434" y="32">SpscRing Audio/Hops</text>
  <line x1="430" y1="118" x2="494" y2="118" stroke="#47494e" marker-end="url(#pf3)"/>
  <text x="434" y="112">DiagRing</text>
  <line x1="496" y1="257" x2="432" y2="270" stroke="#47494e" marker-end="url(#pf3)"/>
  <text x="440" y="296">callAsync</text>
  </g>
</svg>
<figcaption><b>Abbildung 3.1</b> – Threads und Kanäle. Nur der Audio-Thread hat eine Echtzeit-Pflicht; alle Verbindungen zu ihm sind lock-frei (Ringpuffer, Atomics) oder nur ein Try-Lock.</figcaption>
</figure>
```

| Thread | Wer startet ihn | Was läuft dort | Darf blockieren? |
|---|---|---|---|
| **Audio-Thread** | CoreAudio über `juce::AudioDeviceManager` | `AudioHost::audioDeviceIOCallbackWithContext`: Engine, MIDI-Ausgabe, Messwerte, Diagnose-Ring, Einmess-Ringe, Einmess-Beispiel abspielen | **nein** |
| **Message-Thread** | JUCE (Haupt-Thread) | alle Komponenten, `MainComponent::timerCallback` (30 Hz), Dateien, Presets, Profile, Statusrückmeldung, Auswertung der Kamera-Ergebnisse | kurz (UI) |
| **CoreMIDI-Threads** | macOS, je MIDI-Eingang | `MidiRemote::handleIncomingMidiMessage` (Fernsteuerung, Lernen), `ChordInput` (Keyboard) | nein (sie geben nur weiter) |
| **Kamera-Queue** | AVFoundation (`CameraTracker_mac.mm`) | Bilder holen, Vision (Gesicht, Hand), Marker, Bogenhand (`BowTracker`) | ja, unabhängig |
| **Einmessen** | `CalibrationSession` | Aufnahme aus den Ringen in Dateien, Auswertung parallel (`parallelFor`) | ja |
| **Diagnose-Export** | `DiagnosisRecorder` | 10 Minuten aus dem Ring in WAV/CSV/MIDI schreiben | ja |
| **UpdateManager** | `juce::Thread` | Versionsliste holen, Zip laden, entpacken, prüfen | ja |

## Der Audio-Callback Schritt für Schritt

`AudioHost::audioDeviceIOCallbackWithContext` (`app/AudioHost.cpp`) ist der einzige Ort, an dem die
App Code im Audio-Thread ausführt. Sein Ablauf:

1. **`juce::ScopedNoDenormals`**: Denormale Zahlen (sehr kleine Gleitkommawerte, wie sie in
   ausklingenden IIR-Filtern entstehen) werden auf null gesetzt. Ohne das kann ein Filter im
   Ausklang die CPU-Last vervielfachen.
2. **Ausgänge löschen.** Klang geht nur hinaus, wenn der Audio-Harmonizer an ist.
3. **Eingang wählen:** Der erste aktive Eingangskanal trägt die Geige.
4. **Einstellungen übernehmen – mit Try-Lock.** Der Message-Thread schreibt neue Einstellungen
   unter einem `juce::SpinLock` in `sharedSettings` (`AudioHost::setSettings`). Der Audio-Thread
   versucht den Lock nur (`ScopedTryLockType`); bekommt er ihn nicht, rechnet er mit der Kopie des
   letzten Blocks weiter. Er wartet also nie.
5. **Diagnose-Ring betreten** (`diag.enter()`, 2.3) und der Engine als Hop-Tap geben.
6. **Akkord-Keyboard:** Flags (`chordKeysUp`, `chordReset`, Überlauf) auswerten, dann die
   Keyboard-Ereignisse aus der `SpscRing<MidiEvent>` (1024 Plätze) in Stücken zu 256 abholen und der
   Engine geben (`Engine::chordInput`). Lief die Queue über, gelten alle Tasten als losgelassen –
   der Rest in der Queue wäre unvollständig.
7. **Einmess-Telemetrie:** Läuft eine Einmess-Aufnahme, bekommt die Engine einen Ring für ihre
   Hop-Daten (`setTelemetry`).
8. **Panik** („Alle Noten aus“): `Engine::shutdown` plus CC123 auf allen benutzten Kanälen.
9. **Kamera-Controller:** Zwei Atomics (`pendingController`, je `Nummer << 8 | Wert`) tragen die
   letzten Werte der XY-Achsen; sie gehen nur hinaus, solange Erkennung und MIDI-Hauptstimme an sind,
   und sonst beim ersten Block danach (2.2).
10. **Verarbeitung in Stücken zu 256 Samples** (`kChunk`): Für jedes Stück wird der Bogen-Cue der
    Kamera mit dem Zeitpunkt verglichen, zu dem dieses Stück gehört wurde (`hostparts::heardSec`,
    mit der vom Treiber gemeldeten Eingangslatenz), dann läuft `Engine::process`, die Ausgabe des
    Harmonizers wird auf die Ausgangskanäle kopiert (ein Kanal: L+R je zur Hälfte), und die
    MIDI-Ereignisse gehen sofort hinaus (`AudioHost::send` → `juce::MidiOutput::sendMessageNow`).
11. **Messwerte veröffentlichen:** die `Engine::Meter`-Felder in Atomics; Ereignisse wie „Clip“,
    „MIDI gesendet“ oder `silentWhy` bleiben gesetzt, bis der Message-Thread sie abholt
    (`takeMeters`, „latched“), damit kein kurzes Ereignis zwischen zwei Bildschirm-Frames verloren
    geht.
12. **Lastmessung:** Zeit im Callback, in der Engine und im Harmonizer, Spitzenlast, Aussetzer
    (Callback über dem Budget oder eine Lücke in der Blockfolge) – für die Statuszeile und die
    Performance-Ansicht.

::: warum
**Warum Stücke zu 256 Samples und MIDI nach jedem Stück?** Bis 1.2 wurde MIDI erst am Ende des
ganzen Callbacks gesendet. Bei großen Puffern (512 oder 1024 Samples) kam eine Note dann bis zu
21 ms nach dem Hop, in dem sie erkannt wurde. Seit 1.3.0 (CHANGELOG: „MIDI wird alle 256 Samples
gesendet“) verarbeitet der Callback den Block in Stücken und sendet nach jedem Stück. Bei 64 oder 128
Samples ändert das nichts, bei großen Puffern halbiert oder viertelt es die Verzögerung. 256 ist
ein Kompromiss: kleiner würde mehr Aufrufe von `Engine::process` und CoreMIDI kosten, ohne dass die
übliche Bühnenpuffergröße (64–128) etwas davon hätte.
:::

## Regeln für den Audio-Thread

Der Code hält sich an die üblichen Echtzeit-Regeln; die Kopfkommentare der Kern-Klassen sagen bei
jeder Methode, ob sie im Audio-Thread laufen darf.

| Regel | Wie umgesetzt |
|---|---|
| **Keine Allokation** | Alle Puffer werden in `prepare` angelegt (Engine, Detector, Tracker, Harmonizer, BleedGuard, SoloFreeze, FxRack, `StringToneEstimator`, `PiezoEq` und EQ-Puffer). Die Ausgabeliste ist vorab reserviert (`events.reserve(max(4096, maxEventsFor(256)+64))`), und die Engine schreibt nie mehr als `maxEventsFor(n)` Ereignisse. Die Kandidatenliste des Detectors ist reserviert. |
| **Keine Locks** | Einstellungen per Try-Lock; alles andere über Atomics und `SpscRing` (`core/SpscRing.h`: ein Erzeuger, ein Verbraucher, `std::atomic` mit acquire/release, Größe Zweierpotenz). |
| **Keine Ein-/Ausgabe** | Keine Dateien, keine Logs. Die Diagnose schreibt in einen vorab angelegten Ring (`DiagRing`), den ein anderer Thread exportiert. |
| **Begrenzte Arbeit** | Analyse nur alle 64 Samples (Hop); im Ruhezustand wird die Analyse ganz übersprungen, wenn der Pegel 18 dB unter der In-Schwelle liegt (`kIdleSkipDb`). Der Detector rechnet seit 2.2 blockweise Korrelationen mit Kosten linear im Lag-Bereich. |
| **Robust gegen schlechte Eingaben** | Jedes Sample mit \|x\| ≥ 10⁶, NaN oder ∞ wird durch 0 ersetzt, bevor es in einen Filter geht (sonst bliebe ein IIR-Filter für immer NaN). Alle Einstellungen werden geklemmt. |
| **Keine Denormalen** | `ScopedNoDenormals` im Callback. |

::: inferenz
**Zwei Stellen sind nicht streng echtzeitsicher**, gelten aber in der Praxis als unkritisch:
(1) `juce::MidiOutput::sendMessageNow` ruft CoreMIDI direkt aus dem Audio-Thread auf. CoreMIDI
garantiert das nicht als echtzeitsicher, in der Praxis kehrt `MIDISend`/`MIDIReceived` für einen
virtuellen Port sofort zurück. Die Alternative (eine Queue zu einem eigenen MIDI-Thread) würde einen
zusätzlichen Thread-Wechsel und damit Latenz und Jitter kosten. (2) Der Zeitstempel `sampleOffset`
der Ereignisse wird beim Senden nicht genutzt: alle Ereignisse eines 256er-Stücks gehen zum
Zeitpunkt seiner Verarbeitung hinaus. Der dadurch entstehende Jitter ist höchstens ein Stück
(bei 64 Samples Puffer: 1,3 ms) und liegt unter dem Hop-Raster der Erkennung. Wer hier etwas ändert,
sollte beides im Blick behalten.
:::

## Der Message-Thread

Der Message-Thread (JUCE-Haupt-Thread) trägt die ganze Bedienung. Seine wichtigsten periodischen
Aufgaben:

- **`MainComponent::timerCallback`** mit `kTimerHz = 30`: holt einmal pro Tick die Messwerte
  (`AudioHost::takeMeters`), baut daraus einen `LiveFrame` für die Anzeige (Notenanzeige,
  Zeitleiste mit Tonhöhe, Pegel, Ausgabe-Ebenen) und die Performance-Ansicht, aktualisiert die
  Statuszeile und gibt den Kamera-Ergebnissen eine Chance. Ist das Fenster verborgen (MainStage im
  Vordergrund), wird nichts gezeichnet.
- **Einstellungen ändern:** Jede Bedienung ändert das `Settings`-Exemplar der `MainComponent` und
  ruft `AudioHost::setSettings`. Gespeichert wird verzögert (`juce::PropertiesFile` mit 500 ms
  Speicher-Verzögerung), damit ein gezogener Regler nicht 30 Mal pro Sekunde die Datei schreibt.
- **Statusrückmeldung (2.2):** `StatusFeedback` vergleicht etwa 30 Mal pro Sekunde den Zustand aller
  per MIDI zugewiesenen Bedienelemente mit dem zuletzt gemeldeten und sendet nur Änderungen.

## MIDI-Eingänge

Zwei Klassen hören auf MIDI-Eingänge, beide auf den CoreMIDI-Threads, die JUCE dafür anlegt:

- **`MidiRemote`** (Fernsteuerung, 1.3): Jede Nachricht wird in eine lock-freie Queue gelegt und
  per `juce::AsyncUpdater` auf dem Message-Thread ausgewertet – dort wird „Lernen“ abgeschlossen,
  der zugewiesene Parameter geändert und die Statusrückmeldung angestoßen. Die Fernsteuerung ändert
  also Einstellungen genauso wie ein Mausklick.
- **`ChordInput`** (Externe Chords, 2.1): Noten und Pedal (CC64) des Keyboards gehen direkt in die
  `SpscRing<MidiEvent>` des `AudioHost` (`pushChordMidi`). Der Weg über den Message-Thread wäre zu
  langsam: Der Akkord muss vor der nächsten Melodienote da sein. Verschwindet der Eingang (Network
  MIDI getrennt), setzt die App `chordKeysUp`; ein gehaltener (latched) Akkord bleibt.

## Die Kamera

Die Kamera läuft vollständig auf einer eigenen Dispatch-Queue (`CameraTracker_mac.mm`):
AVFoundation liefert Bilder, Vision findet Gesicht und Hand, `CameraMarker` sucht einen farbigen
Marker, `BowTracker` (`CameraBow.*`) verfolgt die Bogenhand. Die Ergebnisse (rund 15 pro Sekunde)
gehen per `callAsync` an den Message-Thread, wo `CameraLogic` sie in XY-Werte, Gesten und Schalter
übersetzt. Zum Audio-Thread führen nur zwei schmale Wege:

1. die beiden Controller-Slots (XY-Pad) als Atomics, siehe oben;
2. der **Bogen-Cue** als ein einziges 64-Bit-Atomic: Die Kamera kündigt ein Zeitfenster an, in dem
   sie einen Bogenwechsel sieht; `cam::cueContains(cue, heard)` prüft im Audio-Thread, ob das gerade
   verarbeitete Audiostück in dieses Fenster fällt. Ein `static_assert` stellt sicher, dass das
   Atomic lock-frei ist.

::: warum
Das Kamerabild kommt mit 30–60 ms Verzögerung und nur 15–30 Mal pro Sekunde. Es kann deshalb
nie selbst eine Note auslösen; es macht nur die Audio-Erkennung empfindlicher (NoteTracker-Regeln
B1–B7, Kapitel 5.3 und 5.10): Während die Kamera einen Bogenwechsel ankündigt, genügt ein flacherer
Pegeleinbruch für einen neuen Strich. Der Zeitvergleich über `heardSec` gleicht die Laufzeiten aus,
weil Bild und Ton mit derselben Uhr (`Time::getMillisecondCounterHiRes`) gestempelt werden.
:::

## Latenz: woraus sie besteht

Die Zeit vom Bogenansatz bis zur Note in MainStage setzt sich zusammen aus:

| Anteil | Größe | Bestimmt durch |
|---|---|---|
| Eingangspuffer des Interfaces | 64–128 Samples (1,3–2,7 ms) bei 48 kHz | Gerät/Einstellung; die App wählt einen kleinen Puffer, solange der Nutzer keinen gewählt hat |
| Filter der Vorverarbeitung | < 0,5 ms (Gruppenlaufzeit des 5-kHz-Tiefpasses) | `Engine::prepare` |
| Hop-Raster | im Mittel ½ Hop = 0,7 ms | `hop = max(16, fs/750)` |
| Analysefenster | max(Mindestfenster, Perioden × Periode): bei A4 3 ms, bei B♭1 17 ms (Normal) | Ansprache, Tonhöhe |
| Bestätigung | 2/3/5/8 Hops (Schnell/Normal/Sicher/Ganz sicher) plus Wartezeiten der Wächter | `NoteTracker::Tuning` |
| Bogenansatz selbst | bis eine Saite eine klare Periode hat: 5–30 ms | Spieltechnik |
| MIDI-Weg und Puffer von MainStage | 1–3 ms | MainStage |

Das README nennt gemessene Gesamtwerte (künstliche Geigentöne, 48 kHz, ohne Audiopuffer):

| Ton | Schnell | Normal | Sicher |
|---|---|---|---|
| B♭1 (58 Hz, tiefste Saite) | 35 ms | 51 ms | 74 ms |
| C3 (131 Hz) | 17 ms | 23 ms | 33 ms |
| A4 (440 Hz) | 10 ms | 11 ms | 15 ms |
| E6 (1319 Hz) | 6 ms | 7 ms | 11 ms |

„Ganz sicher“ setzt im Mittel etwa 4 ms nach „Sicher“ ein, bei unsicherem Bogenansatz bis etwa
30 ms später. Die tiefen Saiten dominieren: Eine Tonhöhe ist erst nach etwa zwei Schwingungen
bestimmbar, und bei 58 Hz dauert eine Schwingung 17 ms.

Der **Audio-Harmonizer** hat seine eigene Latenz: Er arbeitet periodensynchron und muss eine halbe
Periode vorausschauen (Kapitel 5.6), also unter 2 ms in hohen Lagen, 7 bis 12 ms auf der tiefsten
Saite; mit Ensemble-Entkopplung kommen die Stimmen bewusst 8 bis 22 ms später.

::: warum
**Warum gibt es überhaupt einstellbare Ansprache-Stufen?** Weil sich Latenz und Sicherheit bei der
Tonhöhenerkennung grundsätzlich gegenseitig ausschließen: Mehr bestätigte Hops und ein längeres
Fenster filtern Kratzer, Oktavfehler und Nachklang, kosten aber Zeit. Ein Solist, der schnelle
Läufe auf den hohen Saiten spielt, braucht „Schnell“; wer langsame Melodien auf den tiefen Saiten
spielt und Fehltöne in einem Streicher-Pad hört, nimmt „Sicher“ oder „Ganz sicher“. Das Werks-Preset
„Lowest Latenz“ (1.5) stellt alles auf das Minimum.
:::

## Die Arbeitslast im Audio-Thread

Die wichtigsten Kostenträger pro Hop (64 Samples bei 48 kHz):

| Teil | Kosten | Bemerkung |
|---|---|---|
| Vorverarbeitung | Zwei Tiefpässe und ein Hochpass pro Sample sowie bis zu drei zuschaltbare Frequenzfilter | vernachlässigbar |
| PitchDetector | NSDF über das Fenster für alle Lags zwischen kürzester und längster Periode | der größte Posten; seit 2.2 durch blockweise gespeicherte Korrelationen ¼ der früheren Kosten bei B♭1; Skalarprodukt mit SSE2/NEON |
| NoteTracker, OutputStage | einige hundert Vergleiche | vernachlässigbar |
| BleedGuard | ~20 Operationen pro Sample, nur „scharf“ (eine leere Saite klingt) | zweiter Detector auf dem Kammfilter-Signal; 2.4: während der Maske ohne klaren Ton jeden 4. Hop eine FFT mit 2048 Punkten. Kostentest: 26 µs pro Hop aus, 33 µs an |
| AutoScale (2.4) | ~5 µs pro Note, nur an Notenanfängen und Phrasenenden | nur mit Akkordquelle Auto-Scale |
| Intonation (2.4) | < 0,1 µs pro Hop | läuft bei eingeschalteter Erkennung immer, auch bei ausgeblendeter Anzeige |
| StringToneEstimator (2.4) | ein Fenster (Hann, Goertzel für 8 Teiltöne, Hochpass) alle 20 ms, solange ein Ton klingt; Kostentest 0,14 % der Echtzeit | bei aktiver Audioausgabe, sonst nur das Kopieren jedes Samples in seinen Ring |
| PiezoEq (2.4) | 3 Biquads pro Sample, neue Koeffizienten beim Gleiten alle 32 Samples | Im Audioweg. Bei 0 dB auf allen Bändern wird das Signal kopiert. |
| SoloFreeze (3.1) | Ringspeicher und zwei Schleifenpuffer werden bei `prepare` angelegt | Auf Solo Wet. Die Suche nach einem passenden Schleifenübergang erfolgt bei der Übernahme eines Tons. |
| Harmonizer | pro Stimme ein Grain-Mix mit 8-Tap-Sinc-Interpolation, Ensemble, Limiter | bis zu 10 Stimmen; die Performance-Ansicht zeigt seinen Anteil |

Im Leerlauf (kein Ton) entfällt der Detector fast ganz (`kIdleSkipDb`). Die Performance-Ansicht
(2.2) zeigt die Last des Callbacks, der Engine und des Harmonizers getrennt; die Tests in
`tests/test_perf22.h` prüfen, dass die gespeicherten Blockkorrelationen genau dieselbe Erkennung
liefern wie die direkte Rechnung und dass eine Note nach übersprungener Analyse genauso schnell
erkannt wird.
