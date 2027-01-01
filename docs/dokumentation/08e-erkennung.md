## VioLogic 3.0 · Erkennung und stille Stellen {.neue-seite}

### Eine Lücke untersuchen

Halte die Anzeige an und zoome auf die betroffene Stelle. Rot markiert einen
Pegel oberhalb der In-Schwelle ohne aktive Ausgabe. In beiden Zeitspuren
steht ein Kurzgrund, soweit der Platz reicht. Zeige mit der Maus auf einen
roten Abschnitt, auch auf einen sehr schmalen, um die Erklärung zu lesen.
Der Diagnoseexport enthält je Messung den maschinenlesbaren Code in
`silent` und die deutsche Erklärung in der letzten Spalte `silent_reason_de`.
Vorhandene Spalten behalten ihre Position.

| Anzeige | Was du prüfen kannst |
|---|---|
| Kein Ton, Klarheit, Unsicher | Ist die Tonhöhe regelmäßig genug? Vergleiche einen sauberen Strich mit dem Bogenwechsel. |
| Leersaite | Klingt die letzte leere Saite weiter? Vergleiche die Aufnahme mit geringerer Leersaiten-Dämpfung. |
| Ansatz, Nachklang, Pegelabfall | Prüfe die Messkurve an In und Out. Bei Wiederholungen zählt auch der Pegelanstieg nach dem letzten Tiefpunkt. |
| Tonprüfung, Halbton, Oktave, Sprung | Die Tonhöhe wird noch bestätigt. Prüfe die Ansprache und den jeweiligen Schutz. |
| Tonumfang, Tonart | Prüfe den tiefsten Ton und den Skalenfilter. |
| Keine Stimme, Slot 1, Ausgang | Prüfe Signalwege, aktive Stimmen, Mix und Ausgabegerät. |

Die Farbe folgt dem Zustand der Stimmen. Ein Hallausläufer kann noch hörbar
sein, wenn gerade keine Stimme mehr angesteuert wird. Für eine Prüfung auf
digitale Stille hilft der Vergleich mit `harmony.wav`. Diese Datei enthält
die Monosumme der Harmonizer-Ausgabe.

### Was sich beim Spielen ändert

- **Wiederholte Töne.** Ein bereits bestätigter neuer Strich auf demselben Ton
  darf nach einem deutlichen Pegelanstieg wieder einsetzen. Nach einem Anstieg
  um 6 dB konnte die bisherige zweite Prüfung noch 10 dB verlangen. Das
  blockierte die Ausgabe bis zu 400 ms. Die Ausnahme gilt nur kurz, bei
  ausreichendem Pegel oberhalb von In. Ausklingende Töne und mögliche
  Obertöne behalten ihren Schutz.
- **Pizzicato.** Die Erkennung merkt sich einen schnellen Anstieg um mindestens
  12 dB über etwa 6 ms, der die In-Schwelle erreicht. Bis zu 70 ms später
  kann der schon leiser werdende Ton bei klarer Tonhöhe noch einsetzen.
  Unterhalb von Out, bei Oktavzweifel oder mit „Ganz sicher“ greift diese
  Erleichterung nicht. Bei „Sicher“ braucht der gezupfte Ton mindestens
  eine stabile Periode und drei Messungen. Kurze Stöße ohne stabile Tonhöhe
  erfüllen diese Bedingung nicht.
- **Leersaiten.** Eine bereits erkannte Saite bleibt bei kleinen Schwankungen
  zugeordnet. Die engere Grenze für die erste Zuordnung bleibt erhalten.
  Dadurch löst ein kurzer Ausschlag im Vibrato seltener eine Dämpfung des
  gerade gespielten Tons aus.

### Messungen und Grenzen

Eine Diagnoseaufnahme aus 2.7.0 umfasste 277,188 Sekunden bei 44,1 kHz,
512 Samples pro Puffer und 207 186 Messungen. Sie meldete keine
Geräteaussetzer. Die MIDI-Ausgabe war aus. 30 893 Messungen in 714 Abschnitten
waren rot, zusammen rund 41,33 Sekunden. Davon trugen 19 875 den Sammelcode
`other`, 8 187 den Code `bleed`, 2 186 den Code `jump_guard` und 645 den Code
`no_pitch`. In 26 723 dieser Messfenster waren alle 59 Samples der
aufgezeichneten Monosumme null.

| Zeitpunkt ab Aufnahmebeginn | Befund |
|---|---|
| 68,410 s und 96,148 s | Die erneute Verarbeitung der gespeicherten Pegel- und Tonhöhenwerte verkürzte zwei Sperren von jeweils rund 404 ms auf 5,35 ms. |
| 207,502 bis 208,304 s | Bei G3 wechselte die Sperre 209-mal zwischen Leersaiten-Dämpfung und Sammelcode. In 591 von 601 Messungen lag die Klarheit bei mindestens 0,86. |
| 223,412 bis 223,622 s und 227,447 bis 227,695 s | Die Monosumme war bei D4 und G3 während der Leersaiten-Dämpfung still. |
| 256,152 bis 258,306 s | Rund 2,15 Sekunden digitale Stille bei rund −21,4 dB mittlerem Eingangspegel. Die alte Aufzeichnung nennt 1 536-mal den Sammelcode und 75-mal eine fehlende Tonhöhe. |

Die Rohaufnahme des Eingangs stand für diesen Vergleich nicht zur Verfügung.
Die Nachrechnung der Wiederholungen arbeitet mit gerundeten Messwerten
aus der CSV. Die übrigen Lücken lassen sich ohne erneute Analyse des
Eingangssignals nicht abschließend erklären.

Im reproduzierbaren Test mit 180 kurzen synthetischen Zupftönen bei
44,1 und 48 kHz erkannte die neue Fassung 158 statt 130 korrekt, ohne
falsche Note. Die 22 verbliebenen Ausfälle betrafen die beiden tiefsten
Testtöne B1 und F2. Ab G3 wurden alle Testfälle erkannt. Bei 28 Tests
schwankender Leersaiten blieb die Ausgabe durchgehend aktiv. Bei einer
Schwankung um ±60 Cent kann die MIDI-Darstellung nahtlos zur Nachbarnote
wechseln. Diese Tests ersetzen keine Hörprobe mit dem eigenen Instrument.
