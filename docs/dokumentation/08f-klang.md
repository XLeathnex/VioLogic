## Klang und getrennte Ausgänge in 3.0 {.neue-seite}

### So vergleichst du den Harmonizer

Lade einen vertrauten Klang und schalte für den Vergleich zunächst die Effekte
in den Plätzen 2 bis 5 aus. Halte einen leisen Ton, wechsle zwischen **A** und
**B** und spiele dann kurze gezupfte Töne. Lass die Lautstärke dabei gleich.
Bei starkem Krächzfilter wird der Unterschied im Ansatz besonders deutlich.

**A** verwendet die bisherige Klangberechnung. Ältere Presets starten in A.
Bei unveränderten Ausgängen und Effekten bleibt auch der gemeinsame Hallweg
von 2.7 erhalten. Die Erkennung und MIDI-Ausgabe sind für A und B gleich.

**B** blendet die Klangberechnung innerhalb von 20 ms um. Bei unsicherer
Übereinstimmung der Schwingungen folgt die Tonverschiebung stärker dem
erwarteten Periodenanfang. Feinere Zwischenwerte glätten die Überblendungen
der einzelnen Wellenstücke. Beim Doppelgriff interpoliert B die Abtastwerte
der Oktavstimmen kubisch. Die beiden Saiten werden gemeinsam verschoben.
Eine getrennte Formantkorrektur je Saite ist in diesem Modus weiterhin
nicht möglich.

Mit aktivem **Krächzfilter** öffnet B bei einer deutlich periodischen Note
schneller. Das erhält mehr vom Anzupfen. Bei auffällig starken Obertönen
um 3,9 kHz dämpft B die verschobenen Stimmen in diesem Bereich dynamisch um
bis zu 3,1 dB. Die Dämpfung ist für beide Stereoseiten gleich. Direktsignal
und unverschobene Grundstimme bleiben von dieser Korrektur ausgenommen.

**Messbeispiel.** Beim synthetischen D4 mit maximaler Filterstärke und
Schwelle war der Ansatz in den ersten 40 ms in B rund 10,6 dB kräftiger.
Beim gehaltenen Ton betrug der Pegelunterschied bei 44,1 und 48 kHz jeweils
unter 0,2 dB. Das sind Vergleichswerte für dieses Testsignal. Wie deutlich
der Unterschied am Instrument ausfällt, hängt auch vom Tonabnehmer und von
der Bogenführung ab.

### Welche Signale an den Ausgängen anliegen

Der erste Platz bleibt für die Geige und den Harmonizer reserviert.
**AS** wählt die Verarbeitung der Solostimme, **AH** die erzeugte Begleitung.
Bei 0 % Mischung hörst du auf dem Soloweg die unbearbeitete Geige und auf
dem Harmonieweg Stille. Bei 100 % hörst du beide ausgewählten Wege mit
voller Bearbeitung. Ohne AS läuft die Solostimme am ersten Platz vorbei.
Ohne AH entfällt die Begleitung.

| Ausgang | Inhalt |
|---|---|
| Solo Dry | Geige mit Eingangsverstärkung, vor der Klangbearbeitung |
| Solo Wet | Solostimme nach Platz 1 und den für AS gewählten Effekten |
| Harmonie Dry | Erzeugte Stimmen nach Platz 1 mit Stimmenpegel, Panorama und Pegelbegrenzung |
| Harmonie Wet | Begleitung nach den für AH gewählten Effekten der Plätze 2 bis 5 |

Die bearbeitete Solostimme nutzt Piezo-Entschärfung, Krächzfilter, Saitenpegel
und Höhenbegrenzung. Sie behält die gespielte Tonhöhe. Der Vorfilter der
Tonhöhenerkennung wirkt auf keinen der vier Ausgänge. Die übliche Stereosumme
setzt sich bei getrennter Verarbeitung aus den beiden Wet-Wegen zusammen.
Eine gemeinsame Spitzenbegrenzung schützt diese Stereosumme. Prüfe trotzdem
den Pegel der einzelnen Wege, wenn du mehrere auf denselben Anschluss legst.

Wähle die Anschlüsse in den globalen Audioeinstellungen. Wenn du die Geige
direkt am Mischpult abhörst, schalte den Soloweg in VioLogic aus, damit der
Ton nur einmal ankommt. Ältere Send-Presets können auch bei ausgeschaltetem
Soloweg einen reinen Hall- oder Granularanteil zurückgeben.

### Stimmen und MIDI

Die Stimmenregler zählen die Begleitstimmen ohne den gespielten Grundton.
Beim Doppelgriff teilen sich beide Saiten die Regler der jeweiligen Oktave.
Das Panorama gilt für Audio. In der Mitte bleibt die automatische Verteilung
erhalten. Der Stimmenpegel beeinflusst bei MIDI die Anschlagstärke neuer
Begleitnoten. Stummschalten beendet auch bereits gesendete Noten dieser
Stimme. Der Empfänger bestimmt, wie laut eine Anschlagstärke klingt.

### Effektketten separat speichern

Mit dem Effekt-Preset wechselst du nur die Plätze 2 bis 5 samt Zielen und
Reglerwerten. Platz 1, Tonerkennung, Saitenkalibrierung, Stimmen, MIDI-Ausgänge
und Geräte bleiben erhalten. So kannst du dieselbe Kette mit mehreren
Geigen-Presets ausprobieren.

| Werksklang | Effektfolge |
|---|---|
| Geige pur | Dezente Korpusfärbung, Entzerrung, sanfte Kompression und kurzer Hall |
| Gitarre clean | Gitarrenkorpus, Kompressor, Chorus und Hall |
| Gitarre verzerrt | Gitarrenkorpus, Verzerrung, Entzerrung und Echo |

Ein Stern zeigt Änderungen an der gewählten Kette. **Speichern** legt bei
einem Werksklang eine eigene Kopie an. Bei einer eigenen Kette fragt VioLogic
vor dem Überschreiben nach. Über **…** kannst du eine zweite Fassung sichern,
eine eigene Kette umbenennen oder nach Bestätigung löschen. Umbenennen lässt
ungesicherte Klangänderungen offen. Löschen ändert den gerade gespielten Klang
nicht. Die eigenen Dateien liegen im Unterordner `Effekt-Presets` der
VioLogic-Einstellungen.
