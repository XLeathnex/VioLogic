## VioLogic 3.0 im Einsatz {.neue-seite}

### Erster Ton

1. **Eingang** öffnen. Über den Gerätenamen die Audio-Einstellungen aufrufen,
   die Geige und den Eingangskanal auswählen. Bei einer analogen Rückkopplung
   zuerst den Abhörweg schließen. Für einen niedrigen Zeitversatz mit 44,1 kHz
   und 128 Samples beginnen, sofern das Interface diese Kombination unterstützt.
2. Kräftige Bogenstriche spielen. Der Spitzenpegel sollte unter 0 dBFS bleiben.
   Der Effektivwert RMS zeigt die mittlere Stärke des Signals. Beide Anzeigen in
   Eingang beziehen sich auf das Signal nach der Eingangsverstärkung.
3. **Erkennung** einschalten. **Audio Solo** schaltet die gespielte Geige auf
   den Audioausgang. **Audio Harmonie** ergänzt die Stimmen. Wer die eigene
   Geige bereits über das Interface hört, prüft zuerst mit ausgeschaltetem
   Audio Solo, ob die Stimmen allein genügen.
4. **Effekte** öffnen und das Effekt-Preset **Geige pur** wählen. Die drei
   Werksketten belegen die vier freien Plätze und ändern keine globalen Schalter.
   Die Schaltfläche Speichern neben dem Effekt-Preset speichert die Kette in einem
   eigenen Ordner. Speichern neben dem Sound-Preset in der Kopfzeile speichert den
   vollständigen Sound einschließlich der Effektkette.
5. Mit dem ersten Platz zwischen **A Original** und **B Neu** wechseln. Beide
   nutzen dieselben Regler. Der Regler für Höhen und der Formantenregler bearbeiten
   je einen Stützpunkt bei A4. Die übrigen Punkte bleiben erhalten. Für andere
   Tonhöhen das Fenster **Klangkurven** öffnen. Bei einer vollen Kurve muss dort
   zuerst Platz für den neuen Punkt geschaffen werden.

### Sechs Bereiche unter einer gemeinsamen Live-Anzeige

Die Anzeige mit Tonhöhe, Pegel, Intonation, Akkord und Verlauf bleibt über den
sechs Bereichen stehen. Die vier Hauptschalter bestimmen, welche Ausgaben grundsätzlich
möglich sind. Jeder Effektplatz entscheidet zusätzlich, welche dieser Signale er bearbeitet.
Bei ausgeschalteter Erkennung bleiben alle Ausgaben stumm. Die Freeze-Anzeige gibt mit
einem Klick beide gehaltenen Stimmen frei. **Hold** hält den Akkord bis zum nächsten
Druck. **Step** übernimmt beim nächsten Druck den neuen Akkord. Die Mute-Toleranz
bestimmt, wie lange Step auf einen Bogenansatz warten darf.

| Bereich | Häufiger Handgriff |
|---|---|
| Eingang | Quelle wählen, Verstärkung und Pegel prüfen, Solo abhören. |
| Erkennung | In- und Out-Schwelle passend zur Geige setzen. Unter Tracking-Filter die Leersaiten-Dämpfung einstellen. Ansprache, Artikulation und die MIDI-Dynamik vergleichen. |
| Filter | Tiefes Rumpeln, sehr hohe Störanteile oder Netzbrummen von der Tonhöhenerkennung fernhalten. Alle drei Filter starten aus. |
| Tonart | Die feste Tonart oder den Startpunkt für die Automatik wählen. Über die Harmonie-Quelle auf externe Akkorde wechseln. |
| Harmonie | Voicing wählen und die Intervalle im zugehörigen Editor bearbeiten. Die nummerierten Tasten schalten einzelne Stimmen stumm. Der Panoramawert verschiebt sie relativ zur Stereoverteilung. |
| Effekte | Im ersten Platz die Klangformung bearbeiten. Die weiteren vier Plätze bieten jeweils eigene Effektparameter, Zielschalter und einen Mischregler direkt in der Übersicht. |

### Vier Stereo-Busse

**Einstellungen → Audio** verwaltet das Ausgabegerät und die Kanäle gemeinsam für alle
Sounds. Die bisherige Stereosumme bleibt voreingestellt. **Vier Stereo-Busse**
schaltet auf getrennte Ausgänge um. Jedes Stereopaar lässt sich auch als zwei
Einzelkanäle zuweisen. Ein ausgeschalteter Kanal bleibt stumm.

| Signal | Beispiel | Abgriff |
|---|---|---|
| Solo Dry | 1 und 2 | Direkter Eingang mit Eingangsverstärkung, ohne Filter oder Effekte. |
| Solo Wet | 3 und 4 | Klangformung ohne Formantenkorrektur und alle auf AS geschalteten Effekte. |
| Harmonie Dry | 5 und 6 | Summe der Stimmen einschließlich Formanten und Klangformung, vor den vier freien Plätzen. |
| Harmonie Wet | 7 und 8 | Summe der Stimmen nach allen auf AH geschalteten Effekten. |

Beim Einmessen hörst du die Beispiele bei aktiver Matrix nur über die Ausgänge von
**Solo Wet**. Ist dort kein verfügbarer Kanal zugewiesen, beginnt die Aufnahme ohne Beispiel.

Wenn beide Seiten eines Busses denselben Kanal belegen, bildet VioLogic daraus Mono.
Wenn mehrere Busse einen Kanal verwenden, erscheint ein Hinweis und die Signale werden
addiert. Bei parallelen Dry- und Wet-Wegen auf demselben Lautsprecher auf Pegel und
Phasenauslöschungen achten. Bei virtuellen Ausgängen vor dem Einschalten prüfen, welche
Signale das Zielprogramm zurückschickt. Im Vier-Bus-Betrieb übernimmt Solo Dry bei
Bedarf die Funktion des separaten VMP-Direktsignals.

### Sprache und Ansicht

**DE** wechselt zu Englisch, **EN** zurück zu Deutsch. Unten wechselst du zwischen
der Standardansicht **Klassisch Pur** und **Klassisch** mit stärkerer Hervorhebung.
Sprache, Ansicht und Ausgangsmatrix bleiben beim Laden eines Sound-Presets erhalten.

### Prüfung der Version

274 Kerntestgruppen prüfen unter anderem Erkennung, Klang, Pegel, Filter, Effekte und
die Matrix bis Kanal 16. Der Selbsttest prüft Schalter, gespeicherte Ausgänge und
Effekt-Presets. Die Layoutprüfung umfasst alle sechs Bereiche. Prüfe vor dem Auftritt
das Zusammenspiel von Instrument und Audio-Interface.

### Bedienkonzept und technische Umsetzung

`Studio` verteilt die Regler auf sechs Bereiche. Zustände und MIDI-Bindungen bleiben
in `MainComponent`. `RackPanel` bearbeitet eine Kopie des gewählten Platzes.
`BusPanel` sichert die Kanäle in `SettingsStore`. `BusMixer` liest die Zuordnung als
atomaren Wert, ordnet den physischen Kanälen die aktiven Ausgabepuffer zu und
blendet in sieben Millisekunden zur neuen Zuordnung über.

Die Anordnung folgt den Hinweisen von Apple zu
[macOS](https://developer.apple.com/design/human-interface-guidelines/designing-for-macos)
und [Schiebereglern](https://developer.apple.com/design/human-interface-guidelines/sliders).
Mischwerte und Klangparameter lassen sich am Zahlenfeld eingeben. Der Griff der
Effektplätze bietet zusätzlich zum Ziehen ein Menü für die Reihenfolge. Das entspricht
dem [W3C-Hinweis zur Bedienung ohne Ziehen](https://www.w3.org/WAI/WCAG22/Understanding/dragging-movements.html).
