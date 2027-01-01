## Audio-Harmonizer: `Harmonizer` {#harmonizer}

Seit 1.5 können die Harmoniestimmen, die als MIDI hinausgehen, auch **mit dem eigenen Klang der
Geige** erklingen: `core/Harmonizer.h/.cpp` (rund 1500 Zeilen) verschiebt die Tonhöhe des
eingehenden Signals, eine Kopie pro Stimme, und mischt die Kopien (und, wenn nicht anders gewünscht,
die Geige selbst) zu einem Stereo-Ausgang. 2.0 hat ihn neu geschrieben (Formant- und
High-Cut-Kurven, Drop Voicing, Ensemble), 2.2 und 2.3 haben vor allem Knackser beseitigt.

### Das Verfahren: TD-PSOLA mit Formant-Steuerung

Die Geige spielt einen Ton nach dem anderen, und die Engine kennt seine Periode bereits. Deshalb
arbeitet die Verschiebung auf einzelnen Perioden statt auf dem Spektrum des ganzen Signals
(pitch-synchronous overlap-add, TD-PSOLA):

```{=html}
<figure>
<svg viewBox="0 0 680 240" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="9.5">
  <text x="10" y="18" font-weight="700">Eingang (Periode T, Marken im Abstand T)</text>
  <path d="M10,60 C 25,30 35,30 45,60 C 55,85 65,85 75,60 C 90,30 100,30 110,60 C 120,85 130,85 140,60 C 155,30 165,30 175,60 C 185,85 195,85 205,60 C 220,30 230,30 240,60 C 250,85 260,85 270,60 C 285,30 295,30 305,60 C 315,85 325,85 335,60" fill="none" stroke="#1f2125" stroke-width="1.3"/>
  <g stroke="#d2224a" stroke-width="1.2"><line x1="45" y1="28" x2="45" y2="92"/><line x1="110" y1="28" x2="110" y2="92"/><line x1="175" y1="28" x2="175" y2="92"/><line x1="240" y1="28" x2="240" y2="92"/><line x1="305" y1="28" x2="305" y2="92"/></g>
  <text x="175" y="104" text-anchor="middle" fill="#d2224a">Marken (Phasenraster, an die Welle angepasst)</text>
  <path d="M 45 158 C 80 158, 90 116, 110 116 C 130 116, 140 158, 175 158" fill="#d2224a" fill-opacity="0.08" stroke="#d2224a"/>
  <text x="110" y="172" text-anchor="middle">Grain: 2 Perioden, Hann-Fenster</text>
  <text x="390" y="18" font-weight="700">Ausgang (Grains im Abstand T / r)</text>
  <g fill="#22b07c" fill-opacity="0.10" stroke="#22b07c">
  <path d="M 390 90 C 420 90, 430 45, 445 45 C 460 45, 470 90, 500 90"/>
  <path d="M 433 90 C 463 90, 473 45, 488 45 C 503 45, 513 90, 543 90"/>
  <path d="M 476 90 C 506 90, 516 45, 531 45 C 546 45, 556 90, 586 90"/>
  <path d="M 519 90 C 549 90, 559 45, 574 45 C 589 45, 599 90, 629 90"/>
  </g>
  <text x="510" y="108" text-anchor="middle" fill="#22b07c">engerer Abstand → höherer Ton (hier r ≈ 1,5)</text>
  <text x="10" y="192" font-weight="600">Formant:</text>
  <text x="70" y="192">Grain unverändert lesen (f = 1) → Körperresonanz bleibt, nur die Tonhöhe ändert sich (klassisches PSOLA)</text>
  <text x="70" y="208">Grain mit Faktor f = r lesen → reines Resampling (Cello-Effekt eine Oktave tiefer)</text>
  <text x="70" y="224">dazwischen: f = r^(1 − bodyKeep), bodyKeep aus der Formant-Kurve an der Zieltonhöhe der Stimme</text>
</svg>
<figcaption><b>Abbildung 5.3</b> – TD-PSOLA: Grains von zwei Perioden um die Marken des Eingangs werden im Abstand der neuen Periode wieder addiert. Wie schnell ein Grain gelesen wird, verschiebt die Resonanz des Korpus – die Formant-Steuerung kostet nichts extra.</figcaption>
</figure>
```

- Jede Stimme besteht aus kurzen **Grains** des Eingangs, je zwei Perioden lang, mit Hann-Fenster,
  zentriert auf eine **Marke** der Wellenform.
- Die Grains werden im Abstand einer *Ausgangs*periode (Eingangsperiode / Tonhöhenverhältnis r)
  platziert: das setzt die neue Tonhöhe, r = 2^(Halbtöne/12).
- Was in einem Grain steht – die Form einer Periode, also die Korpusresonanz – bleibt erhalten.
  Liest man ein Grain schneller oder langsamer (Resampling-Faktor f), verschiebt sich die Resonanz um
  f: **f = r^(1 − bodyKeep)**. f = 1 hält den Korpus fest, f = r ist reines Resampling.
- **Interpolation:** gefensterter Sinc mit 8 Taps und 1024 Teilphasen (Phasenfehler unter −60 dB
  bis 10 kHz), Kaiser-Fenster β = 6. Für Grains, die schneller als Echtzeit gelesen werden (f > 1),
  gibt es eigene Kerne mit tieferer Grenzfrequenz (7 Tabellen), sonst würde alles über fs/(2f) in
  den Hörbereich zurückfalten.
- **Marken:** Eine gestrichene Saite hat keine stimmlippenartigen Pulse. Die Marken sind deshalb ein
  Phasenraster im Abstand einer Periode: Jede neue Marke wird eine Periode nach der letzten gesetzt
  und dorthin verschoben, wo die Welle am besten mit der Periode um die letzte Marke korreliert. Das
  Raster bleibt an die Welle gekoppelt, auch wenn die Periodenschätzung etwas danebenliegt.
- **Latenz:** Stimmen dürfen vorhergesagte Rasterpunkte jenseits der letzten verfeinerten Marke
  nutzen, ein Grain kann also beginnen, sobald sein erstes Sample existiert. Im Mittel liegen die
  Stimmen eine halbe Periode hinter dem Eingang: unter 2 ms in hohen Lagen, 7 bis 12 ms auf der
  tiefsten Saite (README).

::: warum
**Warum TD-PSOLA und kein Phase-Vocoder oder FFT-Pitch-Shifter?** Der Kopf von `Harmonizer.h`
nennt zwei Gründe: Die Verzögerung bleibt bei etwa zwei Perioden (ein FFT-Verfahren braucht einen
Rahmen von 20–90 ms für gute Frequenzauflösung bei tiefen Tönen), und die Resonanz des Korpus bleibt
stehen, während sich die Tonhöhe bewegt – die Stimmen klingen nach Geige, nicht nach
„Micky Maus“. Voraussetzung ist ein einstimmiges Signal mit bekannter Periode, und genau das liefert
die Erkennung ohnehin. Gleichzeitige Töne auf mehreren Saiten können die
Periodenschätzung stören. Spiele die Melodie einstimmig und wähle die Begleitstimmen
unter **05 Akkorde**.
:::

### Kurven über der Tonhöhe (2.0, `core/Curve.h`)

Unter **06 Effekte → 01 Audio-Harmonizer** öffnest du die Kurven über der
gespielten Tonhöhe (MIDI 34 bis 88) einzeln im Kurveneditor (`app/CurveEditor.*`).
Jede Kurve hat einen eigenen Schalter. Ausschalten erhält alle Stützpunkte.

| Kurve | Bereich | Wirkung |
|---|---|---|
| `formantCurve` | 0 … 1 | Anteil der Korpusresonanz, den die Stimmen behalten (1: bleibt, wo sie ist) |
| `hiCutCurve` | 1 … 16 kHz | Grenzfrequenz eines Tiefpasses (12 dB/Oktave) für die verschobenen Stimmen und bei entsprechender Zuweisung für Solo Wet |
| `harmonyLevelCurve` | −24 … +12 dB | Pegel der Stimmen zusätzlich zu `harmonyGainDb` |

Eine Kurve hat bis zu 12 Punkte und wird monoton kubisch interpoliert (Fritsch–Butland): keine
Überschwinger zwischen den Punkten, eine monoton steigende Punktfolge ergibt eine monoton steigende
Kurve. Seit 2.2 liest jede Stimme Formant und High-Cut an *ihrer eigenen Zieltonhöhe*, geglättet
über etwa 25 ms. Eine Stimme auf dem gespielten Ton selbst wird weder verschoben noch gefiltert.

::: warum
**Warum Kurven?** Eine Oktave unter einem hohen Ton soll nach Bratsche klingen (Formant halb
mitgehen), eine Oktave unter der G-Saite nach Cello (Formant eher stehen lassen), und die Piezo-Höhen
stören bei tiefen Stimmen mehr als bei hohen. Ein einzelner Wert ist für den ganzen Tonumfang einer
7-saitigen Geige immer an einem Ende falsch.
:::

### Drop Voicing, Ensemble, Stereo, Limiter

- **Drop Voicing** (`dropVoicing`, an): In Akkorden mit drei oder mehr Tönen (Geige und mindestens
  zwei Stimmen), deren Grundton A4 oder höher ist (`kDropFromNote = 69`), erklingt die höchste
  Stimme über der Geige eine Oktave tiefer – ein Bratschen- oder Celloregister unter der Melodie
  statt eines Clusters hoch darüber. Nicht, wenn sie auf der Geige selbst oder einer anderen Stimme
  landen würde (`Engine::applyDropVoicing`). Nur im Audio-Harmonizer; MIDI bleibt, wie das Voicing es
  sagt.
- **Ensemble-Entkopplung** (`ensemble`, 0…1): Die Stimmen sind der Klang der Geige selbst; exakt
  gleichzeitig gespielt bilden sie mit ihr und untereinander Kammfilter. Deshalb kommt jede Stimme
  etwas später (ungerade Stimmen 8–12 ms, gerade 16–22 ms, über eine Verzögerungsleitung *nach* den
  Grains, damit sie nie die vorige Note liest) und ist mit einem langsamen Sinus um 4–6 Cent bei
  0,2–0,5 Hz verstimmt; die Werte werden für jeden neuen Akkord neu gezogen.
- **Stereo-Breite** (`stereoSpread`, 0,35 = ±35 %): Die Stimmen werden links und rechts verteilt.
- **Vibrato-Kopplung** (`vibratoCoupling`, 0…1): wie viel vom Vibrato des Spielers die Stimmen
  mitmachen.
- **Limiter:** Die nasse Summe läuft durch einen weichen Limiter, der alles unter etwa −3 dBFS
  unberührt lässt (Knie 0,708, Decke 0,98, Release 80 ms). Der getrimmte Eingang, die nasse Summe
  und der Ausgang schalten die Clip-Anzeige (`Meter::harmonyClip`).
- **Phasenschutz** · Bei **Audio → Solo + Akkorde** führt der Akkordkanal den
  gespielten Ton mit (`Frame::root`). Gleichzeitig wird der separate Soloweg
  stumm. Bei **Nur Akkorde** kannst du die Geige über **Audio Solo** abhören.

### Akkordwechsel, Schleifen und Freeze

- **Melodie bewegt sich:** Die neuen Stimmen beginnen in einer neuen **Schicht** (bis zu 6,
  `kLayers`), die alten blenden in 10 ms aus.
- **Nur der Akkord bewegt sich** (externe Chords, `Frame::revoice`): Dieselbe Zahl Stimmen gleitet
  an ihren Platz – jede nimmt ihr neues Intervall mit ihrem nächsten Grain, ein gefensterter Schritt
  ohne Klick. Eine andere Stimmenzahl blendet in 10 ms über; nachklingende Akkorde enden in 30 ms.
- **Neuer Anschlag auf demselben Ton** (`Frame::attack`): Stimmen neu, in einer neuen Schicht.
- **Tonende** beendet die Stimmen und den mitgeführten Grundton in 5 ms. Die kurze Rampe
  dient als Knackschutz. Eine gespielte Note wird dafür weder aufgezeichnet noch wiederholt.
  Nur die expliziten Effekte können nach dem Strich weiterklingen.
- **Chord Freeze** übernimmt einen stabilen Abschnitt der jüngsten Perioden. Die
  Leseköpfe wechseln an zufälligen Punkten die Richtung, sodass das Vibrato natürlich
  weiterläuft. Eine Überblendung von 60 ms begleitet Beginn, Ende und einen neuen
  Step-Akkord (`Frame::refreeze`, `trackPeriod`).

### Die Knackser von 2.2 und ihre Ursache (2.3)

Die meisten Knackser in 2.2.0 kamen nicht aus dem Harmonizer, sondern aus der **Tonhöhe, mit der die
Engine ihn fütterte**: Während der Tracker einen Sprung zurückhielt (Oktav-Wächter, Sprung-Wächter),
bekam der Harmonizer die rohe Schätzung, die zwischen Oktaven flackerte, und begann für jeden
falschen Hop eine neue Schicht. 2.3 hat dafür zwei Wächter in `core/AudioGuards.h`:

- **`AudioPitchGuard`** übernimmt seit 2.6 die Korrektur zur stabilisierten MIDI-Tonhöhe.
  Bei einem geschützten Sprung hält er den letzten Wert. Die Stimmen blenden aus.
  Für laufende Korrekturen gilt eine zusätzliche Glättung von 5 bis 25 ms.
- **`CertainGate`** für „Ganz sicher“ (siehe 5.3): `Frame::mute` beendet die Stimmen in 5 ms, sie
  kommen über 15 ms zurück.

Ergebnis laut CHANGELOG 2.3: Knackser in den Einmess-Aufnahmen 317 → 30 (mit Grundton in Harmonien)
und 476 → 103 (ohne); starke Pegelsprünge beim Saitenwechsel 69 → 16.

### Tonhöhen-Glättung (2.3)

`harmonyPitchSmoothing` (0…1) beruhigt die Tonhöhenkorrektur der Stimmen mit einem gleitenden
Mittel bis 150 ms (`kPitchSmoothMaxMs`). Das Vibrato der Geige bleibt hörbar (die Stimmen folgen
der Geige), aber kleine Korrekturen der Intonation schwanken weniger. Neue Töne, ein neuer Strich
oder eine Abweichung von einem Halbton setzen die Glättung sofort zurück. Weitere Konstanten in
`Engine::updateHarmonizerFrame` steuern, wie die Stimmen einem Rutscher folgen (`kSlideSemis 0.5`,
`kSlideMs 60`, Plateau-Erkennung `kPlateauBand 0.15`/`kPlateauMs 50`, Vibrato bis 0,6 Halbtöne).

### Pegel und Routing

Der Harmonizer hat einen eigenen Eingangstrim (`harmonyTrimDb`, −24…+12 dB), denn die Verstärkung
der Erkennung (`inputGainDb`) erreicht ihn nicht. Den Ausgang wählt die App (`app/OutputRouting.*`,
2.1): Ausgabegerät und Kanalpaar (Out 1/2, 3/4, …) des Harmonizers sind App-weit gespeichert; ein
nicht angeschlossenes Gerät wird benutzt, sobald es wieder da ist.

**Piezo-EQ** · `Engine::renderVoices` führt das Rohsignal in Abschnitten von bis
zu 512 Samples durch den lagenabhängigen Piezo-EQ (`core/PiezoEq.*`). Diese Kopie
geht an den Harmonizer. Die Erkennung und der Ausgang Solo Dry umgehen den
Piezo-EQ. Die Klangkorrektur folgt dem String-Brightness-Index des
`StringToneEstimator` – eine Glocke 2,8…4,2 kHz bis −9 dB, ein High-Shelf ab 6,5 kHz bis −6 dB und
eine Präsenz 1,8…2,8 kHz für die tiefen Saiten. Bei aktiver Audioausgabe berechnet die Engine diese
Korrektur. Mit 0 % Höhenzähmung und 0 dB zusätzlicher Präsenz auf den tiefen Saiten
bleibt der Klang unverändert. Einzelheiten in Kapitel 8.3.

### Krächz-Filter vor den Stimmen (2.6)

`Engine::renderVoices` übergibt bei eingeschaltetem Krächzfilter eine Kopie des
Signals an `ArtifactGate`. Die Filterung gilt für die bearbeiteten Audiostimmen.
Periodizität, spektrale Flachheit zwischen 1,5 und 6 kHz und die Stabilität des Grundtons
ergeben einen gemeinsamen Wert von 0 bis 1. Hält der Sprungschutz eine unsichere Tonhöhe
zurück, sinkt der Wert. Unter der Schwelle fährt der Filter die Dämpfung weich hoch.
Die maximale Absenkung beträgt 24 dB, die Zeitkonstanten liegen bei 3 und 60 ms.
Dazu kommt ein Tiefpass mit beweglicher Grenzfrequenz zwischen 2,8 und 6 kHz. Die
zuschaltbare Rumpelsperre setzt bei 92 % der tiefsten Saitenfrequenz an. Der Regler
**Stärke** begrenzt die Dämpfung. Unter **03 Filter** steht die aktuelle Dämpfung
in Prozent. MIDI und Solo Dry umgehen diese Stufe.

### Diffuser Hall und Crazy-Grains im Signalweg von 2.7

Dieser Abschnitt beschreibt die frühere Verschaltung für ältere Presets.
Die heutige Bedienung steht unter [06 Effekte](#effekte31). Die Audioziele
`fxAudioSolo` und `fxAudioHarmony` speisen gemeinsam `HarmonyEffects` vor dem Limiter.
Bei beiden Zielen zusammen zählt der Live-Grundton nur einmal. Das Solo kommt aus dem
Eingang des Direktwegs vor dem Krächz-Filter. Bei ausgeschaltetem Audio-Harmonizer ist
nur der Solo-Effekt zu hören. Der Direktton kommt ausschließlich über das Monitoring.
Die MIDI-Ziele `fxMidiSolo` und `fxMidiHarmony` steuern Zusatznoten und den Hallanteil
(CC 91) im getrennten MIDI-Pfad. Alle vier Ziele gehören zum Sound-Preset.

Der frühere gemeinsame Offset wirkt zwischen 0 und −50 % auf die Amplitude der Begleitung.
Der Harmonizer unterscheidet auch bei Freeze zwischen der gespielten Note und den
verschobenen Stimmen. Zur Pegelmessung des Limiters dienen der volle Akkord vor dem
Offset und das tatsächliche Signal nach den Effekten. Auf diese Weise gleicht der
Limiter die Absenkung bei lauten Akkorden nicht wieder aus.

- Im **Raum** speisen Tiefensperre und Vorverzögerung vier Allpässe pro Seite. Sie verteilen
  kurze Impulse vor dem Rückkopplungsnetz. Dessen acht unterschiedlich lange Leitungen
  tauschen ihre Signale über eine orthogonale Householder-Matrix aus. Jede Leitung hat einen
  eigenen Tiefpass. Die Rückkopplung richtet sich nach Leitungslänge und Nachhallzeit
  (RT60). Langsame, voneinander unabhängige Änderungen der Laufzeiten mildern stehende
  Resonanzen. Ducking senkt den Rückweg bei lauten Strichen ab.
- Für die **Partikel** greifen maximal 24 Leseköpfe auf die jüngsten 3,5 Sekunden der Stimmen zu.
  Für Aufwärtsverschiebungen gibt es eine bandbegrenzte Kopie. Microloop überblendet beim
  Wiederholen die Ränder desselben Ausschnitts. Grains nutzt Hann-Fenster, Granular variiert
  zusätzlich Dauer, Position und Abstände. Multidelay staffelt vier leicht verstimmte
  Abgriffe. Spiegel liest rückwärts und kombiniert die Partikel mit einer bewegten Oktave.
  Nur Oktavsprünge erhält die Tonklassen des aufgenommenen Akkords. Es findet keine
  nachträgliche Umstimmung alter Partikel bei einer Modulation statt.
- Bei der **Mischung** folgen die Pegel der Quadratwurzel des jeweiligen Mischanteils.
  Die Rückkopplung der Partikel bleibt unter Eins. Der Pegelausgleich für dichte Wolken
  erfolgt erst danach. Space speist denselben Raum wie die Harmoniestimmen und kann ihn
  unabhängig vom Hall-Schalter ansteuern.
- Bis **30 % Space** entspricht der Send dem früheren Bereich von 0 bis 100 %.
  Darüber verlängert `Cloud` die Fenster. Die Leseköpfe überlappen stärker. Ab 50 %
  durchläuft das gesamte Partikelsignal sechs zusätzliche Allpässe pro Seite, zwei
  gegenläufig modulierte Verzögerungen und einen zweistufigen Tiefpass. Die
  Grenzfrequenz sinkt mit wachsendem Raum von 5,7 auf 2,1 kHz.
- **Ducking der Partikel** folgt dem tatsächlichen Geigensignal mit rund 12 ms beim
  Einsetzen und 140 ms in der Pause. Es senkt die Partikel und ihren Hall-Send ab.
  Rückkopplung und Speicher bleiben erhalten, auch bei gehaltenem Akkord.

Die Puffer entstehen in `prepare`. Ein Zurücksetzen verwirft den gespeicherten Inhalt
über die gültige Länge. Sobald beide Effekte ausgeblendet sind, entfällt ihre Verarbeitung.

## Leersaiten-Dämpfung: `BleedGuard` {#bleedguard}

Die Leersaiten-Dämpfung (2.3, `core/BleedGuard.h/.cpp`, Schalter `bleedSuppression` im
Geigen-Preset) löst ein typisches Problem des einen Piezos: Eine eben gespielte **leere Saite klingt
weiter**, während auf einer anderen Saite ein neuer Ton beginnt (etwa leere A-Saite, dann Fis auf der
E-Saite). Der Detector hört dann eine Mischung und meldet einen falschen Zwischenton (Fis4, D3) oder
den neuen Ton verspätet.

**Ablauf:**

1. **Scharf schalten:** Spielt der Tracker eine Note auf einer leeren Saite (±0,35 Halbtöne) für
   8 Hops, merkt sich der BleedGuard diese Saite und ihre exakte Periode.
2. **Kammfilter:** Ab dann läuft das Analysesignal zusätzlich durch einen Kammfilter
   d[n] = y[n] − y[n − P] mit der Periode P der leeren Saite (Lagrange-Interpolation 3. Ordnung für
   den Bruchteil). Er löscht den Grundton der leeren Saite und alle ihre Obertöne. Das Ergebnis füllt die Historie
   eines **zweiten PitchDetectors** (`follow`: gleicher Bereich, gleiches Fenster); analysiert wird
   es nur während der Maske.
3. **Maskieren** (`decide`): Steigt der Rest (die Energie des gefilterten Signals) um 6 dB in
   40 ms, 2 dB mehr als das Ganze, liegt er über der Out-Schwelle und bei mindestens 10 % der
   Energie, während die leere Saite noch 5 % ausmacht, beginnt eine neue Note auf einer anderen
   Tonhöhe. Der Anteil der leeren Saite wird aus ihrem Pegel geschätzt, als der Tracker sie spielte,
   und fällt dabei höchstens mit 8 dB/s.
4. **Ersetzen:** Während der Maske ersetzt die Schätzung des zweiten Detectors die normale, wenn
   sie Klarheit ≥ 0,8 hat, 3 Hops auf ihrer Note bleibt, nicht auf der leeren Saite liegt (kein
   Vielfaches oder Bruchteil von P), der Rest ein Viertel der Energie ausmacht (die Hälfte, wenn die
   neue Note selbst eine leere Saite ist, die mitklingen könnte) und das Ganze nicht gerade 3 dB unter
   sein jüngstes Maximum fällt (ein endender Strich).
5. **Neuer Strich auf der leeren Saite** wird nie unterdrückt: Steigt das ganze Signal um 6 dB in
   40 ms, und zwar 4 dB mehr als der Rest, ist die leere Saite selbst neu angestrichen worden; die
   Maske endet sofort und bleibt 60 ms aus.
6. **Ende:** Die Maske endet, wenn der Rest 8 Hops lang unter der Out-Schwelle oder unter 10 % der
   Energie liegt oder der Anteil der leeren Saite unter 1 %. Der Wächter wird entschärft, wenn die
   Saite verklungen ist (0,3 %) und eine andere Note gespielt wird, und wechselt zu einer anderen
   leeren Saite, wenn diese gespielt wird.

### Vorrang für den neuen Bogenansatz ab 2.7

Bei aktiver Leersaiten-Dämpfung prüft `BleedGuard::analyse` die ersten 80 ms nach dem
Anstieg zunächst am gefilterten Signal. In `PitchDetector::analyse` zählen nur Perioden,
deren beide Vergleichsfenster vollständig nach dem Anstieg liegen. Die bisherige Tonhöhe
gibt in dieser Suche keinen Kandidaten vor. Zwei aufeinanderfolgende Messungen müssen
innerhalb von 1,8 % übereinstimmen, mindestens 0,88 Klarheit erreichen und frei von
Oktavzweifeln sein. Eine andere leere Saite braucht mindestens die Hälfte der Energie.

Erfüllt der neue Ton diese Bedingungen, übernimmt der Tracker ihn direkt. Solange die
gefilterte Messung stabil bleibt, darf sie ihn auch nach den ersten 80 ms weiterführen.
Bei Zweifeln übernehmen die reguläre Suche und die bisherige Gegenprobe. Die Anzeige,
MIDI und der Audio-Harmonizer nutzen das Ergebnis derselben Analyse. Bei ausgeschalteter
Dämpfung läuft nur der bisherige Hauptdetektor.

::: warum
**Warum ein Kammfilter und nicht einfach „leere Saiten ignorieren“?** Weil die leere Saite oft
*richtig* ist: Sie ist eine gespielte Note. Ignorieren hieße, sie nie spielen zu können. Der
BleedGuard greift nur ein, wenn die leere Saite *vorher* gespielt wurde und *jetzt* etwas Neues
dazukommt. Ein Kammfilter mit der exakten Periode löscht genau diese Saite samt Obertönen und lässt
alles andere (fast) durch – deshalb kann der zweite Detector den neuen Ton finden, während die
leere Saite noch lauter ist als er.
:::

### Erweiterungen in 2.4

Version 2.4 behält diesen Ablauf und erweitert ihn (ausführlich in Kapitel 8.2):

- **Eingemessene Saiten:** Mit gemessener Frequenz (`stringCal`, seit 2.4 vom Einmessen gefüllt)
  schaltet der Wächter nur innerhalb ±15 Cent davon scharf; ohne Messung bleibt es bei ±0,35
  Halbtönen um die Nennstimmung (Schritt 1).
- **Stärke** (`bleedStrength`, Werk 75 %): Der Kammfilter wird zu d[n] = y[n] − g · y[n − P] mit
  40 dB × Stärke Dämpfung; der Rest-Anteil für den Ersatz (Schritt 4) skaliert mit (75 % = ein
  Viertel wie oben). 0 % maskiert nichts.
- **Abklingfenster** (`bleedWindowMs`, Werk 900 ms): So lange nach dem Verlassen der leeren Saite
  gilt sie als bekannte Störfrequenz und läuft die Summenfrequenz-Suche, mit gemessenen
  Ausklingzeiten pro Saite skaliert (0,5×…2×). Kammfilter und Ersatz laufen wie oben weiter, bis
  die Saite verklungen ist (Schritt 6); das Fenster entschärft den Wächter nicht.
- **Re-Trigger** (`bleedRetrigger`): Die Schwellen von Schritt 5 sind wählbar, Niedrig 9/6 dB,
  Mittel 6/4 dB (wie oben), Hoch 4/2,5 dB.
- **Summenfrequenz:** Findet der zweite Detector innerhalb des Abklingfensters keinen klaren Ton,
  sucht eine FFT (2048 Punkte, `core/Fft.h`) jeden 4. Hop im Kammfilter-Signal nach f_sum und
  prüft f_target = f_sum − f_open.
  Ersetzt wird nur, wenn das Kammfilter-Signal bei f_target periodisch ist; auf echten Daten
  geschieht das praktisch nie.
- **Protokoll:** vier Werte pro Hop für die Diagnose-Aufnahme (Kapitel 5.13).

## Solo und Akkorde im Effektweg {#effektwege}

Seit 3.0 stellt `Engine::mixBuses` vier getrennte Stereopaare bereit. Unter
**Einstellungen → Audio** legst du fest, welche davon das Interface ausgibt.
Ein Effekt kann nur eine der beiden Spuren oder beide bearbeiten.

| Ausgang | Abgriff |
|---|---|
| Solo Dry | Das Eingangssignal der Geige mit Eingangsverstärkung. Es bleibt auch bei Solo Freeze live. |
| Solo Wet | Solosignal nach der Klangformung, dem möglichen Solo Freeze und den zugewiesenen Effekten. |
| Akkorde Dry | Der erzeugte Akkord einschließlich des Mischanteils von Platz 01, vor den übrigen Effektplätzen. |
| Akkorde Wet | Der Akkord nach den ihm zugewiesenen Effekten. |

`FxRack` verarbeitet Solo und Akkorde mit eigenen Puffern. Die vier frei belegbaren
Plätze 02 bis 05 wirken nacheinander. Für die normale Stereosumme führt die Engine
die beiden Wet-Signale zusammen und begrenzt gemeinsame Spitzen. Die einzelnen
Ausgänge bleiben für die getrennte Mischung verfügbar.

Bei **Audio → Solo + Akkorde** schließt der Phasenschutz zusätzlich den
Effektrückweg von Solo. So kann etwa das Echo eines Delays nach dem Umschalten
keine zweite Kopie der Geige auf den Ausgang legen. Die Einstellungen der
Effekte bleiben dabei erhalten.
