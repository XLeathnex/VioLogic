## Erweiterung 2.6 · Stimmen, Hall und Bühnenbetrieb

Die Testsuite umfasst in Version 2.6 **252 Testgruppen** sowie die separaten
CTest-Ziele für Protokoll und Publisher. Gegenüber 2.5.1 bleiben beim synthetischen
Vergleich mit Werkseinstellungen die Ereignislisten und Stereo-WAVs bei 44,1 und
48 kHz bytegleich. Die Originalaufnahmen des Geigers standen dafür nicht zur Verfügung.

### Ein Taster für den nächsten Akkord

Neben **Harmonie halten** wählt man **Hold** oder **Step**. Das Sound-Preset sichert
`freezeStepMode`. Der gehaltene Akkord und die Stellung des Fußtasters sind Laufzeitdaten.
Bei Hold friert der erste Druck ein, der zweite gibt frei. Bei Step übernimmt ein Druck den
gerade erkannten Akkord. Während einer Pause löst er die Harmonie. Der nächste Ton wird frei
gespielt, bis man erneut drückt. Die frühere Zeitmessung entfällt.

Für einen Momenttaster am Eingang *ChordsMidi* die Funktion „Freeze Harmonie“ auf Kanal 1
und CC 25 legen. 127 löst einmal aus. Erst 0 gibt den nächsten Druck frei. Die Zahl der
Übernahmen erreicht die Ausgabestufe selbst dann, wenn der boolesche Schalter durchgehend
an bleibt. Die Ausgabestufe beendet die bisherigen MIDI-Noten, der Harmonizer blendet zum
neuen Klang über. Nach einem Druck in Stille bestätigt der Audiothread das Ende an die Oberfläche.

### Was beide Ausgänge teilen

**Harmonie-Offset** skaliert ausschließlich die Begleitung. Bei −30 % bekommt sie den Faktor
0,7. Die Melodie und ihre unverschobene Kopie bleiben gleich laut. In Standard-MIDI betrifft
das die Anschlagstärke. Ein Dynamik-Controller wirkt auf den gesamten Kanal und darf deshalb
nur abgesenkt werden, wenn dort kein Grundton mitspielt. In der MPE Lower Zone haben die
Begleitstimmen eigene Kanäle. Die hörbare Lautstärke eines MIDI-Instruments hängt zusätzlich
von dessen Reaktion auf Anschlagstärke und Controller ab.

Der Audio-Harmonizer bezieht seine Tonhöhensteuerung aus `NoteTracker::outputPitch()`.
Für die Korrektur in Halbtönen gilt nach der einstellbaren Glättung noch eine Zeitkonstante
von 5 bis 25 ms. Ein bestätigter neuer Anschlag übernimmt seinen Zielwert unmittelbar.
Die Oktavsperre hält die letzte Korrektur fest. Bei einem vom Sprungschutz abgefangenen
Sprung blenden die Stimmen zusätzlich aus. Die Diagnose ergänzt pro Hop vier Byte. In `tracking.csv` stehen
`AudioHarmTargetRatio` für das Frequenzverhältnis der ersten verschobenen Stimme
(1 bei reinem Unisono, 0 ohne Ziel) und `AudioHarmJumpHoldActive` für den Sprungschutz.

Die **Leersaiten-Dämpfung** prüft nach der Doppelgriffkorrektur, ob die vorige leere Saite
allein wieder hervorgetreten ist. In ihrem kalibrierten Abklingfenster kann der Detektor so
einen Nachschwinger melden, obwohl der Bogen die Saite längst verlassen hat. Der Kammfilter
misst, wie viel vom Signal nach Entfernen dieser Saite übrig bleibt. Ein neuer Strich hebt
die Sperre über die Re-Trigger-Schwelle auf. Stärke 0 lässt die Tonentscheidung unverändert.
Der zweite Ton eines Doppelgriffs wird ebenfalls geprüft.

### Krächz-Filter und Klangräume

Der **Krächz-Filter** läuft hinter dem Piezo-EQ im Eingang der Effektstimmen. Ein Hann-Fenster
mit 512 Abtastwerten und 50 % Überlappung misst die spektrale Flachheit von 1,5 bis 6 kHz.
Periodizität und eine stabile Grundfrequenz erhöhen den Vertrauenswert. Ein geschützter
Sprung senkt ihn. Unterhalb der Schwelle wächst die Dämpfung weich bis 24 dB an, mit 3 ms
beim Absenken und 60 ms bei der Rückkehr. Dazu sinkt die Grenzfrequenz des Höhenfilters
von 6 auf 2,8 kHz. Die Rumpelsperre setzt bei 92 % der tiefsten Saitenfrequenz an.
Der angezeigte Ausschlag folgt der tatsächlichen Dämpfung. Direktzweig und MIDI-Erkennung
erhalten weiterhin ihr eigenes Signal.

In **Hall / Crazy-Grains** lässt sich eine Klangfarbe ausprobieren, ohne die Tonart,
Erkennung oder Stimmenverteilung zu wechseln. Die vier Tasten setzen Effektparameter.
Die persönlichen Änderungen bleiben nach dem Speichern im Sound-Preset erhalten.

| Ausgangspunkt | Spielidee | Dauer |
|---------------|-----------|-------|
| Holzsaal | Kurze Striche mit Platz dazwischen, um die Diffusion zu hören | 1,65 s |
| Glasregen | Pizzicato oder Staccato zerfällt in kurze, hoch und tief versetzte Partikel | 2,85 s |
| Polarlicht | Einen Ton stehen lassen und absetzen. Die Stereo-Wolke öffnet sich in der Pause | 7,30 s |
| Zeitspiegel | Kurze Akzente werden rückwärts wiedergegeben und laufen in den Hall | 5,20 s |

Vier Allpässe pro Seite verteilen die Anschläge vor einem Feedback-Netz aus acht
modulierten Verzögerungsleitungen. Ein gemeinsamer Rückweg verarbeitet die Stimmen und
den Space-Anteil der Partikel. **Ducking** schafft beim Spielen Platz für den nächsten
Strich. Die Zeitwerte für Überlappung und Ausklingen steuern bei aktivem Hall die
Hüllkurve des Rückwegs. Die MIDI-Ausgabe behält ihre Note-Off-Steuerung. Bei alten
Presets bleiben der diffuse Hall und Crazy-Grains aus. So bleiben die bisherigen
Schleifen für Überlappung und Ausklingen erhalten.

**Crazy-Grains** kennt Microloop, Grains, Granular, Multidelay und eine rückwärts laufende
Variante. Time liegt zwischen 15 und 500 ms. Repeat steuert Wiederholungen, Mix mischt die
Partikel zu und Space speist denselben Hall. Bling-Bling verändert Dichte, Stereoverteilung,
Einsatzabstände und Tonhöhenwahl. „Nur Oktavsprünge“ bewahrt die Tonklassen bei wechselnder
Auto-Scale. Ein Pedal auf Bling-Bling kann aus einem ruhigen Klang eine bewegte Fläche machen.

### Akkordwahl und MIDI-Instrumente

**Smart Voicing** legt Dreiklang, Sus2, Sus4, Septakkord, Nonenakkord oder add9 in die
aktive Skala. Die gespielte Note kann Grundton oder oberste Stimme sein. Die Dynamikoption
nimmt Septime und None erst bei ausreichendem RMS-Pegel hinzu. Die Stimmführung prüft
Umkehrungen und minimiert die Summe der zurückgelegten Halbtonschritte. Drop-2 verlegt die
zweithöchste Stimme eine Oktave nach unten. Audio und MIDI nutzen dieselbe Auswahl.

Für ein Instrument mit **MPE Lower Zone** legt die App auf Kanal 1 per RPN 6 die 15
Member-Kanäle fest. RPN 0 richtet den Pitch-Bend-Bereich der Member auf ±48 Halbtöne ein.
Jede aktive Note erhält einen freien Kanal zwischen 2 und 16. Das zugehörige Note-Off
geht an denselben Kanal. Sind alle Kanäle belegt, haben ausklingende Stimmen beim Freigeben
Vorrang. Das Vibrato der Melodie bleibt auf ihrem Kanal. Der RMS-Pegel liefert Channel
Pressure, die Klanghelligkeit auf Wunsch CC 74. Bei einem Wechsel des Ausgabemodus enden
laufende Stimmen. Bestehende MPE-Presets behalten ihre bisherige Kanalaufteilung.

### MainStage über BlackHole

Am Mac in Audio-MIDI-Setup die gewünschte Rate von BlackHole prüfen. In MainStage den
BlackHole-Eingang und das physische Interface als Ausgang verwenden. In VioLogic BlackHole
als Ausgang wählen. Der Direktmonitor geht aus und bleibt gesperrt. Wenn die Geige
zusätzlich in MainStage trocken anliegt, auch „Grundton in Harmonien“ ausschalten, um
keine bewusst hinzugefügte unverschobene Stimme mitzumischen.

Für den Bühnentest bei niedriger Abhörlautstärke mit 128 Samples beginnen. Anschließend
64 Samples mit der höchsten verwendeten Stimmenzahl und langem Hall prüfen. Bei 48 kHz
entspricht ein Puffer 2,67 bzw. 1,33 ms. Zu dieser Zeit kommen weitere Puffer der Kette,
die Tonerkennung, der Harmonizer und das Interface. Eine Prüfung mit dem eigenen
Tonabnehmer, BlackHole und dem tatsächlichen MainStage-Konzert bleibt erforderlich.
