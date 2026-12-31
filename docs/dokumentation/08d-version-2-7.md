## Erweiterung 2.7 · Vom Bogenansatz bis zur Klangfläche {.neue-seite}

### Erstes Spiel mit dem Update

1. **Step testen.** Wähle neben „Harmonie halten“ den Modus **Step**. Lege unter
   MIDI-Steuerung „Freeze Harmonie“ auf CC 25. Spiele einen Ton und tritt gleichzeitig.
   Lass den Fuß wieder los und streiche weiter. Die Begleitung bleibt stehen. Tritt in
   einer Pause erneut und warte kurz. Der Akkord endet nach der Mute-Toleranz.
2. **Harmonie eingrenzen.** Wähle unter **Smart Voicing** den Dreiklang. Gib sus4 und
   add9 frei. Spiele eine kurze Folge erst bei 0 %, dann bei 66 % Klangfarbe. Achte auf
   den Moment, in dem die Melodie einen Vorhalt vorbereitet. Wähle danach **Powerchord**,
   um nur Grundton und Quinte zu hören. Auch bei voller Klangfarbe bleibt die Terz hier aus.
3. **Den Effekt hören.** Wähle **Hall / Crazy-Grains → Polarlicht** und als einziges Ziel
   **Audio · Solo**. Schalte den Audio-Harmonizer aus und höre deine Geige wie gewohnt
   direkt ab. VioLogic liefert nur den Effekt. Vergleiche bei
   gleicher Spielweise 30 %, 65 % und 100 % Space. Drehe danach das Grain-Ducking auf.
   Die Wolke tritt unter dem Bogen zurück und wächst in der Pause wieder an.
4. **MIDI getrennt abhören.** Wähle MIDI · Solo oder MIDI · Harmonien. Am Klangerzeuger
   muss CC 91 den Hall steuern. Verwende getrennte Kanäle, wenn nur eine Stimme Hall
   bekommen soll. Schalte Crazy-Grains ein und prüfe die zusätzlichen kurzen Noten.
   Im reinen MIDI-Betrieb sind die Regler für die Audioverarbeitung ausgegraut.

### Welche Werte mit dem Sound wechseln

| Bereich | Einstellung im Sound-Preset |
|---|---|
| Step | Mute-Toleranz unter Tracking-Filter, 0 bis 300 ms, ab Werk 100 ms. Bei 0 ms löst Stille sofort. |
| Smart Voicing | Dreiklang oder Powerchord, fünf Freigaben, Klangfarbe, Melodierolle, Register und Bass. |
| Effektziele | Audio und MIDI jeweils für Solo und Harmonien. Hall und Crazy-Grains verwenden dieselben vier Schalter. |
| Space | Die alten 0 bis 100 % entsprechen den ersten 30 %. Ältere Sounds werden beim Lesen einmalig umgerechnet. |
| Ducking | Hall und Crazy-Grains haben eigene Regler. Beim MIDI-Effekt sinkt die Anschlagstärke neuer Partikel. |
| Harmonie-Offset | −50 % halbiert die Amplitude der Audio-Begleitung. Die gespielte Note und ihre unverschobene Kopie behalten ihren Pegel. |

**Umstieg von 2.6.** Ältere Presets verwenden zunächst das Effektziel Audio · Harmonien.
Eine bisher fest gewählte Erweiterung wird zur Freigabe. Die Zeitwerte für Ausklingen
und Spielüberlappung entfallen. Für einen langen Nachhall den Hall im Sound-Preset
aktivieren. Vorhandene Presets bleiben lesbar. Erst beim Speichern werden die beiden
alten Felder aus der Datei entfernt.

**Auf der Bühne.** Am gemeinsamen MIDI-Kanal kann ein Controller nur den gesamten
Klang regeln. Der Offset verändert dort die Anschlagstärke der Begleitstimmen beim
nächsten Ton. Eigene Kanäle und die MPE Lower Zone ermöglichen unabhängige Dynamik.
Wie laut das Ergebnis klingt, bestimmt auch das empfangende Instrument.
