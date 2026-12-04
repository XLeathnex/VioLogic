# Versionen

Der Abschnitt einer Version erscheint in der App unter Einstellungen, wenn man die Version auswählt.

## 2.2.0

- Erkennung: Beim Bogenwechsel und beim Neuanstrich übernimmt VioLogic im kurzen Kratzen keinen zufälligen Ton mehr, vor allem auf den tiefen Saiten. In den Einmess-Aufnahmen sinken die Fehltöne von 176 auf 78, die Geistertöne von 59 auf 13 und die Oktavfehler von 90 auf 58. Im Modus „Halbtöne“ blitzt beim Tonwechsel kein Halbton mehr dazwischen auf. Ein neuer Bogenstrich auf demselben Ton wird auch erkannt, wenn die Saite vorher nur langsam leiser wurde. Ein Staccato-Ton, der eine Oktave zu hoch anspringt (E-Saite, 3. Lage), wird nach etwa 15 ms korrigiert statt nach dem ganzen Strich. Schwingt eine leere Nachbarsaite mit, meldet VioLogic seltener die tiefere Oktave.
- Rechenzeit: Die Tonhöhenerkennung braucht bei tiefster Saite B♭1 nur noch etwa ein Viertel, bei G3 etwa die Hälfte; mit Audio-Harmonizer insgesamt etwa ein Drittel. Die erkannten Töne sind dieselben. Minimiert zeichnet VioLogic nichts, das Kamerabild wird nur berechnet, wenn das Kamera-Fenster zu sehen ist. So hat MainStage daneben mehr Luft.
- Zwei Preset-Ebenen: Das **Geigen-Preset** (bisher Instrumenten-Profil) hält alles, was zur Geige gehört: Saitenzahl, tiefster Ton, Verstärkung, Schwellen, Sprungschutz, Einmess-Werte und den neuen Pegel je Saite. Es bleibt beim Songwechsel. Die **Sound-Presets** halten alle musikalischen Einstellungen. Neue Saitenwahl 4/5/6/7 neben „Tiefster Ton“ (bis B♭1 beim 7-Saiter).
- Neue Schalter, auch per MIDI und im Preset: **Grundton in Harmonien** (aus: der unverschobene Grundton fehlt in den Harmonien, auf dem Harmonie-Kanal und im Audio-Harmonizer; die Hauptstimme bleibt unberührt) und **Glissando-Sperre** (bei einem Rutscher ohne neuen Bogenstrich bleibt die Harmonie, MIDI und Audio, auf der zuletzt angestrichenen Note; ein sauberer Fingerwechsel oder ein neuer Strich nimmt sie sofort mit, Vibrato bleibt; sehr langsames Rutschen, unter etwa 6 Halbtönen pro Sekunde, nimmt die Harmonie mit). MIDI-Harmonie und Audio-Harmonizer entscheiden bei Glissando-Sperre, Sprungschutz und Akkordwechsel immer gleich; die Sperre braucht einen eigenen Harmonie-Kanal.
- Neue Schalter **MIDI-Hauptstimme** und **MIDI-Harmonien** (Performance-Ansicht, per MIDI, im Preset; im Hauptfenster als „Aus“ bei MIDI-Kanal und Harmonie-Kanal): MIDI lässt sich getrennt abschalten, der Audio-Harmonizer spielt weiter. Beim Abschalten enden klingende Noten sofort.
- Der Harmonie-Kanal sendet kein Pitch Bend mehr, auch nicht bei „Stufenlos“: Die Harmonietöne stehen immer auf festen Halbtönen. Sehr kurze Töne unter 50 ms klingen nicht mehr nach.
- Audio-Harmonizer: Das Knacksen beim Bogenwechsel ist behoben (in den Einmess-Aufnahmen 101 → 29 Knackser). Beim Absetzen des Bogens schwellen die Harmoniestimmen nicht mehr an, sie klingen aus dem Pegel aus, den sie gerade hatten. Formant und High-Cut werden für jede Stimme aus ihrer eigenen Zieltonhöhe berechnet, der Grundton bleibt unbearbeitet; ist die Geige selbst stummgeschaltet („Nur Harmoniestimmen“), kommt sie als Grundton unbearbeitet in die Harmoniespur. Kurze Ausreißer lassen die Stimmen nicht mehr flattern, „Harmonie halten“ blendet weich über, ein weicher Limiter schützt die Harmoniespur. Neu im Fenster: Harmonie-Pegel oben, „Harmonizer-Eingang (Trim)“ mit Clip-Lampe (sie leuchtet auch, wenn die Summe aus Geige und Harmonie übersteuert) und die Kurve „Pegel je Saite“. Die Kurven beginnen an der tiefsten Saite des Geigen-Presets und haben einen Anfasser je leerer Saite. Ist der Harmonizer aus, rechnet er nichts. „Auf alle Presets anwenden“ überträgt auch den Trim.
- Neu (Beta): **Double-String-Erkennung**. Zwei gleichzeitig gestrichene Saiten über den einen Tonabnehmer; beide Töne gehen auf den Hauptkanal, die Harmonien bestehen nur aus Oktaven (−24, −12, +12, +24) für beide Töne, Sprungschutz und Glissando-Sperre sind dabei aus (und angezeigt gesperrt). Der zweite Ton folgt allen Einstellungen der Hauptstimme, auch „Nur Töne der Tonart“ und „Ton halten“; seine Oktavstimmen (nur mit eigenem Harmonie-Kanal) erscheinen auch in der Zeitleiste. Im Audio-Harmonizer werden die Oktaven weich begrenzt, Übersteuerung wird angezeigt, „Harmonie halten“ hält dasselbe wie die MIDI-Harmonie, Harmonie-Pegel und Trim wirken auch auf die gehaltenen Oktaven. Grenzen der Beta: Oktav-Doppelgriffe werden nicht erkannt, eine stark mitklingende leere Saite kann als zweiter Ton erscheinen, die Oktaven haben noch keine Formantkorrektur. Was dann nicht wirkt (andere Voicings, Dreiklang, Harmonie-Modus, Externe Chords), ist gesperrt und erklärt. Das Umschalten während eines Tons klickt nicht. Ist die Option aus, läuft nichts davon mit.
- Neue **Performance-Ansicht** für die Bühne (Knopf mit der Anzeige-Nadel oben rechts, per MIDI schaltbar, ESC schließt): Ton (bei Double-String beide), gespielter Akkord, externer Akkord groß, große Schalter für Erkennung, MIDI-Harmonien, Audio-Harmonizer, Grundton, Glissando-Sperre, Harmonie halten, Double-String, Kopfgesten und Alle Noten aus. Dazu die CPU-Last von VioLogic (aufgeteilt, mit eigener Zeile für die Kamera) und aller anderen Programme, die Spitze des Audio-Puffers mit Aussetzer-Zähler und die Latenz getrennt nach Treiber und VioLogic (Harmonizer mit Ensemble-Verzögerung, Einsatz neuer Töne). Taste P öffnet und schließt die Ansicht. Kopfgesten und Performance-Ansicht folgen einem Fußschalter mit CC 0/127 wie die anderen Schalter.
- Hauptfenster: Neben der Note steht groß der Akkord aller klingenden Töne (z. B. Dm7, G/B) mit seinen Tönen. Der Tonhöhenverlauf ist eine Notenrolle: silberne Balken mit Notennamen für die Hauptnote, grüne für die MIDI-Harmonien, rote für den Audio-Harmonizer, gestrichelt „Sprung“ und „Gliss“, wo etwas zurückgehalten wurde. Alle Hilfetexte sind größer, die Modi der externen Chords besser erklärt.
- MIDI-Rückmeldung (Einstellungen → MIDI-Steuerung → „Rückmeldung an“): VioLogic sendet die Stellung jedes zugewiesenen Schalters und Reglers auf demselben Controller oder derselben Note zurück, bei jeder Änderung, ob per Klick, Kamera, MIDI oder Preset; beim Laden eines Presets und mit „Status jetzt senden“ alles auf einmal, auf Wunsch auch den Preset-Wechsel als Program Change. Eigener Port „VioLogic Status“ oder ein vorhandener Ausgang. Eigene Nachrichten, die sofort zurückkommen, lösen nichts aus.
- Kamera: Kopfnicken und Kopfschütteln lassen sich einzeln ein- und ausschalten, auch per MIDI. Sound-Presets speichern jetzt die Kamera-Zuordnungen: Ziel, Regelkurve und Tempo der Pad-Achsen, Aktionen und An/Aus von Nicken und Kopfschütteln sowie die Schnecken-Geste; eine geänderte Zuordnung markiert das Preset als „(geändert)“. Die Einrichtung der Kamera (Gerät, Geigenhand, Nullpunkt, Farb-Marker, Empfindlichkeiten, Bogenhand) gilt weiter für alle Presets, Presets aus 2.1 lassen die aktuellen Zuordnungen stehen.
- Einmessen: Zu Beginn jedes Schritts spielt VioLogic ein kurzes Hörbeispiel über den Hauptausgang, passend zu Saitenzahl, Tönen und Spielweise; die Aufnahme beginnt danach („Beispiel anhören“ wiederholt es, abschaltbar; ohne Audio-Ausgang beginnt sie sofort mit einem Hinweis). Die Beispiele spielen so viel, wie der Schritt verlangt. Es gleicht die Lautstärke der Harmonien pro Saite aus (Pegel je Saite, ins Geigen-Preset). Anstreich-Schutz und Überbrückung werden nicht mehr ohne Grund gesenkt, ein Bogenwechsel auf demselben Ton gilt nicht mehr als Aussetzer, Klick-, Tonhöhen- und „dumpf“-Bewertung messen genauer. Der Profimodus nimmt zusätzlich einige Doppelgriffe auf. Mit eingeschalteter Double-String-Erkennung misst das Einmessen dieselben Werte wie ohne.
- Einstellungen, Presets und Profile aus 2.1 laden ohne Umstellung, neue Werte starten mit dem Verhalten von 2.1. Anders klingen alte Presets an diesen Stellen: die verbesserte Erkennung; kein Pitch Bend mehr auf dem Harmonie-Kanal; kein Nachklingen von Tönen unter 50 ms; im Audio-Harmonizer Formant und High-Cut je Stimme und ein unbearbeiteter Grundton; und ist „Nur Harmoniestimmen“ an und enthält das Voicing den Grundton, klingt die Geige selbst als Grundton in der Harmoniespur mit (mit „Grundton in Harmonien“ abschaltbar).

## 2.1.2

- Behoben: Im Vollbild ließ sich 2.1 nicht bedienen (schwarzer Bildschirm, das Fenster in normaler Größe davor, keine Klicks), auch beim Start, wenn das Vollbild zuletzt an war. Das Vollbild benutzt jetzt nicht mehr den Vollbildmodus von macOS: Das Fenster füllt den Bildschirm zwischen Menüleiste und Dock, und alles wird größer. Knopf oben rechts oder Ctrl + Cmd + F, ESC beendet es. Die App startet immer im Fenster.

## 2.1.1

- Behoben: Startete 2.1.0 im Vollbild (weil es zuletzt an war), ließ sich das Fenster nicht mehr bedienen. Das Vollbild ist jetzt das von macOS selbst: das grüne Fenster-Symbol (oder Ctrl + Cmd + F, ESC beendet es). Der eigene Vollbild-Knopf oben rechts entfällt, und die App startet immer im Fenster.

## 2.1.0

- Externe Chords: Die Harmonie kann den Akkorden eines Keyboards folgen, die über MIDI ankommen, etwa per Network MIDI vom Mac des Keyboarders (über Ethernet). Gehaltene Tasten und Sustain-Pedal zählen zusammen; ausgewertet werden die Tasten unterhalb der Trenn-Note (ab Werk C4, einstellbar mit „Lernen“) oder das ganze Keyboard, und „Akkord halten“ lässt den letzten Akkord stehen, bis ein neuer kommt. Jeder Akkord bekommt sofort seine Skala, passend zu den Akkorden davor. Vier Harmonie-Modi: Pentatonik, Diatonisch, Hybrid A (entschieden beim Tonanfang) und Hybrid B (ein gehaltener Ton rastet auf Akkordtöne ein). Einrichtung und Anzeige unter „…“ neben „Harmonie-Quelle“.
- Neuer Schalter „Nur Pentatonik-Töne“. „Ton halten“ (vorher „Pentatonik-Ton halten“) gilt jetzt für jeden Filter, auch für „Nur Töne der Tonart“. Beide folgen bei externen Chords der Skala des aktuellen Akkords.
- Automatisches Einmessen („Einmessen …“ oben im Fenster): 7 Spielschritte, danach jeder Wert vorher und nachher, live zum Vergleichen, mit Speichern, Zurücksetzen und Abbrechen. Es stellt Verstärkung, Schwellen, Tracking-Filter, tiefsten Ton und Kamera-Totzone ein (ins Instrumenten-Profil) und die Kurven und den Pegel des Audio-Harmonizers (ins Preset, auf Wunsch in alle). Der Profimodus legt zusätzlich einen Diagnose-Ordner mit den Aufnahmen auf den Schreibtisch, für Claude.
- Instrumenten-Profile (Spalte „Eingang“, ganz oben): Verstärkung, Schwellen, Tracking-Filter, tiefster Ton und Kamera-Totzone gehören zur Geige und bleiben beim Preset-Wechsel, auch bei „Lowest Latenz“. Beliebig viele Profile, umschaltbar auch per Fußschalter. Beim ersten Start wird aus den bisherigen Werten das Profil „Meine Geige“.
- Audio-Harmonizer: Ausgabegerät und Kanalpaar werden jetzt im Harmonizer-Fenster gewählt, „Nur Harmoniestimmen (Wet)“ (vorher Dry-Kill) gilt für alle Presets. Fehlt ein gewähltes Gerät, bleibt der Eingang der Geige trotzdem offen, und die Statuszeile sagt es; kommt es zurück, wird es wieder benutzt. Sind Ein- und Ausgang verschiedene Geräte, empfiehlt das Fenster ein Aggregate Device. „Auf alle Presets anwenden …“ übernimmt Kurven und Pegel in jedes Preset.
- Kamera: Farb-Marker mit Pipette für wechselndes Bühnenlicht. Schnecken-Geste: schnell hoch schaltet Chord Freeze an, schnell runter aus, mit deutlicher Anzeige über der Grafik. Die Bogenhand kündigt Bogenwechsel an; derselbe Ton wird dann schon bei einem leichten Einbruch neu angeschlagen. „Totzone mittig setzen“ neben „Nullpunkt setzen“ (Tasten N und M, auch per MIDI), Kamera-Totzone bis 25 %. Das Fenster hat vier Seiten.
- Grafik: oben die Tonhöhe auf drei Vierteln, unten die Lautstärke auf einem Viertel. Zeit und Höhe lassen sich getrennt zoomen, der Zoom bleibt gespeichert. Die Harmoniestimmen und bei externen Chords der Akkord sind zu sehen.
- Vollbild (Knopf oben rechts, Ctrl + Cmd + F, ESC beendet): Alles wird größer, die Kamera-Steuerung sitzt rechts im Fenster.
- Kein Rückfall auf eine alte Version: Eine neue Version, die einmal sauber gestartet ist, ersetzt die App in „Programme“. Nach einem Absturz oder einem abgebrochenen Vorgang läuft die zuletzt funktionierende Version mit dem zuletzt gespeicherten Zustand. Ein Update lässt sich während des Ladens abbrechen.
- Umbenannt: „Ausklingen (Spielende)“ heißt jetzt „Ausklingen“, „Feste Anschlagstärke“ heißt „Anschlagstärke“, „Pentatonik-Ton halten“ heißt „Ton halten“.
- Einstellungen und Presets von 2.0 werden übernommen und bleiben für 2.0 lesbar. Ein Preset aus 2.0 lädt mit „Feste Tonart“. Ändert 2.0 nach einem Zurückwechseln die Erkennungswerte, gilt in 2.1 weiter das Profil; „Werte aus Version … übernehmen“ im Menü des Profils holt sie.

## 2.0.0

- Neuer Name: VioLogic (vorher Archet). Neues Logo als App-Icon, im Fenster oben, als Start-Animation, im Fenster „Über VioLogic“ (Menü VioLogic) und als Wasserzeichen in der Tonhöhen-Grafik. Der MIDI-Ausgang heißt jetzt auch bei bestehenden Installationen „VioLogic“: in MainStage einmal neu zuordnen.
- Neues Farbkonzept aus dem Logo: Anthrazit, Karmesinrot und Silber. Schalter zeigen AN in Grün und AUS in Rot. Jedes Bedienelement erklärt sich beim Darüberfahren mit der Maus.
- Echtzeit-Grafik: Unter dem Tonhöhenverlauf läuft im selben Zeitraster die Lautstärkekurve mit den Linien von In- und Out-Schwelle. Zoom (+, −, Standard) für schnelle Läufe, Vibrato oder lange Phrasen.
- Harmonie: „Total Free Voicing“ steht oben in der Liste. Bei jeder Harmonieart öffnet sich die Intervall-Matrix mit ihren Stimmen; Töne lassen sich hinzufügen und abwählen, eine veränderte Harmonieart heißt dann zum Beispiel „Enger Dreiklang FV“. Diatonisch gilt jetzt auch im Total Free Voicing: eine Terz wird die Terz der Tonart.
- Audio-Harmonizer in einem eigenen Fenster: Formantkorrektur und High-Cut als Kurven über die Tonhöhe mit Stützpunkten (Standard: tiefe Saiten natürlich, E-Saite warm statt schrill), Drop-Voicing (in hohen Lagen sinkt die oberste Stimme eine Oktave), Ensemble-Entkopplung (Stimmen 8–22 ms versetzt, leicht verstimmt, ±35 % im Stereobild). Die Regler „Korpus-Erhalt“ und „Piezo-Glättung“ sind in den Kurven aufgegangen und starten mit der Standard-Kurve.
- Kamera: Die Geigenschnecke steuert jetzt zwei Controller (X und Y) wie ein XY-Pad. Die Ruheposition ist der Nullpunkt; innerhalb des silbernen Totzonen-Ovals bleiben die Werte stehen, außerhalb wandern sie, je nach Regelkurve fein oder schnell. Während der Bewegung zeigt ein Fadenkreuz die Werte, auch im Hauptfenster.
- Einstellungsfenster: Die Tooltips erscheinen jetzt auch dort.
- Behoben: War „Harmonie halten“ schon vor dem Ton eingeschaltet, blieb der Audio-Harmonizer für die ganze Dauer stumm. Jetzt klingen die Stimmen beim Spielen und danach weiter.
- Behoben: Zwei Versionen (etwa 1.5 und 2.0) konnten gleichzeitig laufen und jede Note doppelt senden; ein Klick auf das installierte Programm konnte den Wechsel zu einer anderen Version rückgängig machen.
- Behoben: In den Fenstern „Speichern unter“ und „Umbenennen“ waren die Knöpfe nicht als Knöpfe zu erkennen. Ein Preset aus 1.5, das in 2.0 neu gespeichert wird, behält seine Harmonizer-Werte für 1.5.

## 1.5.0

- Verzögerung: Die Erkennung war nie langsamer geworden, aber zwei Dinge konnten bremsen. Der Audio-Puffer fiel unter Umständen unbemerkt auf 512 Samples zurück (etwa 10 ms mehr); er wird jetzt bei jedem Start klein gehalten, solange man ihn nicht selbst in den Einstellungen wählt. Und die Harmonie setzte in 1.4.0 bis zu 29 ms nach dem Soloton ein; sie beginnt jetzt wieder im selben Augenblick.
- Werks-Preset „Lowest Latenz“ (im Preset-Menü ganz oben): stellt Ansprache, Glättungen, Filter und Puffer auf die kürzeste Verzögerung.
- Tracking-Filter (Spalte „Erkennung“): Sprungschutz gegen versehentlich angerissene Nachbarsaiten und einstellbare Überbrückung für Bogenwechsel, zusammen mit dem Oktavsprung-Schutz.
- Nachklingen: „Spiel-Überlappung“ lässt den vorherigen Ton beim Tonwechsel weiterklingen, „Ausklingen (Spielende)“ blendet den letzten Ton aus, statt ihn abzuschneiden.
- Harmonie-Offset: Die Harmoniestimmen lassen sich bis zu 50 % leiser als der Soloton ausgeben.
- Audio-Harmonizer (Knopf oben rechts): spielt die Harmoniestimmen mit dem eigenen Klang der Geige über den Audio-Ausgang, mit Korpus-Erhalt, Bogen-Variation, Vibrato-Kopplung, Stereo-Panorama, Piezo-Glättung, Pegel und Dry-Kill.
- Kamera-Steuerung (Knopf oben rechts): Die Höhe des Geigenhalses steuert einen Controller oder den Harmonie-Mix, Nicken und Kopfschütteln schalten Funktionen. Das Bild wird nur auf dem Mac ausgewertet und nicht gespeichert.

## 1.4.0

- Behoben: Auf dem Harmonie-Kanal kommen jetzt immer alle Stimmen an, auch der gespielte Ton. Die Auswahl „2 Töne“ gibt es nicht mehr.
- Behoben: Akkorde bleiben in der Tonart. Bisher wurde ein Akkord beim Gleiten und bei tief angesetzten Tönen einfach mitgebogen; so wurde aus C-Dur ein D-Dur mit F♯. Jetzt richtet sich der Akkord nach der Tonhöhe, die wirklich klingt, und wird neu gebildet (in C-Dur auf D also D-Moll).
- Harmonie-Modus: „Diatonisch“ (Akkorde aus der Tonart) oder „Chromatisch“ (immer dieselben Abstände).
- Skalen: zusätzlich Harmonisch Moll, Melodisch Moll, Phrygisch Dominant, Dur- und Moll-Pentatonik und Blues-Skala. In der Liste steht unter jedem Namen, wofür die Skala typisch ist.
- Voicings für die Harmonie: Dreiklang, Septakkord, Open, Power, Quart, Terz- und Sexten-Duett, fünf Oktav-Voicings und ein freies Voicing mit bis zu 10 Stimmen von −24 bis +24 Halbtönen.
- Freeze: „Solo halten“ und „Harmonie halten“ frieren Ton oder Akkord ein, während auf der anderen Spur weitergespielt wird. Beide lassen sich per MIDI schalten.
- Zwei Schwellen statt einer: Über der In-Schwelle beginnt ein Ton, erst unter der Out-Schwelle endet er.
- Presets: Alle Einstellungen lassen sich unter einem Namen speichern, laden, umbenennen und löschen (oben im Fenster). Ein Program Change lädt das Preset mit dieser Nummer; „Nächstes“ und „Vorheriges Preset“ lassen sich einem Fußschalter zuweisen.
- Oktavsprung-Schutz: Anstreich-Schutz und Oktavsprung-Sperre lassen sich einzeln schalten und in Millisekunden einstellen.
- MPE-Modus: jede Note auf einem eigenen Kanal (2–16) mit ±48 Halbtönen Pitch Bend.
- Dynamik: Ziel wählbar (CC11, CC1, CC2 oder CC1 + CC11), dazu eine Glättung von 0 bis 150 ms.
- Artikulation: erkennt gezupfte und gestrichene Tonanfänge und passt die Anschlagstärke an (Aus, Sanft, Stark).
- Die Statuszeile zeigt Abtastrate und Puffergröße des Audio-Eingangs.
- Aussehen: die Systemschrift von macOS (San Francisco) und Schalter in der Form der macOS-Bedienelemente.

## 1.3.0

- Neuer Name: Archet. Neues Icon.
- Neue Oberfläche: große Notenanzeige mit Stimmgerät, Verlauf der letzten Sekunden (was gespielt und was als MIDI gesendet wird), darunter alle Regler in der Reihenfolge des Signals.
- Taster „Erkennung an/aus“ (auch Leertaste). Aus beendet sofort alle Noten.
- Tonart: Grundton und Kirchentonart wählbar. „Nur Töne der Tonart“ lässt nur die Skala oder nur die Pentatonik durch. „Pentatonik-Ton halten“ lässt den letzten gültigen Ton weiterklingen, solange gespielt wird.
- Dreiklang: Zu jedem Ton erklingen Terz und Quinte aus der Tonart (wahlweise mit Grundton) auf einem zweiten MIDI-Kanal.
- Pitch-Bend-Bereich zusätzlich ±1 Halbton und ±0,5 / 0,4 / 0,3 / 0,2 Halbtöne.
- Vibrato-Glättung stufenlos einstellbar.
- MIDI-Steuerung: Unter Einstellungen lässt sich ein MIDI-Eingang wählen und jeder Regler einem Controller oder einer Note zuweisen, auch per „Lernen“.
- Alle Einstellungen werden sofort gespeichert und gelten für jede Version, auch beim Zurückwechseln. Das Fenster öffnet sich wieder dort, wo es zuletzt war.
- Der MIDI-Ausgang behält bei bestehenden Installationen seinen Namen „ViolinMIDI“, damit die Einrichtung in MainStage bleibt.
- Audio-Einstellungen auf Deutsch.

## 1.1.1

- Die Suche nach Updates lädt die Versionsliste jetzt als einfache Datei. Vorher konnte die Projektseite die Abfrage in geteilten Netzen zeitweise ablehnen.

## 1.1.0

- MIDI-Kanal wählbar (1 bis 16). Mit einem eigenen Kanal lässt sich die Geige in MainStage von anderen MIDI-Geräten trennen.
- Update-Knopf: Gibt es eine neuere Version, erscheint unten im Fenster „Update auf … installieren“. Ein Klick lädt sie und startet die App neu.
- Einstellungen: Liste aller Versionen. Jede frühere Version lässt sich mit „Diese Version verwenden“ wieder holen.
- Das Fenster zeigt in der Titelzeile, welche Version läuft.

## 1.0.0

- Erste Version: Tonhöhe der Geige als MIDI, drei Modi für das Tonziehen, laufende Lautstärke über Expression.
