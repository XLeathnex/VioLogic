## VioLogic 3.1 im Einsatz {#praxis31 .neue-seite}

### Die Einschaltmatrix und Freeze

Oben links wählst du in der blauen **Audio**-Zeile und der orangefarbenen
**MIDI**-Zeile jeweils **Solo** und **Akkorde**. Grün bedeutet an, Rot aus.
Bei **Audio Solo + Akkorde** übernimmt der Akkordkanal auch die Solostimme.
Der separate Audio-Soloweg ist dann zum Phasenschutz gesperrt. Wähle im
Bereich **05 Akkorde** für den Audio-Kanal **Nur Akkorde**, wenn du beide
Wege getrennt schalten möchtest.

In der Zeile **Freeze** wählst du für jede Spalte **Hold** oder **Step**.
Der markierte Schalter zeigt den gewählten Modus. Ein Druck auf den bereits
gewählten Schalter löst die Funktion aus. Du kannst auch einen zugewiesenen
MIDI-Taster verwenden. Im Diagramm erscheinen **CHORD FREEZE** und darunter
**SOLO FREEZE**, sobald die jeweilige Stimme gehalten wird.

- **Hold** hält das gerade Gespielte bis zum nächsten Druck. In einer Pause
  wartet Hold auf den nächsten Ton.
- **Step** übernimmt mit jedem Druck den aktuellen Ton oder Akkord. Drücke
  während einer Pause, um ihn freizugeben. Spielst du innerhalb der
  Mute-Toleranz weiter, übernimmt Step stattdessen den neuen Klang.
- In **02 Erkennung** stellst du die Mute-Toleranz für Solo und Akkorde
  einzeln ein. Beginne mit 100 ms. Wenn du das Pedal häufig kurz vor dem
  Bogenansatz drückst, verlängere die Zeit etwas. Mit 0 ms gibt Step den
  gehaltenen Klang in einer Pause sofort frei.

Für eine Melodie über einem stehenden Akkord schalte **Audio Solo** und
**Audio Akkorde** ein. Spiele den Ausgangston und drücke in der Spalte
**Akkorde** auf das markierte **Hold**. Spiele die Melodie weiter. Ein
zweiter Druck auf **Hold** gibt den Akkord wieder frei. Bei getrennter
Audioausgabe hörst du den gehaltenen Soloton auf **Solo Wet**. Auf
**Solo Dry** bleibt das Eingangssignal hörbar.


### Eingang, Erkennung und Filter

- In **01 Eingang** stellst du die Lautstärke der Geige und die Schwellen für Beginn und Ende einer Note ein. Lege die Out-Schwelle etwas tiefer als die In-Schwelle, damit der Ton am Bogenende ausklingen kann.
- In **02 Erkennung** findest du die Ansprache, die beiden Step-Zeiten, Tonhöhe und Dynamik. **MIDI-Einstellungen** öffnet die Seite **MIDI-Steuerung**. Dort ordnest du Solo und Akkorden die Kanäle zu und wählst bei Bedarf MPE.
- In **03 Filter** siehst du die Eingriffe in der Reihenfolge des Signalwegs. In **04 Tonart** legst du fest, welche Skala und welche Akkordquelle VioLogic verwendet.

| Bereich | Was du hörst oder siehst |
| --- | --- |
| Erkennung · Frequenzfilter | Der Brummfilter dämpft etwa 50 Hz. Eine höhere Güte verengt das Frequenzband. Danach folgen Hochpass und Tiefpass. Diese Filter wirken nur auf die Tonerkennung. |
| Audio · Störfilter | Die Rumpelsperre mindert tiefe Griffgeräusche vor dem Harmonizer. Der Krächzfilter dämpft raue und instabile Abschnitte. Der Balken zeigt seine momentane Aktivität in Prozent. Solo Dry bleibt unbehandelt. |
| MIDI + Akkorde · Tracking | Anstreich-Schutz und Oktavsprung-Sperre prüfen zweifelhafte Oktaven. Beim Sprungschutz bestimmst du Intervall, Fenster und Sperrzeit. Die Überbrückung fängt kurze Erkennungslücken ab. |
| MIDI + Akkorde · Saiten | Die Leersaiten-Dämpfung unterdrückt nachklingende Saiten. Mit Stärke und Abklingfenster legst du den Eingriff fest. Re-Trigger bestimmt, wie leicht ein neuer Bogenansatz die Saite wieder freigibt. |

**Theoretische Latenz** ist eine Schätzung in Millisekunden. Bei einem erkannten Ton fließen dessen Frequenz, die Ansprache und das Analysefenster in den Wert ein. Ohne Ton gilt A4 als Beispiel. Die Audio-Akkorde enthalten zusätzlich die Verarbeitung des Harmonizers. Meldet der Treiber Zeiten, berücksichtigt VioLogic den Eingang und für Audio auch den Ausgang. **DSP** kennzeichnet die reine Verarbeitung. Externe MIDI-Instrumente, weitere Plug-ins und die Schalllaufzeit zum Ohr können die tatsächliche Verzögerung erhöhen.

Beim ersten Laden eines alten Presets mit ausgeschaltetem Krächzfilter bleibt eine bisher inaktive Rumpelsperre aus. Anschließend lassen sich beide Filter getrennt speichern.

### MIDI- und Audio-Akkordkanal

Im Tab **05 Akkorde** legst du für Audio und MIDI getrennt fest, was auf dem jeweiligen Akkordkanal zu hören ist. In der Matrix oben links schaltest du die Ausgänge ein und aus. Die Nummern der beiden MIDI-Kanäle stehen in den Einstellungen.

| Auswahl | Audio | MIDI |
| --- | --- | --- |
| **Solo + Akkorde** | Die gespielte Note erklingt zusammen mit den Begleitstimmen. VioLogic sperrt den separaten Audio-Solo-Ausgang, damit sich die Geige nicht mit einer zweiten Kopie überlagert. | Der Akkordkanal enthält die gespielte Note auch bei ausgeschaltetem MIDI-Solo. |
| **Nur Akkorde** | Der Akkordkanal enthält nur die Begleitstimmen. Audio-Solo lässt sich in der Matrix separat einschalten. | Der Akkordkanal enthält nur die Begleitstimmen. MIDI-Solo bleibt unabhängig schaltbar. |

Beide Offsets reichen von **−50 % bis 0 %**. Bei −50 % halbiert VioLogic den Audiopegel der Begleitstimmen bzw. deren MIDI-Anschlagstärke. Die gespielte Note behält ihren Pegel. Der Audio-Offset wirkt ausschließlich bei **Solo + Akkorde**. Unter **Nur Akkorde** bleibt der Wert für die nächste Umschaltung gespeichert. Für getrennte Ausgänge eignen sich beispielsweise **Audio · Nur Akkorde** bei aktiviertem Audio-Solo und **MIDI · Solo + Akkorde** bei deaktiviertem MIDI-Solo.

#### Signalweg für getrennte Akkordkanäle (R4k)

`OutputStage::voicesFor` ermittelt die Begleitstimmen aus Tonart und Voicing. Auf einem eigenen MIDI-Akkordkanal reserviert `rootInHarmony` bei **Solo + Akkorde** einen der zehn Plätze für die gespielte Note, auch wenn sie in der Vorlage fehlt. Sind schon alle zehn Plätze belegt, gibt die Engine die verdrängte Begleitstimme separat an den Audio-Akkordkanal weiter. Teilen sich beide MIDI-Ausgänge dieselbe Kanalnummer, übernimmt bei ausgeschaltetem MIDI-Solo der Akkordkanal die gespielte Note. So hält Akkord-Freeze auch einen einzelnen Soloton nach dem Absetzen des Bogens. Bei aktivem MIDI-Solo führt die Solo-Spur den Ton. In beiden Fällen lässt `Engine::filterMidiOutputs` das gemeinsame Note-On/Note-Off-Paar genau einmal passieren. Für unterschiedliche Klänge sollten die Kanäle getrennt bleiben. MIDI-Controller wirken kanalweit. Sobald die gespielte Note mitläuft, senkt `harmonyOffset` auf diesem Kanal nur die Anschlagstärke der Begleitstimmen ab. In der MPE Lower Zone ist auch eine getrennte Dynamiksteuerung pro Note möglich.

`Engine::updateHarmonizerFrame` übernimmt die Begleitintervalle unabhängig von der MIDI-Ausgabe. `audioChordsWithSolo` fügt die gespielte Note im Audio-Akkordkanal hinzu, bei Freeze aus dem aufgenommenen Ton. Die Freeze-Schleife hat für diesen Ton einen eigenen Platz. Alle zehn Begleitstimmen behalten ihre Regler und bleiben beim Einfrieren hörbar. `audioChordsOffset` regelt die Begleitstimmen. Der Phasenschutz sperrt auch den direkten VMP-Monitor und den älteren Solo-Send zu Hall und Crazy Grains. Beim Umschalten blendet die Engine den Solo-Rückweg nach den Effekten in 10 ms aus, damit auch laufende Echos verstummen.

#### Ältere Klänge

Ein Preset ohne aktiviertes `splitChordChannels` behält zunächst seine bisherige Stimmverteilung und den gemeinsamen Offset. Beim ersten Umschalten einer Ausgangsspur oder Bearbeiten von Kanalinhalt oder Offset übernimmt `Settings::splitChords()` die bisherige Solo-Zuordnung und kopiert den Offset einmalig für Audio. Ab dann gelten die zwei getrennten Einstellungen und der Audio-Offset ruht bei **Nur Akkorde**. Der MIDI-Offset behält den bisherigen Schlüssel `harmonyOffset`, damit vorhandene Controller-Zuweisungen weiter funktionieren.

### 06 Effekte

Links schaltest du jeden Platz am Einschaltsymbol ein oder aus. **Direkt / Effekt** mischt das bearbeitete Signal bei. Die vier Tasten wählen die Signalwege für diesen Platz. **AS** und **AA** stehen für Audio-Solo und Audio-Akkorde, **MS** und **MA** für MIDI-Solo und MIDI-Akkorde. Grün bedeutet aktiv, Rot aus, Grau nicht verfügbar. Ob der jeweilige Ausgang tatsächlich zu hören ist, bestimmst du oben links in der Matrix.

**01 Harmonizer** bleibt am Anfang der Kette und bearbeitet nur Audio. Klicke auf den Namen, um rechts die bisherigen Klangregler zu öffnen. Leuchtet der Punkt bei **Eingang · Trim** rot, senke den Trim. Mit **A Original** und **B Neu** vergleichst du beide Klangverfahren bei gleichen Einstellungen. Den Inhalt des Akkordkanals wählst du in **05 Akkorde**.

Jede Kurve hat einen eigenen Schalter. Ein Klick auf ihren Namen öffnet den Editor. Die rote Linie folgt dem gespielten Ton. Klicke, um einen Punkt zu setzen, ziehe ihn zum Verschieben oder lösche ihn per Doppelklick. **Standard** setzt nur die offene Kurve zurück. Auch ausgeschaltete Kurven lassen sich bearbeiten.

| Kurve | Wirkung |
| --- | --- |
| Formanten | Erhält Korpusresonanzen in den verschobenen Akkordstimmen. |
| High-Cut | Begrenzt die Höhen abhängig von der Tonhöhe im bearbeiteten Solo und in den verschobenen Stimmen. |
| Pegel | Gleicht Saiten im bearbeiteten Solo und im Akkordkanal aus. Unter der Kurve steht ein Regler pro Saite. Die Kurve gehört zum Geigen-Preset. |

**Crazy-Grains** und **Hall** lassen sich auf den Plätzen 02–05 wählen. Unter dem Effektnamen rechts findest du für jeden der beiden Effekte vier Werksklänge und eigene Presets. Zum Beispiel **Polarlicht** wählen, bei Crazy-Grains die Zeit verkürzen und **Speichern** anklicken. Die Kopie erhält deinen eigenen Namen. Das Menü **…** bietet Speichern unter, Umbenennen und Löschen. Ein solches Preset enthält die Regler einschließlich Mix. Der Schaltzustand, die Signalwege und alle anderen Plätze bleiben beim Laden erhalten. Das **Effekt-Preset** links oben speichert weiterhin die gesamte Kette der Plätze 02–05.

Crazy-Grains erzeugt über MIDI kurze Zusatznoten. **Space** wirkt nur auf Audio. Beim Hall sendet der Mix über MIDI den Controller CC 91. Dauer, Vorlauf, Dämpfung, Diffusion, Tiefensperre und Ducking formen den Audiohall. Ist nur MIDI gewählt, bleiben die reinen Audioregler grau.

#### Verarbeitung im Effektplatz

`RackPanel` bettet `AudioPanel` in Platz 01 ein. `formantEnabled`, `hiCutEnabled` und `levelCurveEnabled` sind beim Laden älterer Klänge aktiv. `Harmonizer` und `Engine::mixBuses` blenden die Änderungen im Audiopfad ein. Die MIDI-Noten bleiben unverändert. `FxPresets` speichert Einzelklänge in den Verzeichnissen `Crazy-Grains-Presets` und `Hall-Presets`. Beim Laden übernimmt `vm::fx::setSlot` nur die Parameter des ausgewählten Platzes und dessen Mix.

### Wechsel von einer früheren Version

Die Beta-Funktion Double zur Erkennung einer zweiten gespielten Saite entfällt.
VioLogic erzeugt weiterhin Akkorde aus einer gespielten Note und kann per MIDI
zugespielte Akkorde auswerten. Einstellungen für den zweiten gespielten Ton
werden beim Laden übergangen. Im Profimodus entfällt die Aufnahme der
Doppelgriffe. Bereits archivierte Einmessungen bleiben lesbar.

### Prüfung

Die 263 Kerntestgruppen der Version 3.1 enthalten eigene Fälle für die
getrennten Kanäle, beide Pedale, die Filter und das Laden älterer Presets.
Der Selbsttest prüft zusätzlich die Regler, die MIDI-Steuerung und die
gespeicherten Klänge. Probiere vor einem Auftritt beide Pedale mit deinem
eigenen Interface und prüfe die Kanalzuordnung im Zielprogramm.
