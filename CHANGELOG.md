# Versionen

Der Abschnitt einer Version erscheint in der App unter Einstellungen, wenn man die Version auswählt.

## 3.1.0

- **Einschaltmatrix und Freeze** sitzen links neben der Tonhöhe. Die blaue Zeile
  schaltet Audio, die orangefarbene MIDI. Grün bedeutet an, Rot aus. Wähle Hold
  oder Step für Solo und Akkorde getrennt. Drücke den gewählten Modus erneut,
  um ihn auszulösen. Die Grafik zeigt beide gehaltenen Stimmen an.
- **01 Eingang** enthält jetzt die In- und Out-Schwelle. In **02 Erkennung**
  legst du die Mute-Toleranz für Solo und Akkorde separat fest. Die Nummern der
  MIDI-Kanäle findest du unter **Einstellungen → MIDI-Steuerung**.
- **03 Filter** zeigt die Frequenzfilter der Erkennung, die Audio-Störfilter
  und die Tracking-Filter in Signalreihenfolge. Die Rumpelsperre funktioniert
  auch allein. Die aktuelle Dämpfung und die geschätzte Latenz für MIDI und
  Audio-Akkorde sind direkt ablesbar.
- **05 Akkorde** bietet für Audio und MIDI jeweils **Solo + Akkorde** und
  **Nur Akkorde**. Im ersten Audiomodus bleibt der separate Solo-Ausgang stumm,
  damit sich der gespielte Ton nicht mit einer zweiten Kopie überlagert.
  Die beiden Offsets regeln nur die Begleitstimmen. Der Audio-Offset wirkt
  bei **Solo + Akkorde**. In der englischen Ansicht heißt der Bereich **Chords**.
- **06 Effekte** ersetzt das frühere Harmonizer-Fenster. Formantenkorrektur,
  High-Cut und Pegel haben in Platz 01 eigene Schalter und Kurvenfenster.
  Hall und Crazy-Grains haben eigene Detailansichten und speicherbare
  Einzelpresets einschließlich Mischanteil.
- **Double** entfällt einschließlich des zweiten MIDI-Tons und des zusätzlichen
  Einmessschritts. Ältere Presets bleiben lesbar. Ihre Double-Einstellungen
  entfallen. Die bisherige Stimmverteilung und der gemeinsame Offset bleiben
  bis zur ersten Änderung der Ausgangsschalter oder Akkordkanäle erhalten.

**Vergleich mit 3.0.0** auf der 277 Sekunden langen Harmonizer-Aufnahme.
Mit Werkseinstellungen waren alle MIDI-Ereignisse einschließlich 631 Noten
identisch. Im Aufnahme-Preset waren beide MIDI-Ausgänge aus. Mit diesen
beiden Ausgängen eingeschaltet waren 1.159 Noten sowie alle Pitch-Bend-
und Controller-Ereignisse identisch. Bei 44,1 und 48 kHz ergaben die
synthetischen Tests identische MIDI-Listen und Stereo-WAVs. Für eine
Fehltonzählung fehlten die Rohspur und die ursprünglichen Einmessaufnahmen.

## 3.0.0

- **Klassisch Pur** ist die neue Standardansicht. Tonhöhe, Pegel, aktuelle Note und
  Akkord bleiben beim Bearbeiten sichtbar. Unter der Live-Anzeige findest du Eingang,
  Erkennung, Filter, Tonart, Harmonie und Effekte. Oben wechselst du zwischen
  Deutsch und Englisch, unten zwischen Klassisch Pur und Klassisch.
- **Audio Solo, Audio Harmonie, MIDI Solo und MIDI Harmonie** haben eigene Schalter.
  Freeze zeigt Solo, Harmonie und den Modus Hold oder Step. In Harmonie lassen sich
  die Stimmen einzeln absenken, stummschalten und im Stereobild platzieren.
- **A Original / B Neu** vergleicht den ganzen Audio-Harmonizer. A bleibt für
  bestehende Sounds vorausgewählt. B stabilisiert die Tonverschiebung und
  öffnet früher für Pizzicato. Mit aktivem Krächzfilter dämpft B zusätzlich
  besonders scharfe obere Mitten der verschobenen Stimmen.
- **Vier freie Plätze** folgen dem Harmonizer. Jeder Platz hat einen eigenen
  Direkt-/Effektregler und Schalter für die Signalwege. Ziehe einen Effekt am Griff
  oder wähle im Menü „Nach oben“ oder „Nach unten“. Zur Auswahl stehen Korpus,
  Verzerrung, Fuzz, Phaser, Flanger, Delay, Auto-Wah, EQ, Kompressor, Gate,
  Notch, Chorus, Hall und Crazy-Grains. MIDI-Effekte nutzen je nach Typ
  zusätzliche Noten oder Controller am empfangenden Instrument.
- **Effekt-Presets** speichern die vier freien Plätze unabhängig von Tonart,
  Geigenprofil und Ausgangsgerät. Zum Ausprobieren stehen Geige pur, Gitarre clean
  und Gitarre verzerrt bereit.
- **Einstellungen → Audio** verteilt Solo und Harmonie jeweils vor und nach den
  freien Effekten als vier Stereo-Busse auf die Kanäle 1 bis 16. Mehrere Busse
  dürfen denselben Ausgang nutzen. VioLogic weist auf Doppelbelegungen hin.
- **Erkennung** reagiert früher auf einen neuen Anschlag bei ausklingenden Saiten.
  Hochpass, Tiefpass und Brummfilter wirken ausschließlich auf die Erkennung.
  Die Diagnose begründet rote Abschnitte auch bei gesperrten Ausgängen.

**Messungen** mit synthetischen Testtönen ergaben bei sehr kurzen Pizzicati
158 von 180 erkannten Tönen gegenüber 130 in 2.7. Es gab keine falsche Note.
Ausfälle blieben auf den beiden tiefsten Saiten. Bei je 24 Testtönen mit 44,1 und
48 kHz waren die MIDI-Ereignisse und die Stereoausgabe in A mit den Werkseinstellungen
bytegleich zu 2.7. Die ursprünglichen Einmessaufnahmen standen für einen vollständigen
Vergleich nicht zur Verfügung. Klang und Latenz am eigenen Instrument hängen vom
Tonabnehmer, Interface und verwendeten Sound ab.

## 2.7.0

- **Smart Voicing** spielt standardmäßig Dreiklänge. Die Schalter für 7, 7/9, add9,
  sus2 und sus4 erlauben Erweiterungen, wenn sie zu Tonart und Melodieverlauf passen.
  Mit **Klangfarbe** regelst du, wie häufig sie erklingen. **Powerchord** spielt nur
  Grundton und Quinte. Neu sind auch die Melodierollen Automatisch, Terz und Quinte,
  ein begrenzbares Register und der Schalter „Grundton im Bass“.
- **Harmonie halten** wartet im Step-Modus bei Stille auf den Bogenansatz. Die
  **Mute-Toleranz** unter Tracking-Filter reicht von 0 bis 300 ms, ab Werk 100 ms.
  Ein erkannter Akkord wird sofort übernommen. Bleibt es still, endet die gehaltene
  Harmonie. 0 ms löst wie bisher sofort. Das Sound-Preset speichert die Zeit.
- **Leersaiten-Dämpfung** gibt einem neuen Bogenansatz schon bei der Tonerkennung
  Vorrang. Dadurch profitieren auch die Tonanzeige und die Grafik.
- **Hall / Crazy-Grains** hat vier gemeinsame Ziele pro Sound-Preset. Wähle Solo
  und Harmonien für Audio und MIDI getrennt aus. Audio · Solo funktioniert auch bei
  ausgeschaltetem Harmonizer und liefert dann nur den Effekt. Auf MIDI steuert der
  Hall-Mix CC 91. Das Zielinstrument muss diesen Controller unterstützen. Getrennter
  Hall braucht getrennte Kanäle. Crazy-Grains erzeugt bis zu acht zusätzliche kurze
  MIDI-Noten gleichzeitig. Die gespielten Noten haben Vorrang.
- **Space** erreicht bei 30 % das bisherige Maximum. Darüber gehen die Partikel in
  eine breite, weichere Stereofläche über. Probiere „Polarlicht“ mit 90 % Space.
  **Grain-Ducking** nimmt die Wolke während des Strichs zurück und lässt sie in
  Pausen anschwellen. Bei MIDI senkt es die Anschlagstärke neuer Partikel.
- **Harmonie-Offset** wirkt bei hohen Audiopegeln auch im Limiter. Im Test mit −50 %
  halbierte sich der Pegel der Begleitstimmen, der Grundton blieb gleich laut.
  Auf eigenen MIDI-Kanälen reagieren die Dynamik-Controller auch während einer Note.
  Auf einem gemeinsamen Kanal greift die Absenkung beim nächsten Anschlag über die
  Velocity. Die hörbare Wirkung hängt vom MIDI-Instrument ab.
- **Ältere Presets** bleiben lesbar. VioLogic rechnet Space beim Laden um und übernimmt
  die bisherige Smart-Erweiterung als Freigabe. **Ausklingen und Spielüberlappung
  entfallen vollständig**. Sounds, die diese Zeiten genutzt haben, enden jetzt
  früher. Aktiviere bei Bedarf Hall oder Crazy-Grains und speichere den Sound erneut.

**Messungen mit synthetischen Signalen.** Bei 108 Saitenwechseln mit einer 4 bis 8 dB
leiseren Folgenote sank die mittlere Zeit bis zum MIDI-Einsatz von 142,2 auf 31,5 ms.
Alle Zielnoten kamen an, ohne zusätzliche Fehltöne. Mit Werkseinstellungen blieben
die MIDI-Listen für je 24 Töne bei 44,1 und 48 kHz gegenüber 2.6.0 bytegleich.
Die Stereoausgabe unterschied sich nur kurz nach den Tonenden, weil die bisherigen
Ausklangschleifen entfallen. Die Originalaufnahmen der Geige lagen zum Vergleich
nicht vor. Die Hörprüfung mit der Geige und der Bühnentest von Krächz-Filter,
BlackHole 16ch und MainStage bei 44,1 kHz und 128 Samples stehen aus.

## 2.6.0

- **Hall / Crazy-Grains** im Audio-Harmonizer mit vier Startklängen. Holzsaal liefert dichten
  Raumklang, Glasregen verstreut kurze Partikel, Polarlicht legt eine lange Stereo-Wolke unter
  die Geige und Zeitspiegel spielt Ausschnitte rückwärts. Bling-Bling lässt sich mit dem
  Fußpedal steuern. Bei älteren Presets bleiben Hall und Crazy-Grains aus. Erst mit dem
  Einschalten des Halls ersetzt die diffuse Hallfahne die bisherigen Ausklangschleifen.
- **Harmonie halten** hat einen eigenen Schalter für Hold und Step im Sound-Preset. Step
  wechselt den gehaltenen Akkord bei jedem Druck und löst ihn in Stille. CC 25 reagiert
  einmal auf 127. Loslassen gibt den nächsten Druck frei. Die Vier-Sekunden-Geste entfällt.
- **Harmonie-Offset** senkt die Begleitstimmen in Audio und MIDI. Der Grundton bleibt gleich
  laut. Der Audio-Harmonizer übernimmt die stabilisierte Tonhöhe, glättet die Korrektur
  und blendet bei geschützten Sprüngen aus. Beides lässt sich in der Diagnose verfolgen.
- **Leersaiten-Dämpfung** prüft Nachschwinger vor beiden Ausgängen. Der neue **Krächz-Filter**
  dämpft Bogen- und Griffgeräusche nur vor den Effektstimmen.
- **Smart Voicing** mit Sus2, Sus4, Septime, None, add9, dynamischen Erweiterungen,
  Stimmführung, Melodie als Oberstimme und Drop-2. **MPE Lower Zone** legt die Stimmen
  auf einzelne Kanäle mit eigenem Pitch-Bend, Aftertouch und optional CC 74.
  Bestehende MPE-Presets behalten ihre Kanalbelegung.
- **BlackHole** nutzt die Geräterate und bevorzugt 64 oder 128 Samples. Der Direktmonitor
  wird dabei ausgeschaltet und gesperrt.
- Der synthetische Vergleich mit 2.5.1 unter Linux ergab bei 44,1 und 48 kHz je 24 Anschläge
  und mit Werkseinstellungen bytegleiche MIDI-Listen und Stereo-WAVs. Im separaten Test
  mit nachklingender A-Saite entfielen vier falsche Note-Ons einschließlich Begleitstimmen.
  Die früheren Einmessaufnahmen lagen für eine neue Fehltonzählung nicht vor.
  Das Zusammenspiel mit BlackHole und MainStage bleibt am Bühnen-Mac zu prüfen.

## 2.5.1

- **MIDI-Monitor** unter Einstellungen: Zeigt live, welche Noten, Controller und Pitch-Bend-Werte
  an VioLogic bzw. VioLogic VMP gehen. Kanal und Portstatus sind sofort sichtbar. Du kannst einen
  Ausgang auswählen, die Liste leeren oder die Anzeige ausschalten. Beim Verlassen bleibt nichts
  in der Liste, VMP-Kontext wird ohne Inhalt angezeigt. MIDI-Routing und Presets bleiben wie zuvor.
- Geprüft: lokaler Sendepfad, Abgrenzung beider Ausgänge, Löschen und Überlauf der Anzeige.
  Empfang, Latenz und Verhalten am Bühnen-Mac sind nicht Teil dieses Tests.

## 2.5.0

- VMP trennt auch den zweiten Ton auf dem gemeinsamen Kanal von der Hauptstimme. Beim Stopp wird ein über den Port gesendetes Haltepedal gelöst. Ein erneuter Anschlag derselben Note schließt die vorige Note ab.

- Neuer optionaler Ausgang **VioLogic VMP** in den Einstellungen. Hauptstimme mit Pitch-Bend, Dynamik, Testimpuls und Statusanzeige. Ein gemeinsamer Kanal für Hauptstimme und aktive Harmonie sperrt den zusätzlichen Melodiepfad.
- VMP 1.0 ergänzt Tonart, bekannte externe Akkorde, Ausdruck, Phrasen, Glissando und aktivierte Kopfgesten. Ohne zugewiesene SysEx-ID bleibt die Übertragung im regulären Build auf Standard-MIDI beschränkt. Keine Schätzung von Tempo oder Spieltechnik.
- Optionaler Direktmonitor bei ausgeschaltetem Harmonizer. Vorher Rückkopplungen und doppeltes Monitoring ausschließen. Der Schalter wird beim Start zurückgesetzt.
- Linux-Tests mit synthetischen Signalen. Die ursprünglichen Aufnahmen und die Abnahme auf dem Bühnen-Mac stehen noch aus.

## 2.4.0

- **Harmonie-Quelle mit drei Wahlen:** Feste Tonart, Externe Chords und neu **Auto-Scale**. VioLogic erkennt die Tonart aus den zuletzt gespielten Tönen (8 bis 16, gewichtet nach Dauer und Betonung): Dur, Moll, Dorisch, Mixolydisch, harmonisch und melodisch Moll. Die Harmonie (MIDI und Audio-Harmonizer), „Nur Töne der Tonart“ und die Pentatonik folgen der erkannten Tonart. Ein Wechsel braucht mindestens 6 gehörte Töne, eine sichere Erkennung (Confidence-Schwelle), zwei Bestätigungen und zwei Töne, die in der alten Tonart fehlen; ein einzelnes Fis in C-Dur oder chromatische Durchgangstöne wechseln nichts. Entschieden wird nur beim Tonbeginn oder in einer Pause, nie mitten in einem Ton. Auto-Scale beginnt in der eingestellten Tonart. Neben „Harmonie-Quelle“ steht die erkannte Tonart mit ihrer Sicherheit („D-Dur · 82 %“); ein Klick darauf hält sie fest (**Lock Scale**), ein zweiter gibt sie frei. Lock Scale ist nicht Teil des Presets: Beim Presetwechsel bleibt es nur, wenn das neue Preset ebenfalls Auto-Scale mit derselben Start-Tonart nutzt; wer die Harmonie-Quelle von Auto-Scale wegstellt, gibt die Tonart frei. Über „…“: Confidence-Schwelle (30–95 %) und Analysefenster (8–16 Töne), beide im Sound-Preset. Per MIDI: „Harmonie-Quelle (Fest / Extern / Auto-Scale)“ und „Lock Scale (Auto-Scale)“; der Schalter „Externe Chords“ aus 2.3 wirkt wie bisher. Bei der Wiedergabe der Diagnose-Aufnahme aus 2.3 (7 Minuten) wechselte Auto-Scale 13-mal, meist zwischen verwandten Tonarten (D-Dur / h-Moll, G-Dur / G-Mixolydisch); wie gut das zur Musik passt, muss das Spiel zeigen.
- **Intonationsanzeige** unter der großen Note (Hauptfenster und Performance-Ansicht): Zielton mit Oktave, Abweichung in Cent und eine Nadel auf −50 bis +50 Cent. Innerhalb von ±5 Cent leuchtet sie ruhig grün („sauber“), sonst bernsteinfarben mit ▲ zu hoch oder ▼ zu tief. Die Nadel zeigt den Mittelwert ohne das Vibrato (ein Vibrato von 4,5 bis 7 Hz bleibt bis auf gut 1 Cent draußen); die Vibrato-Breite erscheint getrennt als helles Band. Das Urteil (Farbe, Pfeile) kommt nach etwa 0,17 s, sobald der erste Mittelwert steht; davor ist die Nadel grau. Liegt ein Ton mit breitem Vibrato nah an der ±5-Cent-Grenze, wartet es, bis es eindeutig ist, spätestens bis der zweite Mittelwert nach knapp 0,4 s das Vibrato herausgerechnet hat. Farbe und Pfeil widersprechen nie der Nadel, und ein Bogenwechsel mitten im Vibrato bringt die Messung nicht aus dem Takt. Einzelne Fehlmessungen des Tonerkenners (Oktav- oder Periodenfehler über wenige Millisekunden) gehen nicht in Nadel und Vibrato-Breite ein. Der Notenname wechselt bei einem neuen Anschlag sofort, bei einem gebundenen Wechsel nach 20 bis 50 ms; ein weites Vibrato an der Halbtongrenze lässt ihn stehen. Ein Klick auf die Anzeige wählt den Bezug: **Temperiert** oder **Rein (Tonart)**: jede Stufe rein über dem Grundton der Tonart, die gerade gilt (feste Tonart, Akkord-Skala der externen Chords oder die von Auto-Scale erkannte); Töne außerhalb bleiben temperiert. Im selben Menü lässt sie sich ausblenden. Beides wird gespeichert und ist per MIDI schaltbar. Der Kammerton gilt auch hier.
- **Einmessen der 1. und 3. Lage:** neuer Schritt „3. Lage auf jeder Saite“ (etwa eine Minute; im Profimodus vor den Doppelgriffen). In Schritt 1 die leere Saite nach etwa 4 Sekunden frei ausklingen lassen. VioLogic misst jetzt pro Saite die genaue Tonhöhe der leeren Saite, wie lange sie ausklingt (Abfall um 40 dB, bei kurzen Aufnahmen aus der Steigung hochgerechnet) und einen Klang-Fingerabdruck der 1. und der 3. Lage (Schwerpunkt, Anteil über 2,5 kHz, Obertöne 2 bis 8). Die Werte stehen im Bericht und werden im Geigen-Preset gespeichert; Geigen-Presets aus 2.3 gelten als nicht eingemessen.
- **Piezo-EQ im Audio-Harmonizer:** VioLogic schätzt live Saite und Lage des gespielten Tons (mit den Fingerabdrücken aus dem Einmessen, sonst aus Tonhöhe und den letzten Tönen) und daraus, wie hell er klingt. Danach richtet sich ein mitlaufender EQ auf Geige und Harmoniestimmen: ein Glockenfilter 2,8–4,2 kHz bis −9 dB und ein sanfter Höhen-Shelf ab 6,5 kHz bis −6 dB auf hohen, hellen Tönen, eine Präsenz-Anhebung 1,8–2,8 kHz auf den tiefen Saiten. Neue Regler im Harmonizer-Fenster: **Piezo Harshness Tame** (Standard 65 %) und **Low-String Presence** (Standard +2 dB), im Sound-Preset und per MIDI; darunter „Saite / Lage (geschätzt)“, etwa „D-Saite / 3. Lage“. Auf der E-Saite einer Einmess-Aufnahme senkt die Standard-Einstellung 2,8–4,2 kHz um etwa 4 dB und 4,2–6,5 kHz um etwa 6 dB, auf der D-Saite um gut 1 dB. Die Tonerkennung und MIDI hören weiter das unveränderte Signal; ohne Audio-Harmonizer rechnet nichts davon. Beide Regler auf 0 klingt genau wie 2.3. Das Harmonizer-Fenster ist dafür etwas höher; passt es nicht auf den Bildschirm (etwa 1280 × 800 mit Dock), wird es passend verkleinert. Auch beim Umschalten der Double-String-Erkennung während eines Tons bekommt die ausblendende Stimme das entzerrte Signal, damit es nicht klickt.
- **Leersaiten-Dämpfung** (Tracking-Filter) mit drei Einstellungen, im Geigen-Preset und per MIDI: **Stärke** (0–100 %, Standard 75 %, etwa wie 2.3; 0 % dämpft nichts, 100 % am stärksten), **Abklingfenster** (100–2500 ms, Standard 900 ms: so lange nach dem Verlassen der leeren Saite gilt sie als bekannte Störquelle und läuft die Summenfrequenz-Suche; nach dem Einmessen je Saite mit ihrer gemessenen Ausklingzeit skaliert. Die Dämpfung aus 2.3 endet nicht mit dem Fenster, sondern erst, wenn die Saite verklungen ist, sonst fiele ein lang gehaltener Ton über einer langsam ausklingenden leeren Saite in die Unteroktave) und **Re-Trigger** (Niedrig, Mittel = wie 2.3, Hoch: wie leise ein neuer Strich auf der leeren Saite selbst sein darf, um die Dämpfung aufzuheben). Nach einem Einmessen mit 2.4 greift sie nur, wenn der vorige Ton höchstens ±15 Cent von der gemessenen leeren Saite lag; vorher gilt wie bisher der halbe Halbton um die Nennstimmung. Neu ist außerdem eine Summenfrequenz-Prüfung (f_Ziel = f_Summe − f_leer, mit Gegenprobe am Restspektrum). Ehrlich: Der Tonabnehmer erzeugt kaum Summentöne, in den Aufnahmen des Geigers zeigte ein Summenton allein in 215 von 219 Fällen auf einen falschen Ton. Deshalb entscheidet weiter der Kammfilter, und die Summenfrequenz wählt nur unter den Tönen, die das Signal ohne die leere Saite wirklich hat; praktisch übernimmt sie nie. Ihre Werte stehen in der Diagnose-Aufnahme (tracking.csv: open_string_decay_active, detected_fopen_hz, detected_fsum_hz, calculated_ftarget_hz, ftarget_confirmed). In den Einmess-Aufnahmen mit den Einstellungen aus der Diagnose bleiben die Fehltöne bei 41 wie in 2.3.1; in 4 der 46 Aufnahmen spielt 2.4 dieselben Töne mit einem um 0,1 bis knapp 6 Cent anderen Pitch-Bend am Tonbeginn (ein Akkord dabei 1 ms früher und mit Anschlag 53 statt 54), und ein Tonwechsel (C2 → B1) kommt 75 ms später, mit einem Pitch-Bend von −116,6 statt −87,7 Cent.
- Neu: ausführliche **Programm- und Architekturdokumentation** als PDF (`docs/VioLogic-Dokumentation.pdf`, Quellen in `docs/dokumentation/`, gebaut mit `tools/build-docs.sh`): Aufbau, Threads, Datenfluss, alle Verfahren mit ihren Gründen, alle Einstellungen und MIDI-Parameter, Versionsgeschichte.
- Einstellungen, Presets und Geigen-Presets aus 2.3 laden ohne Umstellung. Mit den Standard-Einstellungen sendet 2.4 in allen 46 Einmess-Aufnahmen genau dieselben MIDI-Noten wie 2.3.1. Anders klingt ab Werk der Audio-Harmonizer (Piezo-EQ an); wer den Klang von 2.3 möchte, stellt beide neuen Regler auf 0. Eine Einstellungsdatei mit „Auto-Scale“ liest 2.3 als „Externe Chords“.

## 2.3.1

- Behoben: Bei „Ganz sicher“ flatterte die Harmonie (Audio-Harmonizer), während ein Ton zwischen In- und Out-Schwelle ausklang. Die Erkennung wird beim Ausklingen unsicher (die Obertöne überdauern den Grundton, das Rauschen kommt dazu), und „Ganz sicher“ schaltete die Stimmen dabei im Wechsel aus und an. Jetzt gilt ein Ton als ausklingend, sobald sein Pegel unter die In-Schwelle fällt und weiter sinkt: Die Harmonie bleibt stehen, bis der Pegel unter Out fällt oder ein neuer Ton angestrichen wird. Hält sich der Pegel dort (leise weitergespielt), gilt wieder alles wie bisher. In den Einmess-Aufnahmen mit den Einstellungen aus der Diagnose (Ganz, In −39, Out −52) sinken die Aussetzer beim Ausklingen von 124 auf 14.
- Ausklingen: Springt die Erkennung beim Ausklingen auf einen Oberton (Quinte, Oktave darüber) oder die Oktave darunter, behält der Ton seine Tonhöhe und endet nicht vorzeitig, solange er selbst noch zu hören ist; erst Out beendet ihn. Ein neuer Anschlag, der über die In-Schwelle steigt, beginnt wie bisher einen neuen Ton. Ein leise unter der In-Schwelle gebundener Tonwechsel (Quinte, Oktave) wird wie bisher übernommen, und ein fremder Klang, etwa eine andere mitschwingende Saite, hält die Note nicht fest. Ausnahme: Klingt die vorige Saite dabei noch deutlich nach, folgt ein gebundener Wechsel genau eine Oktave (oder Duodezime) hinauf erst, wenn sie verklungen ist oder der Pegel sich hält.
- Behoben: Wird eine leere Saite gezupft, während die Nachbarsaite im Quintabstand noch klingt (z. B. G3 mit nachklingender D4, D4 mit A4), las die Erkennung oft einen viel tieferen Ton, eine oder zwei Oktaven unter der tieferen Saite (G2, D2, A2), denn beide Saiten zusammen wiederholen sich erst dort. Das ergab das Zickzack zwischen dem gespielten Ton und dem tiefen Ton mit „Sprung“-Markierungen in der Grafik. Jetzt entscheidet in diesem Fall, welcher der beiden Töne tatsächlich klingt. Der Ton, der schon klingt, bleibt, bis die andere Saite deutlich lauter ist; so springt auch ein Doppelgriff auf zwei leeren Saiten nicht hin und her. Ein Ton eine Quarte über oder unter dem Saitenpaar (G4 zu klingender D4, E4 zu klingender A4) wird nicht mit der mitklingenden Saite verwechselt; E4 zu klingender A4 kommt jetzt genau als E4 statt als A2. Im Diagnose-Mitschnitt sinken die Töne unter B2 von 18 auf 10, das Zickzack bei G3/D4 ist weg. Die übrigen entstehen, wenn hohe Töne (G4 bis G5) gespielt werden, während leere Saiten mitschwingen; das ist noch offen. In den Einmess-Aufnahmen sinken die Fehltöne auf leeren Saiten von 52 auf 48 (Standard-Einstellungen) bzw. von 46 auf 41 (Einstellungen aus der Diagnose).
- Feste Harmonien (Total Free Voicing und veränderte Voicings „… FV“) im Audio-Harmonizer: Ein Fehler hat sich nicht gefunden. Auch mit ausgeschalteten MIDI-Ausgängen spielt der Harmonizer genau die Stimmen der Matrix; ein neuer Test prüft das jetzt bei jedem Update. Der Fehler oben (G2 statt G3) setzte allerdings auch die festen Harmonien auf einen falschen, sehr tiefen Grundton, sodass sie kaum zu hören waren.
- Einstellungen und Presets bleiben unverändert. Mit den Standard-Einstellungen ändern sich in den Einmess-Aufnahmen nur Töne an solchen Saitenpaaren (siehe oben).

## 2.3.0

- Audio-Harmonizer: Das Knacken bei Saiten- und Oktavsprüngen (etwa F4 → A3) und bei kurzen Fehlerkennungen ist behoben. Ursache war, dass die Harmoniestimmen während des Sprungschutzes jeder einzelnen Tonhöhen-Schätzung folgten; jetzt zählt nur eine klare, stabile Tonhöhe, und solange ein Sprung nicht bestätigt ist, behalten die Stimmen ihre Abstände. In den Einmess-Aufnahmen sinken die Knackser von 317 auf 30 (mit Grundton) bzw. von 476 auf 103 (ohne), die starken Pegelsprünge beim Saitenwechsel von 69 auf 16. Neu im Fenster: **Tonhöhen-Glättung** (0–100 %, Sound-Preset, per MIDI) beruhigt die Tonhöhe der Harmoniestimmen; neue Töne werden sofort übernommen, 0 % klingt wie bisher. Das Fenster ist dafür etwas höher.
- Neu bei „Ansprache“: **Ganz sicher** („Ganz“). Ein Ton (MIDI und Audio) beginnt erst nach einer sehr sicheren Erkennung; bei Zweifel bleiben die Harmoniestimmen still (Ausblenden in 5 ms) und MIDI wechselt nie auf eine unsichere Tonhöhe. In den Einmess-Aufnahmen gegenüber „Sicher“: Fehltöne 127 → 76, Geistertöne 53 → 11, Oktavfehler 5 → 2; Töne setzen im Mittel etwa 4 ms später ein, selten bis etwa 30 ms. Auf den tiefen Saiten setzt die Harmonie dafür öfter kurz aus.
- Neu: **Leersaiten-Dämpfung** (Tracking-Filter, per MIDI, im Geigen-Preset). Klingt eine eben gespielte leere Saite weiter, während auf einer anderen Saite ein neuer Ton beginnt (z. B. leere A-Saite, dann Fis auf der E-Saite), wird ihr Grundton samt Obertönen aus der Tonhöhenerkennung herausgerechnet, für MIDI und den Audio-Harmonizer. Der neue Ton kommt dadurch nach etwa 25 ms richtig statt als falscher Zwischenton (Fis4, D3) oder verspätet; eine frisch angestrichene leere Saite wird nie unterdrückt. Ab Werk aus; aus verhält sich VioLogic genau wie 2.2 und braucht keine zusätzliche Rechenzeit.
- Double-String-Erkennung (Beta) repariert: Zwei Saiten über den einen Tonabnehmer machen die Tonhöhe unscharf, deshalb blieb die Hauptstimme bei Doppelgriffen oft ganz stumm oder sprang auf einen tiefen Unterton. Jetzt starten Doppelgriffe zuverlässig (künstliche Doppelgriffe ohne richtige Hauptnote: 11 von 60 → 0), der zweite Ton bleibt stehen, wenn sein schwacher Grundton eine Oktave falsch gelesen wird, und aus der Oktave der Hauptstimme oder dem vorigen Ton eines Laufs entsteht kein falscher zweiter Ton mehr. Neu: **„Double: 2. Ton“** in der MIDI-Spalte schickt den zweiten Ton auf einen eigenen Kanal, denn ein einstimmiger (Mono/Legato-)Klang in MainStage spielt sonst nur einen der beiden Töne. Die Notenanzeige zeigt bei einem Doppelgriff beide Töne groß („A3 + C4“). Der zweite Ton folgt weiter „Nur Töne der Tonart“; zum Testen den Filter aus oder in der Tonart spielen und eine Oktav-Harmonieart wählen.
- Echtzeit-Grafik mit klaren Ebenen: Die erkannte Tonhöhe ist immer eine weiße Linie im Vordergrund, mit ihrem Vibrato. Dahinter zeigt der Hintergrund orange, wo MIDI gesendet wird, grün, wo der Audio-Harmonizer spielt (beides zugleich: oben orange, unten grün), und rot, wo der Pegel über der In-Schwelle liegt, aber nichts erklingt, mit dem Grund („kein Ton“, „Sprung“, „Tonart“, „unsicher“). MIDI-Balken und die große Note sind orange statt rot, die Stimmen des Audio-Harmonizers grün. Bei ausgeschalteter Erkennung bleibt die Grafik stehen; die letzten 10 Minuten lassen sich mit Scrollbalken (Zeit und Tonhöhe), Mausrad oder Ziehen durchsehen und weiter zoomen.
- Neu: **Diagnose-Aufnahme (10 min)**. VioLogic hält im Hintergrund laufend die letzten 10 Minuten bereit: das Signal der Geige, den Klang des Audio-Harmonizers, alle Erkennungsdaten (Tonhöhe, Pegel, Noten, Gründe für Stille), das gesendete MIDI und die Einstellungen, samplegenau auf einer gemeinsamen Zeitachse. **„Diagnose speichern …“** (unten im Hauptfenster und unter Einstellungen → Diagnose) legt alles als Ordner „VioLogic Diagnose <Datum Uhrzeit>“ ab (WAV, CSV, MIDI-Datei, Einstellungen), den man zur Fehleranalyse weitergeben kann; die Aufnahme läuft dabei weiter. Ab Werk an, etwa 185 MB Arbeitsspeicher bei 48 kHz und kaum Rechenzeit; ausgeschaltet belegt sie nichts.
- **Harmonie halten** hat zwei Modi: kurz drücken friert den Akkord ein bzw. gibt ihn frei; 4 Sekunden halten friert sofort ein und schaltet in den Step-Modus, in dem jeder kurze Druck sofort den gerade gespielten Akkord übernimmt (MIDI: Note-offs des alten, Note-ons des neuen Akkords; Audio: knackfreie Überblendung). Erneut 4 Sekunden halten führt zurück und beendet den Akkord. Das gilt für die Taste, MIDI (neuer Parameter „Harmonie halten (Taster, 4 s = Step)“, Note oder Controller als Taster), die Performance-Ansicht und das Kopfnicken; neuer MIDI-Parameter „Freeze Harmonie: Step-Modus an/aus“. Eine Zuweisung auf „Freeze Harmonie“ aus 2.2 schaltet weiter an und aus, ein rastender Fußschalter bleibt also wie gewohnt; im Step-Modus nimmt dort jedes Einschalten den gespielten Akkord.
- **Eigene Voicings:** Das aktuelle Voicing lässt sich im Voicing-Menü unter eigenem Namen speichern, wieder aufrufen, umbenennen und löschen, dauerhaft für die ganze App, unabhängig von den Presets.
- Neuer Schalter **„MIDI an/aus“** im Hauptfenster neben „Erkennung an“: schaltet MIDI-Hauptstimme und MIDI-Harmonien zusammen und stellt beim Einschalten genau die vorherigen wieder her; auch per MIDI.
- MIDI-Spalte: „Dynamik-Glättung“ und „Anschlagstärke“ teilen sich einen Platz (die Glättung wirkt nur bei „Anschlag und Verlauf“, die Anschlagstärke nur bei „Feste Stärke“), so passt „Double: 2. Ton“ dazu.
- MIDI-Zuweisungen aus 2.2 wirken unverändert: „Ansprache“ teilt den Controller weiter in Schnell, Normal und Sicher; „Ganz sicher“ hat den eigenen Parameter „Ansprache: Ganz sicher an/aus“. Ist bei „Double: 2. Ton“ der Harmonie-Kanal gewählt, gehört der zweite Ton dort zur MIDI-Hauptstimme (er klingt auch bei „MIDI-Harmonien“ aus). „MIDI an/aus“ merkt sich auch über einen Neustart, welche Ausgänge an waren.
- Einstellungen, Presets und Geigen-Presets aus 2.2 laden ohne Umstellung; alle neuen Schalter starten aus (außer der Diagnose-Aufnahme), Tonhöhen-Glättung bei 0 %. Mit diesen Werten sendet 2.3 in den Einmess-Aufnahmen genau dieselben MIDI-Noten wie 2.2. Anders klingt der Audio-Harmonizer bei Sprüngen und Fehlerkennungen (siehe oben).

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
