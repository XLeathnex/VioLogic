## Noten-Verfolgung: `NoteTracker` {#notetracker}

Der NoteTracker (`core/NoteTracker.h/.cpp`, rund 1300 Zeilen) ist das Herz der geigenspezifischen
Logik. Er bekommt pro Hop eine `NoteTracker::Input` (Tonhöhe als gebrochene MIDI-Note, Klarheit,
`hintClarity`, `hintFundamentalDb`, `octaveDoubt`, Pegel, Bogen-Cue) und erzeugt daraus Note-on,
Note-off, Pitch Bend und Dynamik-Controller. Sein Kopfkommentar fasst die Aufgabe zusammen:

- ein **Fingerwechsel** unter einem Bogen ist ein plötzlicher Tonhöhensprung → neue Note (legato),
- ein **Rutschen** auf der Saite ist eine stetige Änderung → Pitch Bend,
- ein **neuer Bogenstrich** auf derselben Tonhöhe (Pegel fällt, steigt wieder) → neue Note,
- **Vibrato** wird übertragen, herausgefiltert oder ignoriert (drei Bend-Modi),
- die **Bogenlautstärke** wird laufend als Controller gesendet (CC11, CC1 oder CC2),
- die **Anschlagstärke** kann zeigen, wie die Note begann (gezupft oder gestrichen).

```{=html}
<figure>
<svg viewBox="0 0 680 290" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="10">
  <defs><marker id="pf6" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#47494e"/></marker></defs>
  <rect x="20" y="110" width="110" height="56" rx="28" fill="#f4f5f7" stroke="#47494e" stroke-width="1.4"/>
  <text x="75" y="134" text-anchor="middle" font-weight="700">Ruhe</text><text x="75" y="149" text-anchor="middle" font-size="8.5">processIdle</text>
  <rect x="190" y="110" width="130" height="56" rx="8" fill="#fff" stroke="#9aa0a8" stroke-width="1.4"/>
  <text x="255" y="130" text-anchor="middle" font-weight="700">Einsatz prüfen</text><text x="255" y="144" text-anchor="middle" font-size="8.5">n Hops klar und stabil,</text><text x="255" y="156" text-anchor="middle" font-size="8.5">Oktav-Wächter, Nachklang</text>
  <rect x="390" y="90" width="270" height="180" rx="10" fill="#fff" stroke="#d2224a" stroke-width="1.6"/>
  <text x="525" y="108" text-anchor="middle" font-weight="700" fill="#d2224a">Note aktiv (processActive)</text>
  <rect x="402" y="118" width="120" height="40" rx="5" fill="#f4f5f7" stroke="#9aa0a8"/><text x="462" y="135" text-anchor="middle" font-weight="600">Tonhöhe folgen</text><text x="462" y="149" text-anchor="middle" font-size="8.5">Bend, Vibrato-Modus</text>
  <rect x="530" y="118" width="120" height="40" rx="5" fill="#f4f5f7" stroke="#9aa0a8"/><text x="590" y="135" text-anchor="middle" font-weight="600">Übergang</text><text x="590" y="149" text-anchor="middle" font-size="8.5">Sprung? warten, prüfen</text>
  <rect x="402" y="166" width="120" height="40" rx="5" fill="#f4f5f7" stroke="#9aa0a8"/><text x="462" y="183" text-anchor="middle" font-weight="600">Neuer Strich</text><text x="462" y="197" text-anchor="middle" font-size="8.5">Einbruch + Anstieg</text>
  <rect x="530" y="166" width="120" height="40" rx="5" fill="#f4f5f7" stroke="#9aa0a8"/><text x="590" y="183" text-anchor="middle" font-weight="600">Brücke</text><text x="590" y="197" text-anchor="middle" font-size="8.5">ohne Tonhöhe ≤ 30 ms</text>
  <rect x="402" y="214" width="248" height="44" rx="5" fill="#f4f5f7" stroke="#9aa0a8"/><text x="526" y="232" text-anchor="middle" font-weight="600">Ausklingen (ringing, 2.3.1)</text><text x="526" y="247" text-anchor="middle" font-size="8.5">unter In, fällt: Tonhöhe halten, Oberton-Kippen ignorieren</text>
  <line x1="130" y1="138" x2="188" y2="138" stroke="#47494e" marker-end="url(#pf6)"/><text x="159" y="130" text-anchor="middle" font-size="8.5">Pegel ≥ In</text>
  <line x1="320" y1="138" x2="388" y2="138" stroke="#47494e" marker-end="url(#pf6)"/><text x="354" y="130" text-anchor="middle" font-size="8.5">Note-on</text>
  <path d="M 255 110 C 255 70, 75 70, 75 108" fill="none" stroke="#47494e" marker-end="url(#pf6)"/><text x="165" y="68" text-anchor="middle" font-size="8.5">verworfen (unklar, Nachklang)</text>
  <path d="M 390 240 C 220 260, 90 240, 75 168" fill="none" stroke="#47494e" marker-end="url(#pf6)"/><text x="230" y="268" text-anchor="middle" font-size="8.5">Note-off: unter Out, Stille, Hauptschalter, C3</text>
  <path d="M 522 128 L 528 128" stroke="#47494e" marker-end="url(#pf6)"/>
  <path d="M 590 118 C 590 80, 462 80, 462 116" fill="none" stroke="#47494e" marker-end="url(#pf6)"/><text x="526" y="76" text-anchor="middle" font-size="8.5">neue Note (legato) oder zurück</text>
</svg>
<figcaption><b>Abbildung 5.2</b> – Zustände des NoteTrackers (vereinfacht). Alle Übergänge werden einmal pro Hop geprüft.</figcaption>
</figure>
```

### Die Ansprache-Stufen

Fast alle Wartezeiten und Klarheitsschwellen hängen an der Ansprache (`Settings::response`).
`NoteTracker::applySettings` rechnet sie in Hops um:

| Größe | Schnell | Normal | Sicher | Ganz sicher (2.3) |
|---|---|---|---|---|
| Bestätigungs-Hops für einen Einsatz | 2 | 3 | 5 | 8 |
| Mindestklarheit am Einsatz (`onsetClarity`) | 0,75 | 0,80 | 0,86 | 0,90 |
| Hops stabile Tonhöhe für einen Wechsel | 2 | 2 | 3 | 6 |
| Haltezeit ohne Tonhöhe, in Perioden (`holdPeriods`) | 0,60 | 1,15 | 1,50 | 2,0 |
| Einsatz muss eine Periode lang stabil sein (`onsetPeriods`) | 0 | 1,0 | 2,0 | 3,0 |
| Detector-Fenster (Perioden / min.) | 0,80 / 2,5 ms | 1,00 / 3 ms | 1,25 / 4 ms | 1,25 / 4 ms |

Die **Klarheit im Ton** (`sustainClarity = 0.55`) ist für alle gleich: Eine klingende Note wird
mit deutlich weniger Klarheit gehalten, als für ihren Beginn nötig war (Hysterese).

### Einsatz einer Note (`processIdle`)

Eine Note beginnt, wenn

1. der Pegel über der **In-Schwelle** liegt (`gateDb`, −45 dBFS),
2. die Tonhöhe in so vielen Hops wie die Bestätigung verlangt mit mindestens `onsetClarity` gefunden
   wurde und dabei innerhalb von 0,4 Halbtönen blieb (`kOnsetTolerance`),
3. die Tonhöhe etwa eine Periode lang stillstand (`onsetPeriods`): Beim Anstreichen wandert eine
   Saite, vor allem eine tiefe, einige zehn Millisekunden in der Tonhöhe. Kurz nach einer anderen
   Note steckt deren Ausklang noch im Vergleichsfenster, dann muss die Tonhöhe länger halten.
4. kein Wächter widerspricht:
   - **Anstreich-Schutz** (`octaveAttackGuard`, bis `octaveAttackMs` = 50 ms, maximal 60):
     Meldet der Detector Oktavzweifel, wartet der Tracker, ob die tiefere Oktave sich durchsetzt.
   - **Nachklang-Schutz:** Direkt nach einer Note klingen Saite und Nachbarsaiten nach. Das ist
     leiser als die Note und hat keinen Anschlag. Eine neue Note muss deshalb fast so laut sein
     (höchstens 18 dB unter der vorigen, `kAfterNoteDropDb`, wobei deren Spitze mit 20 dB/s
     abklingt) oder aus dem Rest herauswachsen (6 dB Anstieg, `kAttackRiseDb`). Dieselbe Tonhöhe
     gleich nach ihrem Ende ist meist der Ausklang, der um die Schwelle flackert, und ihre Oktave
     ein Oberton, der den Grundton überlebt; ein echter neuer Strich steigt um 10 dB
     (`kSameNoteRiseDb`) aus dem Rest.
   - **Quantisiert** (ohne Pitch Bend) ist die Wahl des Halbtons endgültig; ein unklarer Beginn
     bekommt deshalb einen Moment, sich zu setzen (`kFlatAttackBias`, `kUnclearDistance`).

Beim Note-on sendet der Tracker in dieser Reihenfolge: Pitch Bend (damit die Note gleich richtig
klingt), Dynamik-Controller (Startwert), dann Note-on mit der Anschlagstärke.

### Anschlagstärke und Artikulation

Die Anschlagstärke kommt aus dem Pegel beim Einsatz: −54 dBFS (`kDynFloorDb`) ergibt die
kleinste, −12 dBFS (`kDynCeilDb`) die größte Stärke. Mit **Artikulation** (1.4, `Articulation`
Gentle/Strong) zählt zusätzlich, *wie* die Note begann: Aus dem längeren Pegelgedächtnis wird die
Steigung des Anstiegs in dB/ms bestimmt. Ein steiler Anstieg ab 9,5 dB/ms (gezupft, scharf
angestrichen) gibt bei „Stark“ 95 bis 127, ein weicher bis 7,5 dB/ms 45 bis 65; „Sanft“ liegt auf
halbem Weg. Bei `DynamicsMode::Fixed` hat jede Note `fixedVelocity`.

### Tonhöhe innerhalb einer Note (`processActive`)

Jede Schätzung wird mit der klingenden Note verglichen:

- **Kleine Abweichung** (Vibrato, Intonation, Rutschen): wird als Pitch Bend übertragen, je nach
  Bend-Modus (siehe unten).
- **Sprung** um mehr als 0,30 Halbtöne pro Hop (`kJumpPerHop`) oder 0,60 in kurzer Zeit
  (`kJumpWindow`): Der Tracker geht in einen **Übergang** und hält die Ausgabe an, bis die neue
  Tonhöhe sich gesetzt hat (stabil innerhalb 0,30 Halbtöne, `kStableTolerance`, für `stableHops`
  Hops). Ein kleiner Sprung kurz nach einem anderen setzt dieselbe Bewegung fort und wird von deren
  Anfang gemessen.
- **Eine einzelne Fehlschätzung** – zurück, wo man war – wird ignoriert.
- Liegt die neue Tonhöhe mindestens 0,6 Halbtöne (`kNewNoteInterval`) von der Note entfernt,
  entsteht eine **neue Note, legato**: zuerst Note-on der neuen, dann Note-off der alten, mit weicher
  Anschlagstärke. So überlappen die Noten um null Samples, und ein Instrument mit Legato-Modus
  spielt einen gebundenen Übergang.
- **Zeitlimit des Übergangs:** 25 ms (`transitionMax`), seit 2.2 (D1) gemessen in Perioden der
  *tieferen* der beiden Tonhöhen (höchstens 3,5 Perioden, `kTransitionMaxPeriods`). Am Zeitlimit
  beendet nur eine Schätzung mit Einsatz-Klarheit den Übergang; das Kratzen eines Bogenwechsels hält
  die alte Note. Nach vier Zeitlimits (`kForcedTimeouts`) wird die Schätzung trotzdem genommen –
  außer bei „Ganz sicher“ (C3): Da endet die Note.

### Die Wächter im Ton

| Wächter | Einstellung | Regel |
|---|---|---|
| **Oktavsprung-Sperre** | `octaveSustainGuard`, `octaveSustainMs` = 11 ms (0–100) | Ein Oktavsprung in einer klingenden Note muss so lange halten, bevor er geglaubt wird. Eine Schätzung eine oder mehr Oktaven *tiefer*, während die eigene Periode noch deutlich da ist, ist der Detector, der auf ein Vielfaches rutscht – nur geglaubt, wenn sie anhält. |
| **Sprung-Wächter** („Falsche-Saite-Filter“) | `jumpGuard` (aus), `jumpIntervalSemis` = 7 (5–24), `jumpWindowMs` = 80 (10–200), `jumpLockMs` = 50 (20–150) | Ein weiter Sprung kurz nach dem Beginn einer Note (frisch oder durch Wechsel) kann eine versehentlich berührte Nachbarsaite sein: Er muss `jumpLockMs` halten. Bis dahin wird nichts gesendet, die Note bleibt. Mit Double-String aus (D5). |
| **Brücke** | `bridgeMs` = 30 (0–200) | Eine Note überlebt so lange ohne erkennbare Tonhöhe, solange der Pegel über der Out-Schwelle bleibt (Bogenwechsel, Kratzer). |
| **Oktav-Korrektur am Anfang (D4, 2.2)** | immer | Innerhalb von 40 ms nach Beginn wird eine Note, die auf einem Oberton begann, sofort eine Oktave nach unten korrigiert, wenn die tiefere Schätzung Klarheit ≥ 0,98 hat und deutlich klarer ist als die am Beginn. Nach oben bleiben die Wächter: Ein Sprung nach oben früh in einer Note ist genau das Pfeifen, gegen das sie da sind. |

::: warum
**Warum so viele Wächter, und warum einzeln schaltbar?** Jeder Wächter bekämpft einen bestimmten
Fehler der Geige, kostet aber Latenz in genau der Situation, in der er wartet. Ein Spieler mit
sauberem Bogen braucht den Anstreich-Schutz kaum; wer viel über Saiten springt, braucht den
Sprung-Wächter, nimmt aber in Kauf, dass ein absichtlicher weiter Sprung 50 ms später kommt. Die
Werte stehen deshalb im **Geigen-Preset** (Profil, Kapitel 5.12): Sie gehören zum Instrument und
zum Spieler, nicht zum Klang.
:::

### Neuer Bogenstrich auf derselben Tonhöhe

Ein Bogenwechsel auf demselben Ton ist nur am Pegel zu erkennen:

- **Einbruch und Anstieg (seit 1.0):** Fällt der Pegel um 9 dB (`kDipDb`) unter das jüngste Maximum
  (das mit 60 dB/s abklingt) und steigt dann wieder um 6 dB (`kRiseDb`) bis nahe an den Pegel der
  Note, ist das ein neuer Strich: Note-off und Note-on derselben Note im selben Hop, mit der
  Anschlagstärke eines neuen Anschlags, frühestens 40 ms nach dem letzten (`minRetrigger`). Ein
  Anstieg, der weit darunter bleibt (eine ausklingende gezupfte Saite, die schwebt), zählt nicht.
- **Aus einem langsamen Abfall (D3, 2.2):** Eine klingende Saite oder ein leiser werdender Strich
  fallen langsamer als das 60-dB/s-Maximum und hätten den Einbruch nie ausgelöst. Deshalb wird
  zusätzlich gegen die eigene Spitze der Note gemessen (die mit 3 dB/s abklingt): 9 dB darunter
  „scharf“, ein Anstieg um 6 dB in 40 ms (`kReBowRiseSec`) zurück bis 18 dB an die Spitze
  (`kReBowFloorDb`) löst aus – ein Anschlag, kein Crescendo.

**Mit Kamera (2.1, Regeln B1–B7):** Kündigt die Kamera einen Bogenwechsel an (`bowAssist`,
`Input::bowCue`), genügt ein flacherer Einbruch von `bowCueDipDb` (3–8 dB, Voreinstellung 4,5)
und ein Anstieg um min(6, 0,6 × Einbruch). Der Hinweis gilt 60 ms nach (`kCueGraceSec`), höchstens
ein neuer Strich pro Ankündigung (B7). Bei einem Tonwechsel während einer Ankündigung mit Einbruch
(B4) wird nicht legato gewechselt, sondern Note-off alt, dann Note-on neu mit der Stärke eines neuen
Anschlags. B1 garantiert: Ohne Kamera-Hinweis in den letzten 60 ms macht der Tracker Ereignis für
Ereignis dasselbe wie 2.0 – die Kamera kann nur helfen, nie stören.

### Ende einer Note und Ausklingen

Eine Note endet, wenn der Pegel unter die **Out-Schwelle** fällt (`gateOffDb`, −51 dBFS; nie über
der In-Schwelle) und die Haltezeit (`holdPeriods`, 30 ms bzw. Brücke) abgelaufen ist, oder wenn
keine Tonhöhe mehr gefunden wird und auch die Brücke abgelaufen ist.

**Ringing Hold (2.3.1):** Fällt der Pegel unter die In-Schwelle, und zwar schneller als die Spitze
der Note (mindestens 3 dB darunter, `kRingFallDb`), und kommt er weder 2 dB über In zurück
(`kRingReleaseDb`) noch flacht er ab (`kRingSteadyDb`), dann **klingt die Note nur aus**
(`ringing()`). Im Ausklang überleben die Obertöne den Grundton, und die Schätzung kippt auf einen
davon. Ein solches Kippen ändert oder beendet die Note nicht, solange ihre eigene Periode (und unter
einer höheren Schätzung ihr eigener Grundton, `hintFundamentalDb`) noch da ist. Eine neue Note eine
Oktave höher hat diesen Grundton nicht, eine eine Quinte höher oder eine Oktave tiefer nicht diese
Periode, ein fremdes Geräusch keins von beiden – sie werden normal behandelt. CHANGELOG 2.3.1:
Falsche Noten im Ausklang bei „Ganz sicher“ von 124 auf 14 in den Einmess-Aufnahmen.

### Die Bend-Modi

| Modus (`BendMode`) | Anzeige | Verhalten |
|---|---|---|
| `Continuous` | „Stufenlos“ | Pitch Bend folgt der Saite exakt, mit Vibrato und Rutschern. |
| `Smoothed` | „Geglättet“ | Rutscher werden gesendet, Vibrato herausgefiltert: Ein gleitender Mittelwert über ein Fenster von bis zu 360 ms (`kVibratoWindowMaxSec`; `vibratoSmoothing` 0,5 → 180 ms) und eine Totzone von 0,40 Halbtönen (`kVibratoDeadband`). |
| `Quantized` | „Halbtöne“ | Kein Pitch Bend. Jeder erreichte Halbton wird eine neue Note, mit Hysterese 0,15 Halbtöne (`kQuantizeHysteresis`). Seit 2.2 (D2) braucht ein Halbtonwechsel einen Hop mit Klarheit ≥ 0,8 oder 40 ms Wartezeit. |

Pitch Bend wird als 14-Bit-Wert gesendet (Mitte 8192), umgerechnet mit dem eingestellten
Bend-Bereich (`bendRangeSemis`, Voreinstellung ±2, Kern-Grenzen 0,1 bis 96). Der Bereich in der App
muss zu dem im Instrument passen; mit MPE ist er immer 48 (`kMpeBendRange`).

**Glide-Erkennung (2.2, `sliding()`):** Der Tracker merkt sich, wo der letzte Anschlag oder saubere
Fingerwechsel die Note hingesetzt hat. Entfernt sich die vibratofreie Tonhöhe (60-ms-Mittel,
Vibrato bis ±40 Cent entfernt) mehr als einen halben Halbton davon, ohne neuen Anschlag oder Schritt,
ist das ein Rutscher (Glissando). Zurück innerhalb eines Viertelhalbtons endet er. Vibrato allein
setzt ihn nie. Die Glissando-Sperre der Ausgabestufe (R4g) nutzt das.

### Dynamik-Controller

Bei `DynamicsMode::Continuous` folgt ein Controller laufend dem Bogenpegel: Expression (CC11),
Modulation (CC1), Breath (CC2) oder CC1 und CC11 gemeinsam (`DynamicsTarget`). Der Pegel wird auf
40 … 127 abgebildet (Untergrenze 40, `kExpressionFloor`, damit eine leise Note nicht verschwindet),
geglättet mit 8 ms Anstieg und 60 ms Abfall, optional zusätzlich mit `dynamicsSmoothingMs`
(0–150 ms). Gesendet wird höchstens alle 5 ms (`ccMinHops`) und nur bei Änderung. Wechselt das
Ziel oder der Modus, gibt der Tracker die Controller in ihre Ruhestellung zurück (CC1 → 0,
CC2 → 127, CC11 → 127, `handBackControllers`), damit das Instrument nicht leise oder moduliert
stehen bleibt.

### „Ganz sicher“ (2.3, Regeln C1–C3)

„Ganz sicher“ gibt eine Note nur aus, wenn ihre Tonhöhe mit sehr hoher Sicherheit feststeht, und
bleibt still, solange Zweifel besteht:

- **C1:** Eine Note beginnt erst nach 8 Hops (und 3 Perioden) mit Klarheit ≥ 0,90; ein Hop mit
  Oktavzweifel beginnt die Zählung neu.
- **C2:** Ein Tonwechsel zählt nur solche Hops (6 in Folge, 2 Perioden), und sein Zeitlimit endet
  nur mit einem solchen Hop.
- **C3:** Nie eine zweifelhafte Tonhöhe: Wo die anderen Modi nach vier Zeitlimits die Schätzung
  nehmen, endet bei „Ganz sicher“ die Note. Ein kurzer Verlust (Bogenwechsel) behält die Note; eine
  Tonhöhe, die zurückkommt, ist wieder die Note.

Der Audio-Harmonizer bekommt dazu ein eigenes Tor (`CertainGate` in `core/AudioGuards.h`,
`Engine::updateCertainGate`): Es schließt nach zweifelhaften Hops, die Stimmen blenden in wenigen
Millisekunden aus und beginnen erst nach sicheren Hops wieder. CHANGELOG 2.3: falsche Töne 127 → 76,
Geisternoten 53 → 11, Oktavfehler 5 → 2 in den Einmess-Aufnahmen, gegenüber „Sicher“.

::: warum
**Warum eine vierte Stufe und nicht einfach strengere Werte für „Sicher“?** Weil die Stufen
verschiedenen Zielen dienen: „Sicher“ wartet länger, nimmt aber am Ende immer eine Schätzung – eine
Melodie bleibt lückenlos. „Ganz sicher“ nimmt lieber eine Lücke in Kauf als einen falschen Ton. Das
ist bei Harmonien und Streicher-Pads richtig, wo ein falscher Ton viel stärker auffällt als ein
kurzes Aussetzen, bei einer Solostimme meist nicht.
:::

### Die Detection-Fixes von 2.2 im Überblick (D1–D5)

Die Regeln D1–D5 sind immer aktiv und wurden an 46 Aufnahmen der 7-saitigen Geige abgestimmt
(Einmessen vom 30.11.2026). Ergebnis laut CHANGELOG 2.2: falsche Töne 176 → 78, Geisternoten
59 → 13, Oktavfehler 90 → 58.

| Regel | Problem | Lösung |
|---|---|---|
| D1 | Ein kratziger Bogenwechsel auf einer tiefen Saite wurde zu einer zufälligen Note. | Übergänge enden am Zeitlimit nur mit klarer Schätzung; Zeitlimit in Perioden der tieferen Tonhöhe; nach vier Zeitlimits trotzdem. |
| D2 | „Halbtöne“ sprang bei unklaren Hops zwischen Nachbarn. | Halbtonwechsel braucht Klarheit ≥ 0,8 oder 40 ms. |
| D3 | Ein neuer Strich aus einem langsamen Abfall wurde nicht erkannt. | zweite Einbruch-Regel gegen die eigene Spitze, steiler Anstieg. |
| D4 | Ein Anschlag, der auf dem Oberton begann, blieb wegen der Wächter in der falschen Oktave. | Korrektur nach unten in den ersten 40 ms bei Klarheit ≥ 0,98. |
| D5 | Der Sprung-Wächter verschluckte bei Doppelgriffen den zweiten Ton. | Mit Double-String aus. |
