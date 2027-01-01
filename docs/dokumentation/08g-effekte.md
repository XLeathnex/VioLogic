## Effekte für Streichinstrumente ab 3.0 {.neue-seite}

### Vom Steg zum Effekt

Im Tab **Effekte** steht der Audio-Harmonizer fest auf Platz 1. Dessen Schalter A und B
wechseln den ganzen Harmonizer. Die Plätze 2 bis 5 verarbeiten den Klang in der
angezeigten Reihenfolge. Zum Vergleich einen Platz ein- oder ausschalten. **Mix** bestimmt
den Anteil des bearbeiteten Signals. Bei 0 % bleibt der Klang an diesem Platz unverändert.
Zum Verschieben den Platz am Griff ziehen. Die Verzögerung eines laufenden Delays wandert
mit dem Platz.

**AS** und **AH** bearbeiten Solo Wet und Harmonie Wet unabhängig voneinander. **MS**
und **MH** wählen MIDI Solo und MIDI Harmonie. Die vier Schalter eines Platzes wirken nur
auf diesen Effekt. Sie schalten keinen der vier Hauptwege ein. Am ersten Platz sind die
beiden MIDI-Ziele gesperrt.

Ein **Effekt-Preset** tauscht die vier freien Plätze aus. Tonart, Voicing, die Wahl
zwischen A und B, die Geige und die Ausgangskanäle bleiben erhalten. Die drei
Werksketten richten sich an AS und AH. Ihre MIDI-Schalter starten aus.

| Werkskette | Signalweg und Spielweise |
|---|---|
| Geige pur | Korpus, EQ, Kompressor, Hall. Mit langen Tönen beginnen. Bei rauer E-Saite die Höhen im Korpusfilter vorsichtig absenken. |
| Gitarre clean | Korpus mit Zupfkontur, Kompressor, Chorus, Hall. Gezupfte Noten und kurze Bogenstriche arbeiten den Anschlag heraus. Für langes Legato die Zupfkontur zurücknehmen. |
| Gitarre verzerrt | Korpus, Verzerrung, EQ, Delay. Zuerst mit einer einzelnen Stimme, dann mit Quinte oder Oktave spielen. Bei dichten Akkorden Drive oder den Verzerrungsanteil im Harmoniekanal reduzieren. |

**Umstieg von 2.7.** Ein bestehender Sound behält seinen bisherigen Hall und
Crazy-Grains. Solange der alte Stereoausgang und die alten Bedieneinstellungen aktiv
sind, bleibt auch ihr gemeinsamer Raum erhalten. Im getrennten Vier-Bus-Betrieb hat jeder
Weg seinen eigenen Raum. Beim ersten Bearbeiten der freien Plätze werden aktive
Crazy-Grains und Hall mitsamt ihren Reglern und Zielen zu getrennten Effekten.
Die alte Hall- bzw. Granularsteuerung regelt jeweils das erste Exemplar. Weitere
Exemplare besitzen eigene Werte. Nach einem Umbau kann die neue Reihenfolge anders klingen.

### Regler im Einsatz

| Effekt | Einstellung für die Geige |
|---|---|
| Korpus | Mit Luftresonanz und Luftpegel die Fülle einstellen. Holz formt zwei Resonanzbereiche darüber. Steg und Präsenz verschieben und gewichten die obere Mittenfärbung. Piezo mildern dämpft hohe Bogengeräusche. Zupfkontur erhält den Tonanfang und senkt den gehaltenen Anteil ab. |
| Verzerrung | Drive erhöht die weiche Sättigung. Hochpass vor der Sättigung nimmt Trittschall zurück. Höhen danach dämpft scharfe Obertöne. Mit Ausgang den Pegel an den Bypass angleichen. |
| Fuzz | Drive führt in eine harte Begrenzung. Asymmetrie fügt gerade Obertöne hinzu. Mit Höhen und Ausgang den Anteil an den Bogenton anpassen. |
| Phaser | Tempo und Tiefe bewegen vier Allpässe. Mitte setzt den Frequenzbereich, Resonanz die Rückkopplung. Bei etwa halbem Mix werden die wandernden Kerben besonders deutlich. |
| Flanger | Tempo, Tiefe und Versatz bewegen eine kurze Verzögerung. Negatives Feedback kehrt die Rückkopplung um. Bei starkem Vibrato die Tiefe reduzieren. |
| Delay | Zeit und Feedback bestimmen Abstand und Zahl der Echos. Höhen dunkelt jedes Echo weiter ab. Ducking hält den Bogen im Vordergrund. Pingpong verteilt Wiederholungen im Panorama. |
| Auto-Wah | Empfindlichkeit, Startfrequenz und Hub passen den Filterweg an den Bogen an. Ein negativer Hub kehrt die Bewegung um. Resonanz, Attack und Release formen Ansprache und Rückkehr. |
| EQ | Bauch regelt den Bereich unter 300 Hz, Luft den über 5,5 kHz. Für näselnde Töne Mitten leicht absenken, die störende Frequenz suchen und mit Güte die Breite anpassen. |
| Kompressor | Schwelle und Verhältnis begrenzen Spitzen. Für Pizzicato den Attack verlängern. Bei Pumpen Release erhöhen. Aufholpegel gleicht den Lautstärkeunterschied aus. |
| Gate | Schwelle öffnet den Audioweg. Hysterese setzt die tiefere Schließschwelle. Attack kurz halten. Halten und Release überbrücken Bogenwechsel. Eine kleinere Absenkung lässt Restklang stehen. Die Erkennung hat eigene Schwellen. |
| Notch | Eine störende Resonanz über Frequenz, Güte und Absenkung gezielt zurücknehmen. Mit hohem Q beginnen. Dieser Filter im Effektweg arbeitet unabhängig vom Brummfilter der Erkennung. |
| Chorus | Tempo, Tiefe, Versatz und Breite formen eine bewegte zweite Klangschicht. Kleine Tiefe lässt das gespielte Vibrato hörbar. |
| Hall | Dauer, Vorlauf und Diffusion formen den Raum. Tiefen und Höhen begrenzen die Hallfahne. Ducking bringt die gespielte Linie nach vorne. |
| Crazy-Grains | Modus 0 bis 4 wählt Microloop, Grains, Granular, Multidelay oder Spiegel. Zeit, Repeat, Space und Aktivität formen die Partikel. Oktaven hält die Tonklasse, Ducking schafft Platz beim Spielen. |

### MIDI-Ziele und externe Klangerzeuger

MS und MH wirken auch bei ausgeschaltetem Audio. Crazy-Grains erzeugt kurze MIDI-Noten
mit Vorrang für die gespielten Stimmen. Die übrigen Effekte senden den **Mix** als
Controllerwert von 0 bis 127. Für den Klang dieser Controller ist das empfangende
Instrument zuständig. Vor dem Auftritt dessen MIDI-Zuordnung prüfen. Ein Wechsel des
Effekttyps setzt die MIDI-Ziele dieses Platzes zurück.

| Ziel | Controller |
|---|---|
| Hall, Chorus, Phaser | CC 91, 93 und 95 |
| Verzerrung, Fuzz, Flanger, Delay, Auto-Wah | Im Zielinstrument CC 20, 21, 22, 23 und 24 zuweisen. |
| EQ, Kompressor, Gate, Notch, Korpus | Im Zielinstrument CC 26, 27, 28, 29 und 30 zuweisen. CC 25 bleibt für Freeze frei. |

Mehrere Instanzen desselben Effekts teilen sich einen Controller. Pro Ziel zählt der
höchste Mix. Bei gemeinsamem MIDI-Kanal unterbleibt ein Controller mit unterschiedlichen
Solo- und Harmoniewerten, damit er die andere Stimme unbeeinflusst lässt. Getrennte Kanäle
oder die MPE Lower Zone erlauben die unabhängige Steuerung. Beim Abschalten eines Sendes
steht der zuvor ausgegebene Controller wieder auf null.

### Korpusmodell und Grenzen

Die Werkswerte sind musikalische Ausgangspunkte. Der Regler **Luftresonanz** verschiebt
auch die beiden Holzresonanzen. Im Geigenmodell liegen sie bei etwa 446 und 535 Hz, wenn
die Luftresonanz auf 270 Hz steht. Bei der Gitarreneinstellung mit 103 Hz liegen die
beiden Bänder bei etwa 205 und 286 Hz. Ein breites Präsenzband liegt für Geige zunächst
bei 2,4 kHz. Die Höhenabsenkung setzt um 5,3 kHz an. Der Regler **Zupfkontur**
vergleicht eine schnelle und eine langsame Hüllkurve. Dadurch bleibt der Anschlag
hervorgehoben, während ein langer Bogenstrich weiter hörbar ist.

Ein Stegtonabnehmer liefert ein anderes Signal als ein Mikrofon im Raum. Die tatsächliche
Übertragung hängt von Instrument, Einbau, Richtung und Abstand ab. Die Filter nähern
typische Färbungen an. Eine genaue Mikrofonabbildung erfordert eine Messung am jeweiligen
Instrument. Auch der Gitarrencharakter hängt von der Artikulation ab. Die Ketten verändern
keine Tonhöhe und erzeugen keine neuen gespielten Noten.

**Akustische Grundlagen.** Die Frequenzbereiche orientieren sich an
[Woodhouse, Signature modes and formants](https://euphonics.org/5-3-signature-modes-and-formants/)
und [Bissinger, JASA 2005](https://doi.org/10.1121/1.4781200).
Die Grenzen der Übertragung vom Steg zum Mikrofon erläutern
[Perez Carrillo u. a., JASA 2008](https://doi.org/10.1121/1.2934993).
Zum Gitarrenklang siehe [UNSW, How does a guitar work?](https://newt.phys.unsw.edu.au/music/guitar/guitarintro.html),
[Smith, Soft Clipping](https://ccrma.stanford.edu/~jos/pasp/Soft_Clipping.html),
[Smith, Cabinet Filtering](https://ccrma.stanford.edu/~jos/pasp/Cabinet_Filtering.html)
und [Herbst, Music Perception 2019](https://doi.org/10.1525/mp.2019.36.4.335).
Die konkreten Mischanteile und Zeitkonstanten sind Abstimmungen von VioLogic.
