# Algorithmen im Detail {#algorithmen}

::: kapitelvorspann
Dieses Kapitel beschreibt jeden Algorithmus von VioLogic mit seinen Konstanten und Begründungen,
in der Reihenfolge, in der die Daten sie durchlaufen: Tonhöhenerkennung, Noten-Verfolgung,
Ausgabestufe, externe Akkorde, Audio-Harmonizer, Leersaiten-Dämpfung, Double-String, danach die
Funktionen am Rand: Einmessen, Kamera, Statusrückmeldung, Einstellungen und Presets, Diagnose,
Updater. Alle Zeiten sind in Millisekunden angegeben und werden im Code in Hops umgerechnet
(1 Hop ≈ 1,33 ms).
:::

## Tonhöhenerkennung: `PitchDetector`

### Das Verfahren: normierte Quadratdifferenz (McLeod)

Der Detector (`core/PitchDetector.h/.cpp`) sucht die **Periode** τ des Signals: den kleinsten
Abstand, nach dem sich das Signal (fast) wiederholt. Dafür berechnet er für jeden Lag τ im
Suchbereich die normierte Quadratdifferenzfunktion (NSDF) nach McLeod und Wyvill:

```
          2 · Σ x[i] · x[i+τ]
n(τ) = ─────────────────────────────        (Summe über das Vergleichsfenster W(τ))
        Σ x[i]² + Σ x[i+τ]²
```

n(τ) liegt zwischen −1 und 1; 1 bedeutet: Das Signal ist bei Lag τ perfekt periodisch. Die Summen
der Quadrate kommen aus einer laufenden Präfixsumme (`prefix`), die Kreuzkorrelation ist der teure
Teil.

**Das Fenster wächst mit dem Lag:** W(τ) = max(Mindestfenster, Perioden × τ)
(`setWindow(periods, minWindowMs)`). Eine Kandidatenperiode braucht damit nur etwa „Perioden“
Schwingungen Signal (je nach Ansprache 0,8 bis 1,25) plus die Periode selbst, also rund zwei
Schwingungen. Hohe Töne sind nach wenigen Millisekunden gefunden, tiefe brauchen entsprechend länger,
und kein Ton wartet auf einen festen Rahmen.

| Ansprache | Perioden | Mindestfenster | in `Engine::configure` |
|---|---|---|---|
| Schnell | 0,80 | 2,5 ms | kürzestes Fenster, schnellster Einsatz |
| Normal | 1,00 | 3,0 ms | Voreinstellung |
| Sicher, Ganz sicher | 1,25 | 4,0 ms | robuster gegen Kratzen und Nachklang |

::: warum
**Warum NSDF und nicht FFT, YIN oder Autokorrelation?** Der Code begründet die Wahl im Kopfkommentar
mit der Latenz: Ein FFT-Verfahren braucht einen festen Rahmen, der für die tiefste Saite (58 Hz)
lang sein muss und damit auch hohe Töne verzögert. Die NSDF mit lag-abhängigem Fenster passt sich
der Periode an. Gegenüber der rohen Autokorrelation ist die NSDF normiert (Lautstärke spielt keine
Rolle, die Werte sind als „Klarheit“ direkt vergleichbar) und hat keinen Abwärtstrend zu großen Lags.
YIN ist eng verwandt (kumulativ normierte Differenzfunktion); die „Key Maxima“-Auswahl von McLeod
macht die Oktav-Entscheidung aber besonders einfach zu steuern (siehe unten).
[Inferenz: der Vergleich mit YIN steht nicht im Code.]{.inf}
:::

### Auswahl der Periode: Key Maxima und Oktavschwelle

```{=html}
<figure>
<svg viewBox="0 0 680 200" width="680" xmlns="http://www.w3.org/2000/svg" font-family="Inter, sans-serif" font-size="9.5">
  <line x1="50" y1="100" x2="660" y2="100" stroke="#9aa0a8"/>
  <line x1="50" y1="20" x2="50" y2="180" stroke="#9aa0a8"/>
  <text x="44" y="28" text-anchor="end">1</text><text x="44" y="104" text-anchor="end">0</text><text x="44" y="178" text-anchor="end">−1</text>
  <text x="655" y="116" text-anchor="end">Lag τ</text>
  <line x1="50" y1="36" x2="660" y2="36" stroke="#d2224a" stroke-dasharray="4 3"/>
  <text x="664" y="34" fill="#d2224a" text-anchor="end" font-size="8.5">0,90 × bestes Maximum</text>
  <path d="M50,24 C 70,26 80,60 95,100 C 105,130 115,150 130,150 C 150,150 160,120 175,100 C 185,80 190,70 200,74 C 208,78 212,98 222,110 C 236,126 246,128 256,110 C 270,70 282,30 300,30 C 318,30 330,80 345,105 C 360,135 372,140 390,120 C 400,105 408,82 418,80 C 426,79 432,98 442,108 C 456,122 470,120 482,100 C 498,64 512,28 530,27 C 548,27 562,80 578,108 C 594,134 610,132 625,108 C 638,88 648,70 660,64" fill="none" stroke="#1f2125" stroke-width="1.5"/>
  <circle cx="200" cy="74" r="4" fill="#f07a24"/><text x="200" y="64" text-anchor="middle" fill="#f07a24">kleineres Key Maximum (unter der Schwelle)</text>
  <circle cx="300" cy="30" r="4.5" fill="#22b07c"/><text x="300" y="18" text-anchor="middle" fill="#22b07c" font-weight="600">gewählt: kürzester Lag ≥ Schwelle</text>
  <circle cx="530" cy="27" r="4.5" fill="#5d626b"/><text x="530" y="17" text-anchor="middle" fill="#5d626b">2 × τ (Oktave darunter): Zweifel, wenn ≥ 0,985 × höher</text>
  <circle cx="418" cy="80" r="3.5" fill="#9aa0a8"/>
  <text x="96" y="192" fill="#5d626b">Keule um τ = 0 wird übersprungen (erst nach dem ersten Nulldurchgang zählen Maxima)</text>
</svg>
<figcaption><b>Abbildung 5.1</b> – Schematische NSDF eines Geigentons. Kandidaten sind die höchsten Punkte jeder positiven Keule nach dem ersten Nulldurchgang („Key Maxima“). Gewählt wird der kürzeste Lag, dessen Maximum mindestens 90 % des besten erreicht.</figcaption>
</figure>
```

1. **Key Maxima:** Der Detector nimmt den höchsten Punkt jeder positiven Keule, aber erst nachdem
   die NSDF zum ersten Mal unter null gefallen ist. Die Welligkeit, die Steg- und
   Tonabnehmer-Resonanzen auf die Keule um τ = 0 legen, wird so übersprungen; ein heller tiefer Ton
   kann nicht für einen hohen gehalten werden.
2. **Oktavschwelle:** Gewählt wird der **kürzeste** Lag, dessen Maximum mindestens
   `kOctaveRatio = 0.90` des besten erreicht. Ein perfekt periodisches Signal hat auch bei 2τ, 3τ …
   Maxima nahe 1; nimmt man das absolut höchste, rutscht man leicht eine Oktave zu tief.
3. **Nachbarkeulen:** Liegt eine höhere Keule innerhalb von 7 % über dem gewählten Lag
   (`kNeighbourRatio = 1.07`), gehört sie zur selben Periode und wird genommen.
4. **Mindestwerte:** Kandidaten unter 0,25 (`kMinPeakValue`) zählen nicht, ein Ergebnis unter
   0,35 Klarheit (`kMinClarity`) ist „nicht stimmhaft“. Unter −90 dBFS (`kSilenceMeanSquare`) gilt
   das Signal als Stille.
5. **Parabolische Interpolation** um das Maximum liefert die Periode auf Bruchteile eines Samples;
   für kurze Perioden (hohe Töne) verfeinert `refine` das Ergebnis zusätzlich über Vielfache der
   Periode (ein Fehler von 0,1 Sample bei 30 Samples Periode wären sonst 6 Cent).

### Der Hinweis: Kontinuität mit der klingenden Note

Während eine Note klingt, gibt die Engine ihre Periode als **Hinweis** mit (`hintPeriod`, und
`preferHint` = `NoteTracker::wantsHint()`, solange kein Tonwechsel läuft). Dann gilt:

- Die Periode der klingenden Note wird behalten, solange ihr Maximum mindestens 80 % des besten
  erreicht (`kHintRatio`), gesucht wird ±1 Halbton um den Hinweis (`kHintTolerance = 1.0595`).
- Eine **kürzere** Periode (ein Ton darüber, typischerweise die Oktave) ersetzt sie nur, wenn sie
  praktisch perfekt ist (`kStrictRatio = 0.985`).
- In jedem Fall misst der Detector `hintClarity`: wie periodisch das Signal bei der Periode der
  klingenden Note noch ist. Der NoteTracker braucht das, um Nachklang und Oktavsprünge zu beurteilen.

::: warum
Ohne Hinweis würde die Schätzung bei einem ausklingenden oder kratzig gestrichenen Ton zwischen
Grundton und Oktave hin- und herspringen, weil beide Kandidaten ähnlich gut sind. Die Asymmetrie
(nach oben nur bei 0,985, die eigene Periode schon bei 0,80) ist eine Hysterese: Sie hält die
erkannte Oktave stabil, lässt aber einen echten Oktavsprung durch, sobald er sauber klingt.
:::

### Oktavzweifel

Passt eine **zwei- oder dreimal so lange** Periode um mindestens den Faktor 0,985 deutlich besser
(`kDoubtRatio`), setzt der Detector `octaveDoubt`: Die gewählte Periode könnte ein Oberton sein
(eine gestrichene Saite kann mit einem „Pfeifen“ in der Oktave anfangen). Der NoteTracker wartet dann
am Tonbeginn bis zu 50 ms („Anstreich-Schutz“, `octaveAttackMs`), ob die tiefere Periode sich
durchsetzt.

### Die Leersaiten-Prüfung (2.2)

Mit einem Piezo für alle Saiten hört der Detector **mitschwingende leere Saiten**. Ihre Perioden
(und die gemeinsame Periode zweier benachbarter Saiten im Quintabstand) sind dem Detector bekannt
(`setOpenStrings`, aus `calib::Instrument::fromLowestNote`; bis zu 14 Perioden: 7 Saiten und 6
gemeinsame). Die Prüfung `openStringCheck`:

- Liegt die gewählte Periode innerhalb eines halben Halbtons (`kOpenMatch = 1.0293`) auf einer
  leeren Saite oder einer gemeinsamen Periode, und
- ist der **eigene Grundton** dort um 20 dB (`kOpenWeakPower = 100`) schwächer als der Teilton
  eines Kandidaten bei der Hälfte oder einem Drittel der Periode (mit mindestens 0,5 Klarheit,
  `kOpenMinValue`),
- dann ist nicht die leere Saite gespielt, sondern der kürzere Kandidat – die leere Saite schwingt
  nur mit und macht das Signal bei ihrer Periode periodisch.

**2.3.1, offene Quinte:** Zwei Saiten im Quintabstand (z. B. G3 mit 196 Hz und D4 mit 294 Hz,
Verhältnis 2 : 3) haben eine gemeinsame Periode eine Oktave unter der tieferen Saite: zweimal die
Periode der tieferen gleich dreimal die der höheren (hier 98 Hz, G2). Klingen beide, ist das
Signal dort am periodischsten, und der Detector meldete eine Note, die niemand spielt. Seit 2.3.1
erkennt er die gemeinsame Periode, meldet die gespielte der beiden Saiten mit mindestens 0,6
Klarheit (`kCommonClarity`: genug, um eine Note zu halten, nicht um eine zu beginnen) und wechselt
zur anderen erst, wenn sie 3 dB stärker ist (`kCommonTiePower = 2`). Für Schätzungen eine
übermäßige Quarte oder mehr über dem Hinweis (`kAboveHint = 1.4`) misst er zusätzlich
`hintFundamentalDb`: die Leistung beim Grundton der klingenden Note gegenüber der bei der Schätzung.
Ein Oberton, der beim Ausklingen den Grundton überlebt, lässt den Grundton stehen; eine neue Note
nicht. Der NoteTracker nutzt das für das „Ringing Hold“.

### Rechenzeit: gespeicherte Blockkorrelationen (2.2)

Die Kreuzkorrelation Σ x[i]·x[i+τ] über ein Fenster von bis zu 1,25 × 17 ms für alle Lags bis
zur längsten Periode ist der teuerste Teil des ganzen Programms. Seit 2.2 wird sie **blockweise
gespeichert**: Jeder Block von 64 Samples (ein Hop) wird einmal mit allen langen Lags korreliert,
wenn er zum ersten Mal gebraucht wird; die Zeile liegt in einem Ring (`rows`, `rowBlock`,
`rowFrom`, `rowTau`). Spätere Analysen addieren nur die gespeicherten Zeilen und rechnen den Teil
des ältesten, angeschnittenen Blocks direkt. Damit wachsen die Kosten pro Analyse mit der Breite des
Lag-Bereichs statt mit dessen Quadrat; die tiefen Saiten einer 6/7-saitigen Geige kosten kaum mehr
als die einer normalen Geige (CHANGELOG 2.2: „etwa ein Viertel der Rechenzeit bei B♭1“).

Das innere Skalarprodukt nutzt die Vektoreinheit, die jeder Mac hat: SSE2 auf Intel, NEON auf Apple
Silicon (`dotProduct` in `PitchDetector.cpp`). Die Tests `detectorBlockCache` und
`detectorSkippedHops` (`tests/test_perf22.h`) prüfen, dass die gespeicherten Zeilen genau dasselbe
Ergebnis liefern wie die direkte Rechnung, auch nach übersprungenen Analysen.

::: warum
**Warum Effizienz vor Eleganz?** VioLogic läuft neben MainStage, das selbst viel Rechenzeit für
Software-Instrumente braucht. Das CHANGELOG zu 2.2 nennt das Ziel ausdrücklich („So hat MainStage
daneben mehr Luft“: Erkennung bei B♭1 etwa ein Viertel, bei G3 etwa die Hälfte, mit
Audio-Harmonizer insgesamt etwa ein Drittel der Rechenzeit); der Detector war bei B♭1 der größte
Posten. Die
blockweise Speicherung ist mathematisch exakt (keine Näherung), deshalb ändert sie kein Ergebnis.
:::

### Der Suchbereich

`Engine::configure` setzt den Bereich aus dem eingestellten Tonumfang mit 1,2 Halbtönen Rand
(`kRangeMarginSemis`) und dem Kammerton. Angelegt wird der Detector in `prepare` für den größten
möglichen Bereich (E1 bis C8 bei Kammerton 400 bis 480 Hz), damit `setRange` nie allokieren muss.
Ein kleinerer Bereich spart Rechenzeit und verhindert Fehlgriffe außerhalb des Instruments.

## Pegel und Pegelfenster

Der Pegel (`levelDb`, RMS in dBFS) wird pro Hop über eine **ganze Zahl von Perioden** gemessen,
mindestens 5 ms (`kLevelWindowSec`). Klingt eine Note, nimmt die Engine deren Periode, sonst die der
aktuellen Schätzung. So flattert der Pegel nicht im Takt einer tiefen Saite, und eine einzelne
Fehlschätzung ändert nicht, wie der Pegel gemessen wird. Alle Pegelregeln des NoteTrackers
(In/Out-Schwelle, Bogenwechsel, Anschlag, Ausklingen) beruhen auf diesem Wert.
