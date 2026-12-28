## Erweiterung 2.5 · VMP und Direktmonitor

Über **Einstellungen → VMP** öffnet die App die virtuelle Quelle *VioLogic VMP*. Der bisherige
Port, die Kalibrierung, die Latenz der Erkennung, die Einstellungen des Updaters und das
App-Bundle bleiben erhalten. Am Ziel nur eine Quelle für die Melodie auswählen. Vor der ersten
Probe die Instrumentenlautstärke reduzieren. Der Testimpuls sendet ein kurzes A4 auf Kanal 1.

### Konfiguration und Grenzen

Die zusätzlichen Schalter `vmp` und `vmpContext` sind globale Eigenschaften in
`SettingsStore`, beide anfangs aus. Die Tonart stammt je nach Auswahl aus der festen Skala,
dem Auto-Scale-Messwert oder einer aktiven externen Akkordskala. Der Akkord selbst kommt nur
aus dem gültigen Kontext von `ChordTracker`. Unsichere Quellen liefern unbekannte Werte.
Die Anzeige „Port offen“ bestätigt eine virtuelle Quelle, keine Anmeldung eines Empfängers.

Im regulären Build steht Standard-MIDI zur Verfügung. SysEx setzt eine zugewiesene
Hersteller-ID voraus. Nur für einen privaten Versuch kann man beide Programme mit
`-DVMP_ID=125` konfigurieren. Ein solches Paket darf nicht veröffentlicht werden.
Der genaue Vertrag steht in `docs/protocol/VMP-1.0.md`.

### Datenweg

Nach dem normalen MIDI-Versand spiegelt `VmpPort::capture` die Hauptstimme. Die SPSC-Ringe
haben Platz für 2048 kurze Ereignisse und 128 Beobachtungen. Im Standard-MIDI für Melodie
und Harmonie getrennte Kanäle wählen. Auf einem gemeinsamen Kanal bleibt der zusätzliche
Melodiepfad gesperrt. **MPE alt** hält den festen Harmoniekanal für die Harmonie frei.
In der **MPE Lower Zone** kann derselbe Kanal nacheinander Melodie und Harmonie tragen.
Deshalb kennzeichnet `MpeOutput` jedes Harmonieereignis intern mit `MidiEvent::harmony`.
`melody()` lässt nur die Melodie und die zugehörigen Steuerdaten einschließlich der
Zoneneinrichtung durch. Über MIDI gehen nur die zwei oder drei Nutzbytes aus `bytes[3]`.

Der Worker verarbeitet Noten vor Kontext, merkt sich seine offenen Noten und beendet sie beim
Wechsel. Ein Überlauf erhöht den Zähler und beginnt eine neue Sitzung. Pro Kanal merkt sich
der Audiothread das letzte bestätigte Melodie-On mit Anschlag und den Bend. Sobald 32 Plätze
frei sind, kann er noch aktive Stimmen damit wieder einsetzen. `Publisher` prüft
10-ms-Beobachtungen, meldet Pausen ab 300 ms und ein Ende nach 950 ms. Kürzere Lücken trennen
die Phrase nicht. Der Pegel dient als Ausdrucksmaß. Vibrato wird erst nach vier plausiblen
Richtungswechseln gemeldet. Die Geste für ein Glissando setzt die vorhandene Gleit-Sperre voraus.
Nicken und Schütteln stammen aus den eingeschalteten Kameraaktionen. Treffen beide vor dem
nächsten Worker-Durchlauf ein, wird die letzte Geste gesendet. Kein Rückkanal, keine automatische Tempo- oder Artikulationsbestimmung.

### Direktmonitor

Bei eingeschalteter Erkennung und ausgeschaltetem Harmonizer kann der erste aktive Eingang
direkt auf dem gewählten Ausgangspaar liegen. Nur nach Prüfung des Rückwegs aktivieren.
Die Einstellung gilt bis zum Beenden. Der Harmonizer hat Vorrang. Bei Einmess-Aufnahmen
bleibt das Direktsignal aus. Im Diagnoseexport bezeichnen die Harmoniespuren weiterhin nur den
Harmonizer. Die Abnahme mit getrennten Audiogeräten und MainStage steht aus.

Bei BlackHole als gewähltem oder automatischem Ausgang schaltet VioLogic den Direktmonitor
aus und sperrt ihn. Auch der Harmonizer lässt das trockene Eingangssignal weg. Die eigene
Einstellung „Nur Harmoniestimmen (Wet)“ bleibt für andere Ausgänge erhalten. Nach dem Wechsel
auf ein anderes Gerät muss der Direktmonitor bei Bedarf erneut eingeschaltet werden.

### Automatische Prüfung

Zusätzlich zu den 236 Gruppen im bisherigen Testprogramm laufen zwei CTest-Ziele für das
Protokoll und den Publisher. `publisher_tests --dump` schreibt eine Merkmalfolge und einen zweiten Durchlauf mit einem synthetischen 220-Hz-Ton durch die Engine binär
auf die Standardausgabe. Der unabhängige Simulator steht unter `docs/protocol/simulator.py`.


### MIDI-Monitor ab 2.5.1

**Einstellungen → MIDI-Monitor → MIDI anzeigen** zeigt die letzten 160 Meldungen an den
beiden virtuellen Ausgängen, bei Bedarf nach Ausgang gefiltert. Die Liste zeigt an das
Betriebssystem übergebene Ereignisse, nicht deren Empfang. Die Statuszeilen machen
ausgeschaltete Ausgänge und bei VMP einen gemeinsamen Melodie-/Harmonie-Kanal sichtbar.
Bei VMP erscheinen auch vom Worker erzeugte Test- und Stoppmeldungen. VMP-Kontext wird
nur als Meldung ohne SysEx-Inhalt angezeigt. Die Rückmeldung an MIDI-Fernsteuerungen
und die separate Diagnose-Datei sind nicht Teil der Liste.

Der normale Sendepfad und der VMP-Worker speisen getrennte, begrenzte Warteschlangen mit
je 256 Einträgen. Das Fenster liest sie achtmal pro Sekunde. Eine volle Warteschlange
verwirft nur Anzeigeeinträge, nicht den MIDI-Versand; die Anzahl steht im Fenster.
Die Anzeige beginnt erst auf Wunsch. **Liste leeren** leert nur die Anzeige, **MIDI anzeigen**
aus oder das Verlassen der Seite stoppt und leert sie. Es gibt keine Speicherung in
Einstellungen, Presets oder Dateien.
