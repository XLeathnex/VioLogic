<p align="center">
  <img src="assets/github/banner.png" alt="VioLogic – Deine Geige als MIDI-Controller" width="100%">
</p>

<p align="center">
  <a href="https://github.com/XLeathnex/VioLogic/releases/latest"><b>Neueste Version laden</b></a> ·
  <a href="#installation-auf-dem-mac">Installation</a> ·
  <a href="CHANGELOG.md">Was ist neu</a>
</p>

VioLogic hört über das Audio-Interface auf deine Geige und gibt ihre Tonhöhe als MIDI aus.
Die App legt dafür einen virtuellen MIDI-Ausgang an, den MainStage, Logic und andere Programme
wie ein angeschlossenes Keyboard sehen. Er heißt **VioLogic**. Wer von einer früheren Version
kommt (dort hieß er „Archet“ oder „ViolinMIDI“), ordnet ihn in MainStage einmal neu zu.

Von Version 1.2 bis 1.5 hieß die App Archet, bis 1.1 ViolinMIDI.

Sie ist einstimmig, auf gestrichene Saiten abgestimmt und für eine 7-saitige Geige mit
Tonabnehmer ausgelegt (B♭1 bis A7).

## Neu in 3.0

- **Klassisch Pur** lässt Tonhöhe, Pegel, Akkord und die Schalter für Audio und MIDI
  beim Bearbeiten eines Klangs im Blick. Die sechs Bereiche liegen links unter der
  Anzeige. Der Schalter **DE** wechselt zu Englisch und **EN** zurück zu Deutsch.
- Im Bereich **Effekte** bietet der erste Platz den direkten Vergleich
  **A Original** und **B Neu**. Die vier Plätze darunter lassen sich frei belegen
  und verschieben. Wähle **Effekt-Preset** für *Geige pur*, *Gitarre clean* oder
  *Gitarre verzerrt*. Zum Spielen der eigenen Stimme **Audio Solo** einschalten.
- Das Menü **Einstellungen → Audio** bietet vier Stereo-Busse für bis zu 16
  Ausgänge. Die Zuordnung gilt für alle Sounds. Für die herkömmliche
  Stereosumme bleibt der Schalter **Vier Stereo-Busse** aus.
- **Erkennung** reagiert auf kurze neue Töne bei nachklingenden Leersaiten.
  In der Grafik und in der Diagnose stehen die Gründe für ausbleibende Ausgaben.
- [Einstieg und Signalwege](docs/dokumentation/08h-bedienung.md)
  · [Klangvergleich](docs/dokumentation/08f-klang.md)
  · [Effektregler und Fachliteratur](docs/dokumentation/08g-effekte.md)

## Neu in 2.7

- **Gleichzeitig treten und anstreichen.** Wähle **Step** neben „Harmonie halten“.
  Unter **Tracking-Filter → Mute-Toleranz** stellst du ein, wie lange Step in einer Pause
  auf die neue Note wartet. Starte mit 100 ms. Bei 0 ms löst ein Druck in Stille sofort.
- **Leersaiten-Dämpfung** gibt dem neuen Bogenansatz schon bei der Tonerkennung Vorrang.
  Das hilft auch der Tonhöhenanzeige, wenn eine leere Saite noch mitschwingt.
- **Smart Voicing** bietet Dreiklang und Powerchord. Die Schalter für Erweiterungen geben
  mögliche Farben frei. Mit „Klangfarbe“ bestimmst du, wie oft sie bei passender Melodie
  und Tonart erklingen. Lege auch Melodierolle, Register und Bass im Sound-Preset fest.
- **Hall / Crazy-Grains** kann Solo und Harmonien auf Audio und MIDI getrennt ansteuern.
  Probiere **Polarlicht** mit Audio Solo, 90 % Space und 60 % Grain-Ducking. Spiele einen
  langen Ton und lass dann Platz für die Wolke. Für einen reinen Effektrückweg kannst du
  den Audio-Harmonizer ausschalten. Die trockene Geige hörst du dann über dein Monitoring.
- **Beim Update** wird der bisherige Space-Bereich auf die ersten 30 % des Reglers abgebildet.
  „Spielüberlappung“ und „Ausklingen“ entfallen auch bei alten Sounds. Schalte bei Bedarf
  Hall oder Crazy-Grains ein. Der **Harmonie-Offset** bleibt auch bei hohem Audiopegel wirksam.

## Neu in 2.6

- **Hall und Crazy-Grains** findest du im Audio-Harmonizer. Probiere einen kurzen Strich
  mit **Glasregen** und einen langen mit **Polarlicht**. **Zeitspiegel** spielt Teile des
  Signals rückwärts. **Holzsaal** lässt den Ton dicht und natürlich ausklingen.
  Die Tasten ändern nur die Effekte. Speichere den Klang anschließend als Sound-Preset.
- **Hold / Step** wählst du direkt neben „Harmonie halten“. In Step übernimmt jeder
  Druck den aktuellen Akkord. In der Pause löst er ihn. Für *ChordsMidi* „Freeze Harmonie“
  auf Kanal 1, CC 25 legen. 127 löst aus und 0 gibt den nächsten Druck frei.
- **Smart Voicing** wählt Umkehrungen passend zum letzten Akkord. Septime und None
  kannst du über die Bogenlautstärke hinzufügen. **MPE Lower Zone** gibt jeder Stimme
  einen eigenen Kanal. Ältere MPE-Presets behalten ihre Kanäle.
- **Harmonie-Offset** senkt nur die Begleitstimmen in Audio und MIDI. Auf einem gemeinsamen
  MIDI-Kanal kann der Dynamik-Controller die Stimmen nur zusammen regeln. Dort wird der
  Abstand zum Grundton über die Anschlagstärke eingestellt.
- **Krächz-Filter** dämpft Geräusche vor den Effektstimmen. Die Leersaiten-Dämpfung
  prüft Nachschwinger für beide Ausgänge. Die Diagnose zeichnet Tonhöhenverhältnis und
  Sprungschutz des Audio-Harmonizers auf.
- **BlackHole** übernimmt die Geräterate und sperrt den Direktmonitor. Bei einer eigenen
  Geigenspur in MainStage auch „Grundton in Harmonien“ ausschalten, falls ausschließlich
  die Begleitstimmen gewünscht sind.

## Prüfstand 2.5 · VMP 1.0

Unter **Einstellungen → VMP** lässt sich eine zweite virtuelle MIDI-Quelle einschalten.
Sie heißt **VioLogic VMP**. In der Band nur diese Melodiequelle auswählen, damit keine
Note doppelt ankommt. In Standard-MIDI Hauptstimme und Harmonie auf getrennte Kanäle legen.
MPE Lower Zone verteilt die Stimmen automatisch. Der bisherige
Port bleibt erhalten. Der Direktmonitor ist beim Start aus und gilt nur für die Sitzung.

Standard-MIDI funktioniert ohne Hersteller-ID. Die [VMP-Spezifikation](docs/protocol/VMP-1.0.md)
beschreibt die zusätzlich mögliche Kontextübertragung und den privaten Testbetrieb.
[Prüfergebnisse](docs/IMPLEMENTATION_STATUS.md) und [Mac-Testplan](docs/MAC.md) vor einer
Freigabe beachten. Der komplette Geräte- und Bühnentest steht aus.

## Neu in 2.4

- **Auto-Scale** als dritte [Harmonie-Quelle](#auto-scale) neben fester Tonart und externen Chords:
  VioLogic erkennt die Tonart aus den zuletzt gespielten Tönen, die Harmonie (MIDI und Audio)
  folgt ihr; ein Klick auf die angezeigte Tonart hält sie fest (Lock Scale).
- **[Intonationsanzeige](#intonationsanzeige)** unter der großen Note: Zielton, Abweichung in Cent
  ohne das Vibrato, grün innerhalb von ±5 Cent, ▲/▼ zeigen die Richtung; temperiert oder rein in
  der Tonart.
- **Einmessen der 1. und 3. Lage** und ein **[Piezo-EQ](#audio-harmonizer)** im Audio-Harmonizer,
  der sich nach der geschätzten Saite und Lage richtet: weniger schrille Piezo-Spitzen auf den
  hohen Saiten, etwas mehr Präsenz auf den tiefen.
- **Leersaiten-Dämpfung** mit Stärke, Abklingfenster und Re-Trigger; nach dem Einmessen greift sie
  genau an den gemessenen leeren Saiten.
- Eine ausführliche **Programmdokumentation** als PDF: [docs/VioLogic-Dokumentation.pdf](docs/VioLogic-Dokumentation.pdf).

## Neu in 2.3.1

- **„Ganz sicher“ beim Ausklingen:** Klingt ein Ton unter der In-Schwelle aus, bleibt die Harmonie
  stehen, bis Out erreicht ist, statt zu flattern; Sprünge der Erkennung auf Obertöne beenden oder
  verändern den Ton dort nicht mehr, solange er selbst noch klingt.
- **Gezupfte leere Saiten:** Klingt die Nachbarsaite im Quintabstand noch, springt die Erkennung
  nicht mehr ein oder zwei Oktaven zu tief (G3 mit klingender D4 wurde G2, D4 mit A4 wurde D2).

## Neu in 2.3

- **[Audio-Harmonizer](#audio-harmonizer):** kein Knacken mehr bei Saiten- und Oktavsprüngen und
  bei kurzen Fehlerkennungen, keine Pegelsprünge beim Saitenwechsel; neu die „Tonhöhen-Glättung“.
- **Ansprache „Ganz sicher“:** Töne (MIDI und Audio) beginnen erst bei sehr sicherer Erkennung,
  bei Zweifel bleibt es still.
- **Leersaiten-Dämpfung** (Tracking-Filter): Eine nachklingende leere Saite stört den nächsten Ton
  auf einer anderen Saite nicht mehr.
- **Double-String-Erkennung (Beta) repariert:** Doppelgriffe über den Tonabnehmer starten jetzt
  zuverlässig, der zweite Ton kann auf einen eigenen MIDI-Kanal gehen, die Anzeige zeigt beide.
- **[Echtzeit-Grafik](#die-echtzeit-grafik):** die erkannte Tonhöhe weiß im Vordergrund, dahinter
  orange (MIDI), grün (Audio-Harmonizer) und rot (Pegel da, aber nichts erklingt, mit Grund). Bei
  ausgeschalteter Erkennung bleibt sie stehen und lässt sich über 10 Minuten durchscrollen.
- **[Diagnose-Aufnahme](#diagnose-aufnahme):** die letzten 10 Minuten (Geige, Harmonizer,
  Erkennung, MIDI, Einstellungen) auf einer Zeitachse, mit „Diagnose speichern …“ als Ordner zum
  Weitergeben.
- **Harmonie halten mit Step-Modus** übernimmt bei jedem Druck den aktuell gespielten Akkord.
  Seit 2.6 wählt man Hold oder Step direkt am Schalter.
- **Eigene Voicings** mit Namen speichern; **„MIDI an/aus“** direkt im Hauptfenster.

Was in 2.2 neu war, und alles Weitere steht im [CHANGELOG](CHANGELOG.md).

## Installation auf dem Mac

Das ist nur einmal nötig. Spätere Versionen holt die App selbst, siehe „Updates“.

### Mit einer Zeile im Terminal

1. Das Programm „Terminal“ öffnen (mit Cmd + Leertaste danach suchen).
2. Diese Zeile einfügen und Enter drücken:

   ```
   curl -fsSL https://raw.githubusercontent.com/XLeathnex/VioLogic/main/install.sh | bash
   ```

3. Die App wird geladen, in „Programme“ gelegt und gestartet. Beim ersten Start fragt macOS nach
   dem Mikrofon-Zugriff. Mit „Erlauben“ bestätigen, sonst kommt kein Signal an.

Dafür muss nichts weiter installiert sein. Eine App unter den früheren Namen Archet oder
ViolinMIDI wird dabei entfernt, Einstellungen und Presets bleiben. Liegt schon eine ältere
VioLogic-App in „Programme“ und macOS lässt das Ersetzen nicht zu, sagt die Zeile das. Dann die
alte App in den Papierkorb legen und die Zeile noch einmal ausführen.

### Von Hand

1. `ViolinMIDI-macOS.zip` von der [Seite mit den Versionen](https://github.com/XLeathnex/VioLogic/releases/latest)
   laden und doppelklicken. Es entsteht `ViolinMIDI.app` (der Dateiname ist aus Gründen der
   Update-Kompatibilität geblieben).
2. Die App in den Ordner „Programme“ ziehen und dort in `VioLogic.app` umbenennen.
3. Die App ist nicht bei Apple registriert. macOS blockiert deshalb den ersten Start, wenn die
   Datei über den Browser kam. Einmalig im Terminal ausführen:

   ```
   xattr -dr com.apple.quarantine /Applications/VioLogic.app
   ```

   Alternativ: App starten, die Meldung schließen, dann unter Systemeinstellungen →
   Datenschutz & Sicherheit auf „Dennoch öffnen“ klicken.
4. Beim ersten Start den Mikrofon-Zugriff erlauben.

Voraussetzung: macOS 11 oder neuer, Intel oder Apple Silicon.

## Einrichtung

### In VioLogic

1. **Einstellungen…** öffnen, das Interface und den Eingang wählen, an dem die Geige hängt.
   Puffergröße so klein wie möglich (64 oder 128 Samples). Die Abtastrate nicht verändern,
   sie gilt für alle Programme am Interface.
2. Kräftig spielen und die **Eingangsverstärkung** so stellen, dass der Pegelbalken weit nach
   rechts geht, ohne gelb zu werden (gelb heißt übersteuert).
3. Nicht spielen und die **In-Schwelle** (die hohe weiße Marke am Pegelbalken) knapp über das
   Grundrauschen legen.
4. Einen Ton spielen: Die große Anzeige zeigt die Note in Orange (grün, wenn nur der
   Audio-Harmonizer spielt), darunter steht „MIDI-Note …“.

Die Schritte 2 und 3 und noch einiges mehr erledigt auch **Einmessen …** oben im Fenster, siehe
[Automatisches Einmessen](#automatisches-einmessen). Die Werte landen im Geigen-Preset der
Geige (Spalte „Eingang“, ganz oben).

### In MainStage

1. VioLogic zuerst starten, dann MainStage. Der MIDI-Ausgang „VioLogic“ erscheint dort als
   MIDI-Gerät.
2. Ein Software-Instrument anlegen. Steht dessen Keyboard-Eingang auf „Alle“, spielt die Geige
   es sofort.
3. Den **Pitch-Bend-Bereich des Instruments** auf denselben Wert stellen wie in VioLogic.
   Ab Werk stehen die meisten Instrumente auf ±2 Halbtöne, das ist auch hier die Voreinstellung.
   Für lange Glissandi beide Seiten auf ±12 oder ±24 stellen.
4. Im Channel-Strip-Informationsfenster unter „MIDI-Eingang“ dürfen Pitch Bend und
   Expression (CC11) nicht herausgefiltert werden.

Die Menünamen in MainStage sind aus der Dokumentation übernommen und können je nach Version
leicht abweichen.

### Wenn andere MIDI-Geräte mit angeschlossen sind

MainStage wirft alle MIDI-Geräte zusammen. VioLogic sendet neben den Noten laufend Pitch Bend
und, bei „Dynamik: Anschlag und Verlauf“, Expression (Regler Nr. 11). Dieselbe Nummer benutzen
Expression-Pedale, deshalb können sich Regler anderer Geräte mitbewegen.

- Oben im Fenster einen eigenen **MIDI-Kanal** wählen, den kein anderes Gerät benutzt.
- In MainStage im Layout-Modus ein eigenes Keyboard-Bedienelement für die Geige anlegen und ihm
  den MIDI-Ausgang von VioLogic zuweisen. Den übrigen Bedienelementen ihr jeweiliges Gerät zuweisen
  statt „Alle“.
- Schnelle Abhilfe ohne Umbau: „Dynamik“ auf „Nur Anschlag“ stellen. Dann sendet die App keine
  Expression mehr.

## Bedienung

| Einstellung | Wirkung |
| --- | --- |
| **Stufenlos** (Taste 1) | Pitch Bend folgt der Saite exakt, mit Glissando und Vibrato. |
| **Vibrato geglättet** (Taste 2) | Glissando wird übertragen, Vibrato bis etwa ±40 Cent herausgefiltert. |
| **Halbtöne** (Taste 3) | Kein Pitch Bend. Beim Rutschen wird jeder erreichte Halbton neu angeschlagen. |
| **Pitch-Bend-Bereich** | Muss zum Instrument passen, ±0,2 bis ±48 Halbtöne. Der Bend (14 Bit, Mitte 8192) wird genau auf den Bereich skaliert und bleibt darüber bei 0 bzw. 16383 stehen. Erreicht ein Glissando den nächsten Halbton außerhalb des Bereichs, wird neu angeschlagen. |
| **Vibrato-Glättung** | Wie stark „Geglättet“ das Vibrato herausfiltert, 0 bis 100 %. |
| **Erkennung an/aus** (Leertaste) | Grün an, rot aus. Aus beendet sofort alle Noten und sendet nichts mehr; die Echtzeit-Grafik bleibt stehen. |
| **MIDI an/aus** | Neben „Erkennung an“: schaltet MIDI-Hauptstimme und MIDI-Harmonien zusammen aus, der Audio-Harmonizer spielt weiter. Beim Einschalten kommen genau die vorher eingeschalteten zurück (beide, wenn keine an war). Auch per MIDI. |
| **Geigen-Preset** | Was zur Geige gehört: Saitenzahl, Verstärkung, In- und Out-Schwelle, Tracking-Filter, tiefster Ton, Kamera-Totzone, Pegel je Saite und (2.4) die Saitendaten aus dem Einmessen (Tonhöhe und Ausklingzeit der leeren Saiten, Klang-Fingerabdruck der 1. und 3. Lage). Sound-Presets ändern diese Werte nicht. Über „…“: neues Geigen-Preset, umbenennen, löschen, automatisch einmessen. Beliebig viele, etwa eins pro Geige oder Tonabnehmer. |
| **Harmonie-Quelle** | „Feste Tonart“ (wie bisher), „Externe Chords“: Die Harmonie folgt den Akkorden eines Keyboards, siehe [Externe Chords](#externe-chords), oder „Auto-Scale“: Sie folgt der Tonart, die VioLogic aus dem Gespielten erkennt, siehe [Auto-Scale](#auto-scale). Rechts daneben steht der Akkord bzw. die Tonart, die gerade gilt. Die Quelle wird mit dem Preset gespeichert; ein Preset aus 2.0 lädt mit „Feste Tonart“. |
| **Tonart / Skala** | Grundton und Skala: Dur, natürliches, harmonisches und melodisches Moll, Dorisch, Mixolydisch, Phrygisch, Phrygisch Dominant, Lydisch, Lokrisch, Dur- und Moll-Pentatonik, Blues-Skala. In der Liste steht unter jedem Namen, wofür die Skala typisch ist. Bei externen Chords die Tonart, mit der die Erkennung beginnt. |
| **Nur Töne der Tonart** | Fremde Töne werden nicht angeschlagen und beenden die laufende Note. Rutscht der Finger in einen Ton der Skala, beginnt dieser. Bei externen Chords gilt die Skala des aktuellen Akkords. |
| **Nur Pentatonik-Töne** | Lässt nur die fünf Töne der Pentatonik durch: bei fester Tonart die der Skala, bei externen Chords die zum Akkord passende. |
| **Ton halten** | Gilt für jeden Ton-Filter: Der letzte gültige Ton klingt bei fremden Tönen weiter, bis ein passender Ton kommt oder der Pegel unter die Out-Schwelle fällt. (Hieß bis 2.0 „Pentatonik-Ton halten“ und wirkte nur bei Skalen mit weniger als sieben Tönen; Einstellungen von dort bleiben so, wie sie klangen.) |
| **Harmonie** | Zu jedem Ton erklingen die Stimmen des Voicings auf dem Harmonie-Kanal, immer auf festen Halbtönen ohne Pitch Bend, mit dem gespielten Ton, solange „Grundton in Harmonien“ an ist. Der Akkord richtet sich nach der Tonhöhe, die wirklich klingt: Gleitet ein Ton von C nach D, wird aus C-Dur nach 30 ms D-Moll, statt dass C-Dur mitgebogen wird. |
| **Smart Voicing** | Öffne oben im Voicing-Menü „Smart Voicing“. Wähle **Dreiklang** oder **Powerchord** (Grundton und reine Quinte). Beim Dreiklang erlaubst du mit sus2, sus4, 7, 7/9 und add9 einzelne Erweiterungen. Die App wählt passend zu Tonart und Melodieverlauf. Passt keine oder ist keine erlaubt, bleibt der Dreiklang. MIDI und Audio verwenden dieselben Stimmen. Das gilt bei fester Tonart und Auto-Scale. Externe Chords und Double nutzen die Matrix. |
| **Klangfarbe** | 0 % spielt nur Dreiklang oder Powerchord. Bei 33 % hörst du gelegentlich einen Vorhalt oder add9. 66 % ist die Voreinstellung für eine ausgewogene Mischung. 100 % lässt auch spannungsreichere Klänge zu. „Dynamik für 7 und 9“ setzt für diese Erweiterungen zusätzlich eine RMS-Schwelle. Alle Einstellungen gehören zum Sound-Preset. |
| **Rolle der Melodie und Register** | Die Geige kann Grundton, Terz, Quinte oder Oberstimme spielen. „Automatisch“ berücksichtigt die vorherige Harmonie. Die Stimmführung sucht kurze Wege, Drop-2 setzt die zweithöchste Stimme eine Oktave tiefer. „Grundton im Bass“ hält den Akkordgrundton unten. Die Registergrenzen verschieben erzeugte Stimmen in passenden Oktaven. Stimmen ohne Platz entfallen. Der Soloton bleibt unverändert. |
| **Voicing** | „Total Free Voicing“ bietet bis zu 10 eigene Stimmen zwischen −24 und +24 Halbtönen. Dann Enger Dreiklang (1-3-5), Septakkord (1-3-5-7), Open (1-5-10), Power (1-5-8), Quart (1-4-7), Terz-Duett, Sexten-Duett und fünf Oktav-Voicings (bei diesen klingen nur die genannten Oktaven). Nach der Wahl öffnet sich die Intervall-Matrix mit den Stimmen der Harmonieart (wieder über „…“). Dort lassen sich Töne hinzufügen und abwählen; die veränderte Harmonieart heißt dann zum Beispiel „Enger Dreiklang FV“, „Zurücksetzen“ holt die reine zurück. Mit dem Preset gespeichert. Unter **Eigene Voicings** im selben Menü lässt sich das aktuelle Voicing mit eigenem Namen speichern, später wieder aufrufen, umbenennen und löschen; diese Liste gilt für die ganze App, unabhängig von den Presets. |
| **Harmonie-Modus** | Diatonisch: Jeder Abstand der Matrix wird als Tonstufe gelesen (kleine oder große Terz = die Terz, Quinte = die Quinte) und in der Tonart abgezählt, so entstehen je nach Stufe Dur-, Moll- oder verminderte Akkorde. Das gilt für alle Matrix-Voicings, auch das Total Free Voicing. Smart Voicing folgt der Tonart. Der Powerchord verwendet immer die reine Quinte. Chromatisch: genau die Halbtonabstände der Matrix. Ein Ton außerhalb der Tonart bekommt auch diatonisch die Abstände, wie sie sind. Bei externen Chords stehen hier vier Modi, siehe [Externe Chords](#externe-chords). |
| **Grundton in Harmonien** | An (Standard): Enthält das Voicing den Grundton (0 Halbtöne), klingt er auf dem Harmonie-Kanal mit; im Audio-Harmonizer kommt dafür die Geige selbst unbearbeitet in die Harmoniespur, wenn „Nur Harmoniestimmen“ an ist. Aus: nur die eigentlichen Harmonie-Intervalle. Die Hauptstimme bleibt davon unberührt. |
| **Glissando-Sperre** | An: Rutscht der Finger ohne neuen Bogenstrich, bleibt die Harmonie (MIDI und Audio) auf der zuletzt angestrichenen Note; ein sauberer Fingerwechsel oder ein neuer Strich nimmt sie sofort mit. Vibrato folgt weiter über die Vibrato-Kopplung. MIDI-Harmonie und Audio-Harmonizer entscheiden dabei immer gleich; die Sperre braucht einen eigenen Harmonie-Kanal, sehr langsames Rutschen (unter etwa 6 Halbtönen pro Sekunde) nimmt die Harmonie mit. Aus: Die Harmonie folgt jeder Bewegung. |
| **MIDI-Hauptstimme / MIDI-Harmonien** | An (Standard): VioLogic sendet die Hauptstimme bzw. die Harmonien als MIDI. Aus: Diese MIDI-Ausgabe schweigt, klingende Noten enden sofort; der Audio-Harmonizer spielt weiter. Im Hauptfenster als „Aus“ bei MIDI-Kanal und Harmonie-Kanal, in der Performance-Ansicht als großer Schalter, per MIDI und im Preset. |
| **Double (Beta)** | Double-String-Erkennung: erkennt zwei gleichzeitig gestrichene Saiten über den einen Tonabnehmer; die Notenanzeige zeigt dann beide Töne („A3 + C4“). Wohin der zweite Ton geht, bestimmt „Double: 2. Ton“ in der MIDI-Spalte. Die Harmonien bestehen nur aus Oktaven (−24, −12, +12, +24) für beide Töne, also eine Oktav-Harmonieart wählen (z. B. „Oktave unten und oben“), sonst klingt nur der Grundton mit. Sprungschutz und Glissando-Sperre sind aus und gesperrt angezeigt, ebenso alles, was dann nicht wirkt (andere Voicings, Dreiklang, Harmonie-Modus, Externe Chords); beim Ausschalten gilt wieder das Geigen-Preset. Der zweite Ton folgt allen Einstellungen der Hauptstimme, auch „Nur Töne der Tonart“ und „Ton halten“: Ein Doppelgriff mit einem tonartfremden Ton erklingt nur mit dem passenden Ton. Oktav-Doppelgriffe erkennt die Beta bewusst nicht; mitklingende leere Saiten können auf den tiefen Saiten ab und zu als zweiter Ton erscheinen (die Leersaiten-Dämpfung hilft). Aus: läuft nichts davon mit. |
| **Solo halten / Harmonie halten** | „Solo“ friert die Melodie ein, „Harmonie“ den Akkord. Die andere Spur folgt weiter deinem Spiel. Neben „Harmonie“ wählst du **Hold** oder **Step**. In Hold friert der erste Druck die aktuelle oder nächste Harmonie ein, der zweite gibt sie frei. In Step ersetzt jeder Druck den gehaltenen Akkord durch den gerade gespielten. In einer Pause hält Step den bisherigen Akkord bis zur nächsten erkannten Harmonie oder bis zum Ende der Mute-Toleranz (0–300 ms, Standard 100 ms). Danach ist der nächste Ton frei. Das gilt auch für das Pedal, die Performance-Ansicht und Kopfnicken. Das Sound-Preset speichert den Modus und die Mute-Toleranz. „Alle Noten aus“ und „Erkennung aus“ lösen beide Spuren. |
| **In-Schwelle / Out-Schwelle** | Über der In-Schwelle kann ein Ton beginnen, erst unter der Out-Schwelle endet er. Die Out-Schwelle liegt nie über der In-Schwelle. |
| **Tracking-Filter** | Fünf Schutzfunktionen in einem Feld. Anstreich-Schutz (wartet am Tonbeginn bis zu 60 ms, wenn auch die Oktave darunter möglich ist) und Oktavsprung-Sperre (ein Oktavsprung im Ton muss bis zu 100 ms anhalten). Sprungschutz: Kurz nach einem Tonbeginn wird ein Sprung ab dem gewählten Intervall erst nach der Sperrzeit gespielt; ein kurz angerissener Nachbarton fällt so weg, ein gewollter Sprung kommt um die Sperrzeit später. Überbrückung: So lange hält der Ton, wenn die Tonhöhe kurz nicht zu erkennen ist (Bogenwechsel), solange der Pegel über der Out-Schwelle bleibt; auf den tiefen Saiten wirkt sie erst ab etwa 45 ms. **Leersaiten-Dämpfung** (ab Werk aus, auch per MIDI, im Geigen-Preset): Klingt eine eben gespielte leere Saite weiter, während auf einer anderen Saite ein neuer Ton beginnt (etwa leere A-Saite, dann Fis auf der E-Saite), wird sie samt Obertönen aus der Erkennung herausgerechnet, für MIDI und Audio-Harmonizer; der neue Ton kommt sofort richtig statt als falscher Zwischenton. Eine frisch angestrichene leere Saite wird nie unterdrückt. Darunter (2.4, ebenfalls im Geigen-Preset und per MIDI): **Stärke** (0–100 %, Standard 75 %, etwa wie 2.3; 0 % dämpft nichts), **Abklingfenster** (100–2500 ms, Standard 900 ms: so lange nach dem Verlassen der leeren Saite gilt sie als Störquelle; nach dem Einmessen je Saite mit ihrer gemessenen Ausklingzeit skaliert) und **Re-Trigger** (Niedrig, Mittel, Hoch: wie leise ein neuer Strich auf der leeren Saite selbst sein darf, um die Dämpfung sofort aufzuheben; Mittel wie 2.3). Nach einem Einmessen mit 2.4 greift sie nur, wenn der vorige Ton höchstens ±15 Cent von der gemessenen leeren Saite lag, sonst innerhalb eines halben Halbtons um die Nennstimmung. Aus: genau wie 2.2, ohne zusätzliche Rechenzeit. |
| **Harmonie-Offset** | −50 % bis 0 %. Der gespielte Ton behält seinen Pegel. Nur die Begleitstimmen werden leiser. Spielen sie auf demselben MIDI-Kanal wie der Grundton, ändert sich ihre Anschlagstärke beim nächsten Ton. Auf eigenen Kanälen reagieren laufende Dynamik-Controller sofort. |
| **MIDI-Effekte** | Unter **Hall / Crazy-Grains** wählst du Solo und Harmonien einzeln oder zusammen. Hall sendet CC 91 an das empfangende Instrument. Für getrennten Hall brauchen beide Stimmen unterschiedliche Kanäle. Crazy-Grains erzeugt kurze zusätzliche MIDI-Noten. Gespielte Töne haben Vorrang. |
| **Artikulation** | Aus, Sanft oder Stark: Ein steiler Tonanfang (gezupft) bekommt eine hohe, ein weicher (gestrichen) eine niedrige Anschlagstärke. Verzögert nichts. Auf den tiefsten Saiten ist der Unterschied kleiner. |
| **Werks-Preset „Lowest Latenz“** | Im Preset-Menü ganz oben. Stellt Ansprache auf „Schnell“, Bewegung auf „Stufenlos“, alle Glättungen auf null und den Audio-Puffer auf die kleinste Größe ab 64 Samples. Das Geigen-Preset (Verstärkung, Schwellen, Tracking-Filter, tiefster Ton, Totzone) bleibt; ist dort der Sprungschutz an, sagt die Statuszeile das. Tonart, Harmonie, Audio-Harmonizer, MIDI-Einstellungen und Kamera-Zuordnungen bleiben ebenfalls. |
| **Presets** | Oben im Fenster: alle Einstellungen unter einem Namen speichern, laden, umbenennen, löschen, außer dem Geigen-Preset, „Nur Harmoniestimmen (Wet)“ und der Einrichtung der Kamera, die beim Laden bleiben, wie sie sind. Von der Kamera gehören die Zuordnungen zum Preset (Pad-Achsen, Kopf-Gesten, Schnecken-Geste, siehe [Kamera-Steuerung](#kamera-steuerung)); ein Preset aus 2.1 hat keine und lässt die aktuellen stehen. Jedes Preset hat einen Platz von 001 bis 128 und liegt als lesbare JSON-Datei im Preset-Ordner („…“ → „Preset-Ordner zeigen“). |
| **Dynamik: Anschlag und Verlauf** | Anschlagstärke plus laufender Controller: An- und Abschwellen des Bogens steuert das Instrument. |
| **Dynamik: Nur Anschlag** | Velocity aus dem Pegel beim Tonbeginn, danach keine Dynamikdaten. |
| **Dynamik: Feste Stärke** | Jede Note mit derselben Velocity, eingestellt unter „Anschlagstärke“ (sie steht dann am Platz der Dynamik-Glättung). |
| **Dynamik-Ziel** | Welcher Controller den Verlauf trägt: CC11 (Expression), CC1 (Modwheel), CC2 (Breath) oder CC1 und CC11 zusammen. |
| **Dynamik-Glättung** | 0 bis 150 ms. Glättet schnelle Pegelschwankungen des Bogens im Controller. Wirkt nur bei „Anschlag und Verlauf“; bei „Feste Stärke“ zeigt derselbe Platz die Anschlagstärke. |
| **Ansprache** | Schnell, Normal, Sicher oder Ganz sicher („Ganz“), siehe [Verzögerung](#verzögerung). Per MIDI: „Ansprache“ wählt wie in 2.2 Schnell, Normal oder Sicher, „Ansprache: Ganz sicher an/aus“ schaltet Ganz sicher. **Ganz sicher** startet einen Ton (MIDI und Audio) erst nach einer sehr sicheren Erkennung (klare Tonhöhe über mehrere Messungen, kein Oktavzweifel). Solange die Erkennung unsicher ist (Bogenwechsel-Kratzen, Oktavzweifel), bleiben die Harmoniestimmen still, MIDI wechselt nie auf eine unsichere Tonhöhe, und die Grafik zeigt rot „unsicher“. Lieber still als falsch; dafür kommt ein Ton etwas später, und auf den tiefen Saiten setzt die Harmonie öfter kurz aus. Klingt der Ton unter der In-Schwelle aus, bleibt die Harmonie dagegen stehen, bis der Pegel unter Out fällt oder ein neuer Ton beginnt. |
| **Tiefster Ton / Saiten** | Töne darunter werden ignoriert. Höher gesetzt reagieren auch tiefe Lagen schneller. Die Saitenwahl 4/5/6/7 daneben stellt den tiefsten Ton passend ein (G3, C3, F2, B♭1). |
| **Kammerton A** | Bezugston für die Notenzuordnung, 430 bis 450 Hz. |
| **Intonationsanzeige** | Unter der großen Note, siehe [Intonationsanzeige](#intonationsanzeige). Ein Klick darauf wählt den Bezug oder blendet sie aus. |
| **MIDI-Kanal** | Für Standard-MIDI Kanal 1 bis 16 wählen. **MPE** verteilt Melodie und jede Harmoniestimme automatisch auf die Kanäle 2 bis 16 der Lower Zone. Am Synthesizer MPE aktivieren. VioLogic richtet ±48 Halbtöne Pitch Bend ein und sendet den Pegel als Channel Pressure, auch bei fester Anschlagstärke. **MPE + Y** sendet zusätzlich die Klanghelligkeit als CC 74. Bei **MPE alt** behalten die Harmonien ihren festen Kanal wie in den bisherigen MPE-Presets. |
| **Double: 2. Ton** | Nur mit Double-String-Erkennung: „Hauptkanal“ schickt beide Töne eines Doppelgriffs auf den MIDI-Kanal der Hauptstimme, das braucht dort einen mehrstimmigen Klang; ein einstimmiger (Mono/Legato) Klang spielt nur einen der beiden Töne. „Kanal 1–16“ schickt den zweiten Ton auf diesen Kanal, z. B. zu einer zweiten Instanz des Solo-Klangs in MainStage; er gehört zur MIDI-Hauptstimme, auch auf dem Harmonie-Kanal. Auch per MIDI. |
| **Alle Noten aus** | Beendet alle Noten, auch eingefrorene, und stellt Pitch Bend und Controller zurück. |
| **Einmessen …** | Oben im Fenster: das automatische Einmessen, siehe unten. |
| **Vollbild** | Der Knopf ganz rechts oben oder Ctrl + Cmd + F; ESC beendet es. Siehe [Vollbild](#vollbild). |

Die Einstellungen werden gespeichert, aber nicht pro MainStage-Patch. Der Modus lässt sich
mit den Tasten 1, 2 und 3 umschalten, solange das VioLogic-Fenster vorne ist. Jedes
Bedienelement erklärt sich, wenn die Maus kurz darauf stehen bleibt.

### MIDI-Monitor

Unter **Einstellungen → MIDI-Monitor** schaltest du mit **MIDI anzeigen** die Live-Liste ein.
Sie zeigt, was VioLogic an **VioLogic** oder **VioLogic VMP** übergibt: Ausgang, Kanal, Ereignis
und Wert, etwa Note an/aus, Pitch Bend und CC 11. Die Statuszeilen zeigen auch, welcher Ausgang
oder welche Stimme gerade aus ist. Für eine Verbindung mit VirtualLogic wählst du dort nur einen
Melodieausgang. Ob das Zielprogramm die Meldung empfängt, misst der Monitor nicht.

Du kannst auf einen Ausgang filtern, das automatische Scrollen abschalten oder nur die Liste
leeren. Sie enthält bis zu 160 Meldungen. Beim Ausschalten, Wechsel auf einen anderen Reiter oder
Schließen wird sie geleert. Die Liste wird weder im Preset noch in einer Datei gespeichert;
VMP-Kontext erscheint nur als Ereignis ohne seinen Inhalt. Die separate Diagnose-Aufnahme und
die MIDI-Fernsteuerung bleiben unverändert.

### Die Echtzeit-Grafik

Oben, auf drei Vierteln der Höhe, läuft die erkannte Tonhöhe als weiße Linie mit ihrem Vibrato über
dem Notenraster, immer im Vordergrund. Der Hintergrund zeigt, was hinausgeht: orange, solange MIDI
gesendet wird, grün, solange der Audio-Harmonizer spielt (beides zugleich: oben orange, unten grün),
rot, wo der Pegel über der In-Schwelle liegt, aber nichts erklingt. Im roten Band steht, wenn Platz
ist, der Grund: „kein Ton“ (keine Tonhöhe erkannt), „Sprung“ (der Sprungschutz hält einen Sprung
zurück), „Tonart“ (der Ton-Filter lässt den Ton nicht durch) oder „unsicher“ (Ansprache „Ganz
sicher“ wartet). In Pausen bleibt er neutral. Die gesendeten MIDI-Noten sind orange Balken mit ihrem
Namen, die MIDI-Harmonien heller orange, die Stimmen des Audio-Harmonizers grün; ein grauer Balken
ist die erkannte Note, wenn die MIDI-Hauptstimme aus ist. Gestrichelte Balken zeigen, wo der
Sprungschutz („Sprung“) oder die Glissando-Sperre („Gliss“) etwas zurückgehalten hat.

Im unteren Viertel, im selben Zeitraster, die Lautstärkekurve des Bogens mit den Linien der In- und
der Out-Schwelle: Steigt die Kurve über In, kann ein Ton beginnen, fällt sie unter Out, endet er.
Ein schmales Band um die Kurve zeigt, wie weit der Pegel zwischen zwei Bildern schwankt. In der Ecke
stellen „Zeit −/+“ und „Höhe −/+“ den Ausschnitt getrennt ein: die Zeit von 1,5 bis 24 Sekunden, die
Höhe von 5 bis 36 Halbtönen (der Pegel zoomt mit); „Standard“ holt beides zurück. Der Zoom wird
gespeichert. Bei externen Chords steht der Akkord links bei der Note („Harmonie Am7: …“).

Ist die Erkennung aus, bleibt die Grafik stehen („Angehalten · Erkennung aus“): Mit den Scrollbalken
(unten die Zeit, rechts die Tonhöhe), dem Mausrad oder durch Ziehen lassen sich die letzten
10 Minuten durchsehen, der Zoom bleibt aktiv. Mit der Erkennung an läuft sie wieder live; eine
gestrichelte senkrechte Linie markiert die Lücke (ebenso die Zeit, in der das Fenster minimiert war).

### Intonationsanzeige

Unter der großen Note (im Hauptfenster und in der Performance-Ansicht) zeigt eine Nadel, wie weit
der Ton vom Zielton entfernt ist, von −50 bis +50 Cent. Die große Note darüber ist dann genau
dieser Zielton mit Oktave. Gemessen wird der gleitende Mittelwert der Tonhöhe ohne das Vibrato;
das helle Band um die Nadel ist die Breite des Vibratos. Innerhalb von ±5 Cent ist die Nadel ruhig
grün („● sauber“), sonst bernsteinfarben mit „▲ zu hoch“ oder „▼ zu tief“ und der Abweichung in
großen Zahlen. Das Urteil (Farbe und Pfeil) kommt nach etwa 0,17 Sekunden, sobald der erste
Mittelwert steht; davor ist die Nadel grau. Ist das Vibrato breit und der Ton nah an der
±5-Cent-Grenze, bleibt sie grau, bis das Urteil eindeutig ist, spätestens nach knapp 0,4 Sekunden,
wenn auch der zweite Mittelwert das Vibrato herausgerechnet hat. Farbe und Pfeil widersprechen nie
der Nadel; ein Bogenwechsel mitten im Vibrato bringt die Messung nicht aus dem Takt. Einzelne Fehlmessungen (Oktav- oder Periodenfehler über wenige Millisekunden)
bewegen weder die Nadel noch die Vibrato-Breite. Der Notenname wechselt bei einem neuen Anschlag sofort, bei einem gebundenen
Wechsel nach 20 bis 50 ms; ein weites Vibrato an der Halbtongrenze lässt ihn stehen.

Ein Klick auf die Anzeige wählt den **Bezug**: „Temperiert“ (gleichstufig vom Kammerton aus) oder
„Rein (Tonart)“: Jede Stufe wird rein über dem Grundton der Tonart gemessen, die gerade gilt (die
feste Tonart, bei externen Chords die Skala des Akkords, bei Auto-Scale die erkannte Tonart). Die
große Terz liegt dann etwa 14 Cent tiefer als temperiert. Töne außerhalb der Tonart bleiben
temperiert. Im selben Menü lässt sich die Anzeige aus- und wieder einblenden (ausgeblendet steht
dort wieder die frühere Stimm-Linie). Beides wird gespeichert und ist per MIDI schaltbar.

### Diagnose-Aufnahme

VioLogic hält im Hintergrund laufend die letzten 10 Minuten bereit: das Signal der Geige, den Klang
des Audio-Harmonizers, alle Erkennungsdaten (Tonhöhe, Pegel, Noten, Gründe für Stille), das
gesendete MIDI und die Einstellungen, alles samplegenau auf einer gemeinsamen Zeitachse. Fällt beim
Spielen ein Fehler auf, **„Diagnose speichern …“** unten im Hauptfenster drücken und einen Ordner
wählen. Darin entsteht „VioLogic Diagnose <Datum Uhrzeit>“ mit `input.wav` (Geige),
`harmony.wav` (Audio-Harmonizer), `tracking.csv` (Erkennung, ein Wert alle ~1,3 ms),
`midi.csv`/`midi.mid`, `settings.txt`, `settings-changes.csv` und `info.json`. Alle Dateien nutzen
dieselbe Zeitachse (Spalte `wav_sample` bzw. `time_s` = Position in den WAV-Dateien). Seit 2.4
steht in `tracking.csv` auch, was die Leersaiten-Dämpfung sieht: ob eine leere Saite noch als
Störquelle ausklingt (`open_string_decay_active`), ihre Frequenz (`detected_fopen_hz`), eine
gefundene Summenfrequenz (`detected_fsum_hz`), der daraus berechnete Zielton
(`calculated_ftarget_hz`) und ob er die Gegenprobe bestanden hat (`ftarget_confirmed`). Seit 2.6 kannst du über `AudioHarmTargetRatio` und
`AudioHarmJumpHoldActive` die erste Tonverschiebung und den Sprungschutz mit MIDI vergleichen. Die Aufnahme
läuft beim Speichern ohne Unterbrechung weiter. Diesen Ordner zur Fehleranalyse weitergeben.

Unter **Einstellungen → Diagnose** lässt sich die Aufnahme ein- und ausschalten. Ab Werk ist sie an
und belegt etwa 188 MB Arbeitsspeicher bei 48 kHz (176 MB bei 44,1 kHz, 333 MB bei 96 kHz), aber
kaum Rechenzeit; aus belegt sie nichts. Ein Wechsel der Puffergröße setzt die Aufnahme fort, ein
Wechsel der Abtastrate beginnt sie neu.

### Vollbild

Der Knopf ganz rechts oben oder Ctrl + Cmd + F schalten den Vollbildmodus ein, ESC beendet ihn.
Das Fenster füllt dann den Bildschirm zwischen Menüleiste und Dock, alles wird größer, die Grafik bekommt den zusätzlichen Platz. Läuft die
Kamera oder ist ihr Fenster offen, sitzt die Kamera-Steuerung rechts im Fenster statt in einem
eigenen; „Kamera …“ zeigt und verbirgt sie dort, ohne die Kamera auszuschalten. Ist der
Bildschirm dafür zu schmal, stehen die Regler in zwei Hälften mit einem Umschalter darüber.
Nach dem Vollbild kommt das Kamera-Fenster nur wieder, wenn es vorher offen war. Die App startet
immer im Fenster. Das Vollbild ist kein eigener Space von macOS (dessen Vollbildmodus nimmt VioLogic
nicht): MainStage erreicht man wie gewohnt mit Cmd + Tab.

### Steuerung per MIDI

Unter Einstellungen, Seite „MIDI-Steuerung“: einen MIDI-Eingang wählen (zum Beispiel ein
Fußpedal) und jedem Regler einen Controller oder eine Note zuweisen. „Lernen“ übernimmt die
nächste eintreffende Nachricht. Ein Controller schaltet Schalter ab Wert 64 ein, verteilt sich
bei Auswahlen auf die Möglichkeiten und stellt Regler stufenlos; eine Note schaltet um oder
springt zur nächsten Möglichkeit. Die Zuweisungen werden gespeichert.

Presets: Ein Program Change lädt das Preset mit dieser Nummer (Program 0 lädt Preset 001); auf
welchem Kanal, steht auf derselben Seite. „Nächstes Preset“ und „Vorheriges Preset“ stehen in
der Liste und lassen sich wie jeder Regler einem Fußschalter zuweisen, ebenso „Freeze Solo“
und „Freeze Harmonie“. Neu in 2.1: „Nächstes“ und „Vorheriges Geigen-Preset“, „Kamera:
Nullpunkt setzen“, „Kamera: Totzone mittig setzen“, „Akkord zurücksetzen“, „Externe Chords“
(die Harmonie-Quelle), „Harmonie-Modus (Externe Chords)“, „Nur Pentatonik-Töne“ und „Akkord
halten (Auto-Latch)“.

Neu in 2.2: „Grundton in Harmonien“, „Glissando-Sperre“, „Double-String-Erkennung (Beta)“,
„MIDI-Hauptstimme“, „MIDI-Harmonien“, „Harmonizer-Eingang (Trim)“, „Kamera: Kopfnicken an/aus“, „Kamera: Kopfschütteln an/aus“ und
„Performance-Ansicht an/aus“.

Seit 2.3 gibt es „Harmonie halten (Taster)“, „Freeze Harmonie: Step-Modus an/aus“,
„Ansprache: Ganz sicher an/aus“, „MIDI an/aus“, „Leersaiten-Dämpfung“, „Tonhöhen-Glättung
(Audio)“ und „Double-String: Kanal 2. Ton“. „Ansprache“ aus 2.2 teilt den Controller
weiter in Schnell, Normal und Sicher.

**Pedal für Hold und Step ab 2.6**
Unter „Einstellungen → MIDI-Steuerung“ den Eingang **ChordsMidi** wählen und „Freeze Harmonie“
einem Controller auf **Kanal 1, CC 25** zuweisen. 127 löst einmal aus. Erst 0 gibt den Taster für
den nächsten Druck frei. Die Dauer und Zwischenwerte spielen keine Rolle. Andere CCs schalten
„Freeze Harmonie“ im Hold-Modus wie bisher direkt an und aus. Für einen Taster auf einem anderen
CC die Zeile „Harmonie halten (Taster)“ wählen. Ab 64 zählt der Druck, unter 64 das Loslassen.
Im Step-Modus gilt dieses Verhalten auf beiden Zeilen. Eine zugewiesene Note arbeitet als Taster.
Ein bereits erkannter Akkord wird sofort übernommen. Nur bei Stille läuft die Mute-Toleranz.
Lässt du den Taster vorher los, bleibt das Zeitfenster offen. Ein erneuter Druck startet es neu.

Neu in 2.4: „Harmonie-Quelle (Fest / Extern / Auto-Scale)“, „Lock Scale (Auto-Scale)“,
„Intonationsanzeige“, „Intonation: Bezug (Temperiert / Rein)“, „Piezo Harshness Tame (Audio)“,
„Low-String Presence (Audio)“ und die drei Einstellungen der Leersaiten-Dämpfung (Stärke,
Abklingfenster, Re-Trigger). „Externe Chords“ aus 2.3 schaltet weiter zwischen fester Tonart und
externen Chords.

**Rückmeldung:** Unter „Rückmeldung an“ auf derselben Seite einen Ausgang wählen, den eigenen Port
„VioLogic Status“ oder einen vorhandenen. Dann sendet VioLogic die Stellung jedes zugewiesenen
Schalters und Reglers auf demselben Controller oder derselben Note zurück (Schalter 0/127, Regler
0 bis 127), sobald sie sich ändert, egal ob per Klick, Kamera, MIDI oder Preset. Beim Laden eines
Presets und mit „Status jetzt senden“ geht alles auf einmal hinaus; „Program Change senden“
meldet auch den Preset-Wechsel. So bleiben MainStage und die LEDs eines Controllers auf dem
gleichen Stand. Eigene Nachrichten, die sofort zurückkommen (Ein- und Ausgang am selben Gerät),
lösen nichts aus. In MainStage die Instrument-Spuren nicht auf „Alle“ Eingänge stellen, sonst
hören sie diese Controller mit.

Während des Einmessens sind Program Change, Preset- und Profilwechsel und die Regler, die das
Einmessen stellt (Verstärkung, Schwellen, Tracking-Filter, tiefster Ton, Harmonie-Pegel),
gesperrt. Freeze, „Erkennung an/aus“ und alles andere funktionieren weiter.

### Audio-Harmonizer

Knopf „Audio-Harmonizer …“ oben rechts öffnet ein eigenes Fenster; der Punkt im Knopf zeigt, ob
er an ist (grün) oder aus (rot). Eingeschaltet spielt VioLogic die Harmoniestimmen zusätzlich
mit dem eigenen Klang der Geige: Das Eingangssignal wird in der Tonhöhe verschoben und über den
Audio-Ausgang ausgegeben, die Geige selbst unverändert in der Mitte. Es gelten Tonart, Voicing
und Harmonie-Modus der Harmonie (auch mit externen Chords); die Harmonie muss eingeschaltet sein.

Oben im Fenster wählt man, wohin die Stimmen gehen: das **Ausgabegerät** (Audio-Interface,
Aggregate Device, BlackHole 2ch …, oder „Automatisch“ für den Standard-Ausgang von macOS) und das
**Kanalpaar** (Out 1/2, 3/4 …). **Stimmen und Effekte (Wet)** lässt die Geige selbst aus dem
Ausgang weg; das gilt für alle Presets, weil es zur Verkabelung gehört. Ist ein gewähltes Gerät
nicht angeschlossen, bleibt der Eingang trotzdem offen, die Stimmen sind stumm, und die
Statuszeile sagt es; kommt das Gerät zurück, wird es wieder benutzt. Sind Eingang und Ausgang
verschiedene Geräte, laufen deren Taktgeber auseinander: Dann empfiehlt das Fenster ein
Aggregate Device mit Drift-Korrektur (Audio-MIDI-Setup).

**MainStage über BlackHole** – In MainStage BlackHole als Eingang und das Interface als
Ausgang einstellen. In VioLogic BlackHole als Ausgang wählen. VioLogic übernimmt die aktuelle
Abtastrate von BlackHole und verwendet nach Möglichkeit 64 oder 128 Samples. Stimmen die
unterstützten Raten nicht überein, bleibt die Ausgabe stumm. Dann in „Audio-MIDI-Setup“ eine
gemeinsame Rate wählen, zum Beispiel 44,1 oder 48 kHz. Der Direktmonitor ist bei BlackHole
gesperrt und „Nur Wet (BlackHole)“ automatisch aktiv. Wer die Geige in MainStage schon
trocken hört, kann zusätzlich „Grundton in Harmonien“ ausschalten.

Auf der Seite **Klang** stehen der **Harmonie-Pegel** und **Harmonizer-Eingang (Trim)** mit roter
Clip-Lampe: Der Trim wirkt nur auf den Harmonizer, nicht auf die Erkennung; leuchtet die Lampe bei
kräftigen Strichen, den Trim senken. Ein weicher Limiter schützt die Harmoniespur zusätzlich.

Drei Kurven reichen von der tiefsten Saite des Geigen-Presets bis E6, mit einem Anfasser je leerer
Saite. Formantkorrektur und High-Cut gelten für jede Stimme bei ihrer eigenen Zieltonhöhe, der
Grundton bleibt unbearbeitet; der **Pegel je Saite** gilt beim gespielten Ton und gehört zum
Geigen-Preset (das Einmessen stellt ihn ein). Ein Klick setzt einen Stützpunkt, Ziehen verschiebt
ihn, ein Doppelklick löscht ihn; „Standard“ stellt die Kurve zurück. Eine rote Linie zeigt, wo der
gespielte Ton gerade auf der Kurve liegt.

| Regler | Wirkung |
| --- | --- |
| **Formantkorrektur (Kurve)** | Wie viel der Korpusresonanz die Stimmen behalten. 100 %: Die Resonanz bleibt, wo sie ist, die Stimme klingt nach demselben Instrument; 0 %: Sie wandert mit der Tonhöhe (tiefe Oktaven klingen wie ein Cello, hohe schrill). Standard: auf G- und D-Saite 5 bis 20 %, ab A4 steigend, auf der E-Saite 75 bis 95 %. |
| **High-Cut (Kurve)** | Tiefpass mit 12 dB pro Oktave auf jeder Stimme, bei ihrer eigenen Zieltonhöhe; die Geige behält ihre Brillanz. Standard: 8 bis 6 kHz auf G- und D-Saite, ab E5 3,5 bis 2,5 kHz. |
| **Drop-Voicing** | Bei Akkorden ab drei Tönen, ab A4 gespielt, klingt die oberste Stimme eine Oktave tiefer: ein warmes Fundament im Bratschen- oder Celloregister statt einer schrillen Ballung über der Melodie. Nur im Audio-Harmonizer, die MIDI-Harmonie bleibt unverändert. Bei Smart Voicing gilt stattdessen die eigene Drop-2-Einstellung für beide Ausgaben. |
| **Ensemble-Entkopplung** | Bei 100 % kommt jede Stimme etwas später (Stimme 1 um 8 bis 12 ms, Stimme 2 um 16 bis 22 ms usw.) und ist langsam um ±4 bis 6 Cent verstimmt (0,2 bis 0,5 Hz). Das bricht den Kammfilter-Klang zwischen Geige und Stimmen auf. Bei 0 % kommen die Stimmen so früh wie möglich. |
| **Vibrato-Kopplung** | Wie stark die Stimmen dem eigenen Vibrato folgen. |
| **Tonhöhen-Glättung** | 0 bis 100 %: beruhigt die Tonhöhenkorrektur der Harmoniestimmen (bis 150 ms). Das Vibrato der Geige bleibt hörbar, die Intonation wird weiter korrigiert; neue Töne, ein neuer Strich oder ein Sprung werden sofort übernommen. Die zusätzliche Glättung des Frequenzverhältnisses beträgt 5 bis 25 ms. Im Sound-Preset, auch per MIDI. |
| **Stereo-Panorama** | Verteilt die Stimmen links und rechts, Standard ±35 %; die Geige bleibt in der Mitte. |
| **Harmonie-Pegel** | Lautstärke der Stimmen. |
| **Piezo Harshness Tame** | 0 bis 100 %, Standard 65 % (2.4): ein mitlaufender Glockenfilter 2,8–4,2 kHz bis −9 dB und ab 6,5 kHz eine sanfte Höhenabsenkung bis −6 dB, umso stärker, je heller Saite und Strich klingen (hohe Saiten, scharfer Strich). Auf Geige und Harmoniestimmen; die Erkennung hört weiter das unveränderte Signal. 0 % schaltet ihn ab. Im Sound-Preset, auch per MIDI. |
| **Low-String Presence** | 0 bis +6 dB, Standard +2 dB (2.4): Anhebung 1,8–2,8 kHz auf den tiefen Saiten (G, C, F, B♭), gegen einen dumpfen Klang. Im Sound-Preset, auch per MIDI. Beide Regler auf 0 klingt wie 2.3. |
| **Saite / Lage (geschätzt)** | Anzeige unter den beiden Reglern: nach welcher Saite und Lage sich der EQ gerade richtet, etwa „D-Saite / 3. Lage“. „Klangvergleich“: mit den Klang-Fingerabdrücken aus dem Einmessen, sonst „nach Tonhöhe“ (aus Tonhöhe und den letzten Tönen). |
| **Auf alle Presets anwenden …** | Übernimmt beide Kurven und den Harmonie-Pegel in jedes gespeicherte Preset, nach einer Rückfrage. Alles andere in den Presets bleibt. |

Ohne Ensemble-Entkopplung kommen die Stimmen etwa eine halbe Schwingung des gespielten Tons
später als die Geige: unter 2 ms in hohen Lagen, 7 bis 12 ms auf der tiefsten Saite. Der
Harmonizer folgt einem Ton; mit „Double (Beta)“ verschiebt er stattdessen das ganze Signal um
Oktaven, so klingen beide Saiten mit. „Harmonie halten“ friert den Akkord als stehenden Klang
ein und blendet dabei weich über. Der **Harmonie-Offset** senkt die Begleitstimmen auch bei
kräftigem Spiel und im eingefrorenen Akkord. Bei −50 % halbiert sich ihre Amplitude. Der
gespielte Ton behält seinen Pegel.

#### Krächz-Filter

Unter **Audio-Harmonizer → Krächz-Filter** dämpfst du Kratzen und Griffgeräusche vor der
Stimmenbildung. Die trockene Geige und die MIDI-Erkennung bleiben unverändert. Spiele kurze
Striche und leise Töne im Wechsel. Erhöhe die **Schwelle**, bis die Anzeige bei Kratzern
ausschlägt. Wenn der Filter auch leise Töne erwischt, nimm die Schwelle etwas zurück.
**Stärke** bestimmt die Dämpfung. Bei tiefen Griffgeräuschen hilft zusätzlich die
**Rumpelsperre**. Sie richtet sich nach der tiefsten Saite.

#### Hall und Crazy-Grains

Öffne **Audio-Harmonizer → Hall / Crazy-Grains** oder den gleichnamigen Knopf in der Spalte
**Tonhöhe**. Oben wählst du die Ziele für beide Effekte. Du kannst mehrere kombinieren.
Speichere die Auswahl und die Regler im Sound-Preset.

- **Audio · Solo** bearbeitet deine Geige. Bei ausgeschaltetem Audio-Harmonizer hörst du am
  Ausgang nur die Effekte. So kannst du die Geige über MainStage direkt abhören.
- **Audio · Harmonien** bearbeitet die Stimmen des eingeschalteten Audio-Harmonizers.
  Diese Auswahl ist voreingestellt. Beide Effekte starten aus.
- **MIDI · Solo** und **MIDI · Harmonien** erzeugen mit Crazy-Grains kurze Zusatznoten.
  Beim Hall sendet der linke **Mix** den Hallanteil über CC 91. Der empfangende Synthesizer
  muss diesen Controller unterstützen. Verwende getrennte Kanäle, wenn nur eine der beiden
  Stimmen Hall bekommen soll. Im reinen MIDI-Betrieb sind die Audio-Regler grau. Halte den
  Mauszeiger darüber, um den Grund zu sehen.

Probiere unten **Holzsaal** mit kurzen Strichen. **Glasregen** verteilt helle Partikel im
Panorama. **Polarlicht** baut aus einem langen Ton eine bewegte Klangwolke auf.
**Zeitspiegel** lässt die Stimmen rückwärts anschwellen. Lass nach dem Strich etwas Platz,
damit du die Antwort hörst. Die Vorlagen ändern ausschließlich Hall und Crazy-Grains.

- **Diffuser Hall** bildet den Raum für Tonwechsel und Ausklang. **Dauer** regelt die
  Nachhallzeit von 0,5 bis 8 Sekunden. Ältere Presets laden ohne die früheren
  Nachklangschleifen und ohne verlängerte MIDI-Noten.
- **Mix** links mischt den Hall zu den Stimmen. **Pre-Delay** lässt dem Strich 0 bis 100 ms
  Vorsprung. **High-Cut** nimmt Höhen aus der Hallfahne, **Low-Cut** hält tiefe Frequenzen aus
  dem Raum. Mehr **Diffusion** verteilt die Reflexionen dichter. **Ducking** senkt den Hall
  während des Spiels ab.
- **Crazy-Grains** hat fünf Modi. **Microloop** wiederholt einen Ausschnitt rhythmisch.
  **Grains** erzeugt einzelne weich gefensterte Partikel. **Granular** streut sie als dichte
  Wolke. **Multidelay** kombiniert vier leicht verstimmte Wiederholungen. **Spiegel** spielt
  Ausschnitte rückwärts und legt eine wechselnde Oktave darüber.
- **Time** wählt die Länge der Ausschnitte oder die Verzögerung in Millisekunden. **Repeat**
  bestimmt Wiederholungen oder Rückkopplung, **Mix** rechts den Anteil des Effekts.
- **Space** schickt die Partikel in denselben Raum, auch wenn der Hall links aus ist.
  30 % entspricht dem bisherigen Maximum. Alte Presets werden beim Laden umgerechnet.
  Probiere **Granular** mit 50 % und drehe langsam weiter auf. Die einzelnen Anschläge
  verschmelzen zu einer schwebenden, weicheren Stereo-Fläche.
- **Ducking** rechts nimmt die Partikel beim Streichen zurück. In den Pausen schwellen sie
  wieder an, auch wenn du einen Akkord mit „Harmonie halten“ stehen lässt.
- **Bling-Bling** erhöht die Dichte, verändert die Abstände und verteilt Sprünge um Quinten
  und Oktaven im Panorama. Bei **Granular** und **Spiegel** wirkt die Bogendynamik mit.
  **Nur Oktavsprünge** erhält alle Tonklassen, auch bei Auto-Scale. Für das Pedal lassen sich
  unter anderem Crazy-Grains, Mix, Space und Bling-Bling per MIDI zuweisen.

### Performance-Ansicht

Der Knopf mit der Anzeige-Nadel oben rechts (oder die Taste P, oder per MIDI) zeigt eine Bühnen-Ansicht über dem
Fenster: groß der gespielte Ton (bei Double-String beide), der Akkord, den alle klingenden Töne
bilden, und der externe Akkord; große Schalter für Erkennung, MIDI-Hauptstimme, MIDI-Harmonien, Audio-Harmonizer,
Grundton in Harmonien, Glissando-Sperre, Harmonie halten, Double-String, Kopfgesten und Alle Noten
aus. Darunter die CPU-Last von VioLogic (Tonhöhenerkennung, Audio-Harmonizer, Kamera und
Oberfläche), die aller anderen Programme zusammen, die Spitze des Audio-Puffers mit
Aussetzer-Zähler und die Latenz: Treiber-Ein- und -Ausgang, wie das Gerät sie meldet, und die
Erkennungs- und Harmonizer-Latenz von VioLogic (mit der Verzögerung des Ensemble-Effekts) und der
Einsatz neuer Töne im Audio-Harmonizer. 100 % CPU ist ein Prozessorkern, wie in der
Aktivitätsanzeige. ESC oder „Zur Hauptansicht“ schließt sie.

### Kamera-Steuerung

Knopf „Kamera …“ oben rechts öffnet ein eigenes Fenster (im Vollbild sitzt es rechts im
Hauptfenster). Die Kamera sucht im Bild die Schultern, Arme und den Kopf; das Bild wird nur auf
dem Mac ausgewertet und nicht gespeichert. macOS fragt beim ersten Einschalten nach dem Zugriff
auf die Kamera. Die Einstellungen stehen auf vier Seiten: Schnecken-Pad, Farb-Marker, Gesten und
Bogenhand.

- **Schnecken-Pad (zwei Achsen):** Die Geigenschnecke steuert zwei frei wählbare Controller wie
  ein XY-Pad: seitlich (X) und auf und ab (Y), jeweils ein beliebiger Controller (CC 0 bis 127)
  oder der Harmonie-Mix. Die Hand am Geigenhals steht dabei für die Schnecke. Beim Einschalten
  und mit „Nullpunkt setzen“ (Taste N) wird die Ruheposition zum Nullpunkt; „Totzone mittig
  setzen“ (Taste M) legt ihn genau in die Mitte des Kamerabilds. Beide gehen auch per MIDI. Um
  den Nullpunkt liegt ein silbernes Totzonen-Oval, die Kamera-Totzone (3 bis 25 % des Bildes,
  gehört zum Geigen-Preset): Darin bleiben die Werte stehen. Verlässt die Schnecke
  das Oval, wandern die Werte, je weiter draußen, desto schneller; zurück im Oval bleiben sie, wo
  sie gerade sind. Die Regelkurve je Achse bestimmt das Ansprechen: Linear, Fein (exponentiell,
  feine Fahrten nahe der Totzone) oder Schnell (logarithmisch, kräftige Sweeps). „Tempo“ legt
  fest, wie schnell ein voll ausgelenkter Wert durch seinen Bereich läuft. Solange die Werte
  wandern, zeigt ein Fadenkreuz mit rotem Punkt die beiden Prozentwerte, auch über der Grafik
  im Hauptfenster, und blendet danach wieder aus.
- **Farb-Marker:** Ein kleiner Sticker in kräftiger Farbe (Neongrün, Cyan, Pink) an der Schnecke
  macht die Erkennung bei wechselndem Bühnenlicht stabiler. Mit der Pipette ins Kamerabild auf
  den Sticker klicken; seine Farbe wird gemerkt, und der Marker liefert dann die Position der
  Schnecke. Ist er länger als 0,4 s nicht zu sehen, gilt wieder die Hand am Geigenhals.
- **Schnecken-Geste (Chord Freeze):** Die Schnecke schnell nach oben: Chord Freeze an
  („Harmonie halten“); schnell nach unten: aus. Ein deutliches Schild über der Grafik zeigt den
  Freeze. Solche Rucke werden aus dem XY-Pad herausgerechnet, langsame Bewegungen steuern weiter.
- **Bogenhand:** Die Kamera verfolgt die Bogenhand und erkennt den Richtungswechsel. Den
  Zeitpunkt bestimmt weiter der Ton: Die Kamera sieht einen Bogenwechsel etwa 0,1 s zu spät, um
  ihn selbst auszulösen; sie kündigt ihn an, und dann genügt ein leiser Einbruch im Ton (3 bis
  8 dB, „Neuanschlag ab“) statt der üblichen 9 dB, damit derselbe Ton neu angeschlagen wird. Ein
  Bogenwechsel ganz ohne Einbruch im Ton bleibt eine Note, und sehr kurze Striche (unter etwa
  0,3 s) werden selten rechtzeitig angekündigt. Gutes Licht und 30 Bilder pro Sekunde helfen.
- **Kopf-Gesten:** Nicken und Kopfschütteln können Harmonie, Halten, Presets oder die Erkennung
  schalten. Jede Geste hat ihren eigenen An/Aus-Schalter (auch per MIDI und in der
  Performance-Ansicht); aus heißt, die Geste wird nicht ausgewertet, ihre Zuordnung bleibt. Empfindlichkeit und Sperrzeit einstellen, bis es beim Spielen nicht versehentlich
  auslöst. Eine Kopfbewegung, die zur Musik gehört, sieht für die Kamera wie ein Nicken aus:
  Was auf der Bühne nicht versehentlich passieren darf (etwa „Erkennung an/aus“), besser auf
  einen Fußschalter legen.
- **Was das Sound-Preset mitbringt:** die Zuordnungen, die zum Song gehören: Ziel, Regelkurve und
  Tempo der beiden Pad-Achsen, die Aktionen von Nicken und Kopfschütteln mit ihren
  An/Aus-Schaltern und die Schnecken-Geste an/aus. Ändert sich eine davon, steht das Preset auf
  „(geändert)“; „Speichern“ schreibt die aktuellen hinein. Die Einrichtung gilt für alle Presets,
  weil sie zu Kamera, Raum und Spieler gehört: welche Kamera, Geigenhand, Nullpunkt, Farb-Marker,
  Empfindlichkeit, Schwelle und Sperrzeiten der Gesten und die Bogenhand; die Totzone gehört zum
  Geigen-Preset. Ein Preset aus 2.1 hat keine Kamera-Zuordnungen: Beim Laden bleiben die
  aktuellen, und beim nächsten „Speichern“ kommen sie dazu.


### Externe Chords

Mit „Harmonie-Quelle: Externe Chords“ (Spalte „Tonart“) folgt die Harmonie den Akkorden, die ein
Keyboard über MIDI schickt, statt der eingestellten Tonart. Der Keyboarder braucht dafür kein
VioLogic.

**Verbinden.** Auf beiden Macs im Programm „Audio-MIDI-Setup“ das MIDI-Studio öffnen
(Fenster → MIDI-Studio einblenden), dort „Netzwerk“ doppelklicken, eine Session anlegen und
aktivieren und den anderen Mac verbinden. Auf der Bühne ein Netzwerkkabel nehmen, WLAN oder
Bluetooth nur zum Ausprobieren. Auf dem Mac des Keyboarders schickt MainStage die Keyboard-Spur
an diese Session. In VioLogic öffnet „…“ neben der Harmonie-Quelle das Fenster mit:

- **MIDI-Eingang:** die Session (oder ein anderes MIDI-Gerät). Alle Kanäle werden ausgewertet.
  Den eigenen Ausgang „VioLogic“ bietet die Liste nicht an.
- **Akkordbereich:** Nur Tasten unterhalb der Trenn-Note zählen, ab Werk C4 (das mittlere C;
  MainStage und Logic nennen dieselbe Taste C3), damit Melodien der rechten Hand die Harmonie
  nicht verändern. „Lernen“ übernimmt die nächste gedrückte Taste als Trenn-Note. Oder
  „Ganzes Keyboard“.
- **Akkord halten (Auto-Latch):** Nach dem Loslassen von Tasten und Pedal bleibt der letzte
  Akkord, bis ein neuer kommt.
- **Einrasten nach (Hybrid B):** wie lange ein Nicht-Akkordton klingen muss, bis die Stimmen
  einrasten (Standard 330 ms).
- Darunter, was gerade ankommt: die gehaltenen Tasten, der erkannte Akkord und seine Skala.
  „Akkord zurücksetzen“ vergisst alles, etwa nach einer abgerissenen Verbindung.

Ein Akkord besteht aus den gedrückten Tasten und den Noten, die das Sustain-Pedal (CC 64) hält.
Jeder Akkord bekommt sofort seine Skala, gewählt im Zusammenhang der letzten Akkorde: Am nach
C–F–G ist Moll in C-Dur, D7 als Zwischendominante bekommt seine eigene Skala. Bis der erste Akkord
kommt, gilt die eingestellte Tonart. Der Akkord steht neben „Harmonie-Quelle“ und in der Grafik;
fehlt der MIDI-Eingang, steht dort „kein MIDI“ oder „getrennt“, und die Statuszeile sagt es.

Statt „Diatonisch | Chromatisch“ hat der Harmonie-Modus dann vier Möglichkeiten:

| Modus | Die Stimmen … |
| --- | --- |
| **Pentatonik** | … liegen nur auf der zum Akkord passenden Pentatonik: offen, ohne Reibungstöne. |
| **Diatonisch** | … bleiben in der Skala des aktuellen Akkords. |
| **Hybrid A – beim Tonanfang** | … nehmen Akkordtöne, wenn der gespielte Ton ein Akkordton ist, sonst laufen sie in der Skala mit. Entschieden wird beim Tonanfang, ohne Verzögerung und ohne Umspringen im Ton. |
| **Hybrid B – Halteton rastet ein** | … wie bei A; ein länger gehaltener Nicht-Akkordton lässt sie nach etwa einer Drittelsekunde auf Akkordtöne springen. Schnelle Durchgangstöne bleiben in der Skala. |

Die Voicings und die Intervall-Matrix gelten weiter; ihre Stimmen rasten auf den nächsten
passenden Ton ein, Oktav-Voicings bleiben, wie sie sind. „Nur Töne der Tonart“, „Nur
Pentatonik-Töne“ und „Ton halten“ folgen der Skala des aktuellen Akkords. Harmonie-Quelle und
-Modus gehören zum Preset; MIDI-Eingang, Trenn-Note und „Akkord halten“ sind die Einrichtung des
Keyboards und gelten für alle Presets.

### Auto-Scale

Mit „Harmonie-Quelle: Auto-Scale“ sucht VioLogic laufend die Tonart, in der gespielt wird: aus den
letzten 8 bis 16 Tönen (**Analysefenster**), lange und betonte Töne zählen mehr, der Schlusston einer
Phrase und lange Töne zeigen den Grundton. Erkannt werden Dur, Moll, Dorisch, Mixolydisch,
harmonisch und melodisch Moll. Die Harmonie (MIDI-Harmonie und Audio-Harmonizer), „Nur Töne der
Tonart“ und die Pentatonik folgen der erkannten Tonart; Voicing und Harmonie-Modus bleiben, wie sie
eingestellt sind.

Auto-Scale beginnt in der eingestellten Tonart und wechselt erst, wenn es sicher ist: mindestens 6
gehörte Töne, eine Sicherheit über der **Confidence-Schwelle**, zwei Bestätigungen und zwei Töne,
die in der bisherigen Tonart fehlen. Ein einzelnes Fis in C-Dur oder chromatische Durchgangstöne
wechseln also nichts, eine echte Modulation nach einigen Tönen schon. Gewechselt wird nur beim
Tonbeginn oder in einer Pause, nie mitten in einem Ton.

Neben „Harmonie-Quelle“ steht die erkannte Tonart mit ihrer Sicherheit, etwa „D-Dur · 82 %“. Ein
Klick darauf hält sie fest (**Lock Scale**, dann „D-Dur · Lock“), ein zweiter Klick gibt sie frei.
„…“ neben der Harmonie-Quelle öffnet die Einstellungen: Confidence-Schwelle (30–95 %, Standard
60 %), Analysefenster (8–16 Töne, Standard 12) und Lock Scale. Schwelle und Fenster werden im
Sound-Preset gespeichert, Lock Scale nicht: Beim Wechsel des Presets bleibt die festgehaltene
Tonart nur, wenn auch das neue Preset Auto-Scale mit derselben Start-Tonart nutzt; wer die
Harmonie-Quelle von Auto-Scale wegstellt, gibt sie frei. Per MIDI: „Harmonie-Quelle (Fest / Extern /
Auto-Scale)“ und „Lock Scale (Auto-Scale)“. Mit der Double-String-Erkennung ist Auto-Scale aus,
wie die externen Chords.

### Automatisches Einmessen

„Einmessen …“ oben im Fenster (oder „Automatisch einmessen …“ im Menü des Geigen-Presets)
führt in etwa 11 Minuten durch 8 Spielschritte. Am besten am Spielort, mit laufender Anlage.

| Schritt | Spielen | Gemessen wird |
| --- | --- | --- |
| Ruhe | 3 Sekunden nichts, Saiten abdämpfen | das Grundrauschen |
| 1 | Leersaiten lang, danach frei ausklingen lassen | Pegel pro Saite, Einschwingen, Oktavschutz, Formant-Referenz; genaue Tonhöhe und Ausklingzeit der leeren Saite (2.4) |
| 2 | Leersaiten kurz, deutlich getrennt | In-/Out-Schwelle, sauberes Ausklingen |
| 3 | Leersaiten staccato | Anschläge, Knackser beim Bogenwechsel |
| 4 | Lauf auf jeder Saite, legato | Übergänge ohne Fehlauslöser |
| 5 | Lauf auf jeder Saite, detaché | das Spielgefühl im Alltag, Saiten-Balance |
| 6 | Lauf auf jeder Saite, staccato | schnelle Notenfolgen, Oktavsprünge, Neuanschlag |
| 7 | E-Saite, 3. Lage | die Kurven des Harmonizers im oberen Register |
| 8 | 3. Lage auf jeder Saite außer E, ein Lauf hinauf und hinunter | Klang-Fingerabdruck der 3. Lage für den Piezo-EQ (2.4) |

Zu Beginn jedes Schritts spielt VioLogic ein kurzes Hörbeispiel über den Hauptausgang vor, passend
zur Saitenzahl, zu den Tönen und zur Spielweise; die Aufnahme beginnt erst danach. „Beispiel
anhören“ wiederholt es, „Hörbeispiele vorspielen“ auf der Startseite schaltet sie ab. Bei den
Leersaiten-Schritten nur die leere Saite spielen.

Jede Saite wird einzeln aufgenommen; sobald genug erkannt ist, geht es von selbst zur nächsten.
Eine Saite lässt sich wiederholen oder überspringen. Danach zeigt das Ergebnis jeden Wert vorher
und nachher; „Vorher | Nachher“ schaltet hörbar hin und her. **Speichern** übernimmt die Werte,
**Zurücksetzen** holt die alten zurück (auch nach dem Speichern), **Abbrechen** (oder ESC)
verwirft vor dem Speichern alles. Erst „Speichern“ schreibt etwas; ein Absturz oder Cmd-Q
mittendrin lässt den gespeicherten Stand, wie er war.

- **Erkennung** (Verstärkung, In- und Out-Schwelle, Tracking-Filter, tiefster Ton) und die
  **Kamera-Totzone** gehen ins aktive Geigen-Preset.
- Der **Pegel je Saite** (die Harmonien aller Saiten gleich laut) geht ins Geigen-Preset.
- Die **Saitendaten** (2.4: Tonhöhe und Ausklingzeit jeder leeren Saite, Klang-Fingerabdruck der 1.
  und 3. Lage) gehen ins Geigen-Preset. Leersaiten-Dämpfung und Piezo-EQ richten sich danach; ein
  Geigen-Preset aus 2.3 gilt als nicht eingemessen, bis man neu einmisst. Gespeichert wird je
  Saite (B♭1 bis E5): Wird beim Einmessen einer Fünfsaiter die C-Saite übersprungen und die Geige
  danach als Viersaiter gespielt, hat jede Saite trotzdem ihre eigenen Werte.
- **Audio-Harmonizer** (Formant- und High-Cut-Kurve, Harmonie-Pegel) geht ins aktuelle Preset;
  mit „Auf alle Presets anwenden“ in jedes, der Pegel dabei angepasst an die Zahl der Stimmen
  des Presets.
- **Normalmodus** stellt nur die vorhandenen Regler ein. **Profimodus** nimmt zusätzlich das
  Roh-Audio und die Messwerte auf, dazu in Schritt 9 einige Doppelgriffe (für die spätere
  Doppelgriff-Erkennung), und legt einen Diagnose-Ordner „VioLogic Einmessen …“ auf den
  Schreibtisch (macOS fragt einmal nach dem Zugriff), um ihn an Claude zu schicken. Der
  Bericht sagt auch, ob neue Werte genügen oder ein neuer Regler oder eine Programmänderung
  nötig wäre. Nach „Abbrechen“ wandert der Ordner in den Papierkorb,
  außer „Diagnose-Ordner behalten“ ist an.

Solange das Fenster offen ist, sind Presets und Profile gesperrt; die Statuszeile sagt
„Einmessen läuft – Presets sind gesperrt.“

### Was die App aus dem Spiel macht

- **Fingerwechsel unter einem Bogen** wird eine neue Note. Die neue Note beginnt, bevor die alte
  endet, sodass einstimmige Synthesizer im Legato-Modus binden.
- **Rutschen auf der Saite** wird Pitch Bend auf derselben Note.
- **Neuer Bogenstrich auf demselben Ton** wird eine neue Note, wenn der Pegel dabei deutlich
  einbricht (etwa 9 dB). Ein weicher Bogenwechsel bleibt eine Note, außer die Kamera hat ihn
  angekündigt (Bogenhand, siehe oben).
- **Einschwingen**: Ein gestrichener Ton beginnt oft zu tief. Solange der Bogenansatz noch
  anschwillt, wird die Note nachgezogen statt neu angeschlagen.
- **Ausklingen**: Obertöne oder leere Saiten, die nach dem Ton weiterklingen, lösen keine
  neue Note aus. Klingt der Ton unter der In-Schwelle aus, behält er seine Tonhöhe, auch wenn die
  Erkennung auf einen Oberton (Quinte, Oktave) oder die Oktave darunter springt, solange er selbst
  noch zu hören ist; erst die Out-Schwelle beendet ihn. Ein leise gebundener Tonwechsel dort und
  ein fremder Klang werden behandelt wie bisher.
- **Zwei leere Saiten im Quintabstand** (eine gezupft, die andere klingt noch nach): Erkannt wird
  der Ton, der wirklich klingt, nicht die Oktave unter der tieferen Saite. Sind beide etwa gleich
  laut, bleibt der Ton, der schon klingt.

## Updates und frühere Versionen

Beim Start schaut die App nach, ob es eine neuere Version gibt. Installiert wird nichts ohne
Klick.

- **Update:** Gibt es eine neuere Version, erscheint unten im Fenster der Knopf
  „Update auf …“. Ein Klick lädt sie und startet die App neu. Während des Ladens heißt der Knopf
  „Abbrechen“: Dann läuft die aktuelle Version mit ihrem Zustand weiter.
- **Frühere Version:** Unter „Einstellungen…“ steht die Liste aller Versionen mit ihren
  Änderungen. Eine Version auswählen und „Diese Version verwenden“ klicken. Das geht in beide
  Richtungen und beliebig oft.

So funktioniert es: Jede geladene Version liegt als eigene Kopie unter
`~/Library/Application Support/ViolinMIDI/Versions`. Beim Start übergibt die App aus „Programme“
an die gewählte Version. Seit 2.1 ersetzt eine neuere Version, die einmal sauber gestartet ist
(mit Audio und MIDI), die App in „Programme“, sofern macOS das zulässt. Startet eine gewählte
Version nicht, wird ein einzelner abgebrochener Start noch einmal versucht; danach läuft die
zuletzt funktionierende Version, nie eine ältere. Die Wahl einer Version gilt nur für die App,
unter der sie getroffen wurde: Wird eine neuere App installiert (Terminal-Zeile, von Hand), ist
eine ältere Wahl damit vergessen.

Zu wissen:

- Nach jedem Versionswechsel fragt macOS einmal neu nach dem Mikrofon-Zugriff, weil die App
  nicht bei Apple registriert ist.
- Geladene Versionen belegen je etwa 30 MB. Alte Kopien lassen sich im Finder aus dem oben
  genannten Ordner löschen, solange sie nicht gerade laufen.
- Version 1.0.0 hat noch keinen Update-Knopf. Wer sie benutzt, installiert einmal von Hand
  eine neuere Version.
- Die Versionsliste kommt von der Projektseite bei GitHub. Ohne Internet läuft die App normal
  weiter, nur ohne Update-Hinweis.

## Verzögerung

Eine Tonhöhe lässt sich erst bestimmen, wenn etwa zwei Schwingungen vorliegen. Tiefe Töne
brauchen deshalb grundsätzlich länger. Gemessen mit künstlichen Geigentönen bei 48 kHz, vom
Tonbeginn bis zur MIDI-Note, ohne Audiopuffer:

| Ton | Schnell | Normal | Sicher |
| --- | --- | --- | --- |
| B♭1 (58 Hz, tiefste Saite) | 35 ms | 51 ms | 74 ms |
| F2 (87 Hz) | 25 ms | 35 ms | 50 ms |
| C3 (131 Hz) | 17 ms | 23 ms | 33 ms |
| G3 (196 Hz) | 13 ms | 17 ms | 25 ms |
| D4 (294 Hz) | 13 ms | 14 ms | 18 ms |
| A4 (440 Hz) | 10 ms | 11 ms | 15 ms |
| E5 (659 Hz) | 9 ms | 10 ms | 14 ms |
| E6 (1319 Hz) | 6 ms | 7 ms | 11 ms |

„Ganz sicher“ setzt in den Einmess-Aufnahmen im Mittel etwa 4 ms nach „Sicher“ ein, bei unsicherem
Bogenansatz bis etwa 30 ms später. Dazu kommen der Audiopuffer von VioLogic und der von MainStage.
Ein weicher Bogenansatz verlängert die Zeit, weil die Saite später eine klare Tonhöhe hat.

## Grenzen

- **Einstimmig.** Bei Doppelgriffen gewinnt der deutlich lautere Ton. Sind beide gleich laut,
  kann eine falsche, tiefere Note entstehen. Für Doppelgriffe gibt es „Double (Beta)“.
- **Pitch Bend gilt für den ganzen MIDI-Kanal.** Springt bei einem Glissando über den
  Bend-Bereich hinaus die Note um, verstimmt das kurz den Ausklang der alten Note. Ein größerer
  Bend-Bereich vermeidet das.
- **Oktav-Pfeifen**: Spricht eine Saite zuerst in der Oktave an, wartet die App bis zu 50 ms ab.
  Hält das Pfeifen länger, wird die Oktave gespielt.
- **Sehr hohe Lagen** (ab C6) können im Ausklang kurze Extra-Noten erzeugen.

## Wenn etwas nicht stimmt

| Beobachtung | Abhilfe |
| --- | --- |
| Kein Pegel, obwohl gespielt wird | Richtigen Eingang wählen. Mikrofon-Zugriff unter Systemeinstellungen → Datenschutz & Sicherheit → Mikrofon erlauben. |
| Kein Pegel nach einem Update | macOS hat neu nach dem Mikrofon gefragt. Zugriff erlauben und die App neu starten. |
| Regler anderer MIDI-Geräte bewegen sich mit | Eigenen MIDI-Kanal wählen oder „Dynamik“ auf „Nur Anschlag“, siehe oben. |
| Geisternoten in Pausen | In-Schwelle höher stellen. |
| Leise Töne fehlen | In-Schwelle senken oder Verstärkung erhöhen. |
| Töne brechen beim leisen Streichen ab | Out-Schwelle senken. |
| Falsche Noten beim Bogenansatz tiefer Saiten | Ansprache auf „Sicher“ oder „Ganz sicher“. |
| Eine leere Saite klingt in den nächsten Ton hinein (falscher Zwischenton) | Tracking-Filter → Leersaiten-Dämpfung an. |
| Bei Doppelgriffen spielt MainStage nur einen Ton | „Double: 2. Ton“ auf einen freien Kanal mit einer zweiten Instanz des Solo-Klangs stellen, oder den Solo-Klang mehrstimmig einstellen. |
| Ein Fehler soll untersucht werden | Gleich danach „Diagnose speichern …“ unten im Fenster drücken und den Ordner weitergeben, siehe [Diagnose-Aufnahme](#diagnose-aufnahme). |
| Zu träge | Werks-Preset „Lowest Latenz“ wählen. Unten im Fenster steht die Puffergröße: 64 oder 128 Samples sind gut, 512 kosten etwa 10 ms. Im Audio-Harmonizer kommen die Stimmen mit Ensemble-Entkopplung bewusst 8 bis 22 ms später; für die kürzeste Verzögerung auf 0 % stellen. |
| Instrument klingt verstimmt oder springt | Pitch-Bend-Bereich in App und Instrument angleichen. |
| Instrument bleibt leise | „Dynamik“ auf „Nur Anschlag“ stellen oder „Alle Noten aus“ drücken, das setzt Expression zurück. |
| MainStage sieht den MIDI-Ausgang nicht | VioLogic vor MainStage starten. Nach dem Update auf 2.0 heißt der Ausgang „VioLogic“: in MainStage neu zuordnen. |
| Eine neue Version macht Ärger | Unter „Einstellungen…“ die vorige Version wählen. |
| Externe Chords: die Harmonie folgt der Start-Tonart | Unter „…“ neben der Harmonie-Quelle den MIDI-Eingang wählen. „getrennt“: die Network-MIDI-Session im Audio-MIDI-Setup wieder verbinden. Kommen Tasten an (Anzeige im Fenster), aber kein Akkord: Trenn-Note prüfen oder „Ganzes Keyboard“. |
| Audio-Harmonizer stumm | Die Statuszeile nennt den Grund. Im Harmonizer-Fenster Ausgabegerät und Kanalpaar prüfen; ein nicht angeschlossenes Gerät wird benutzt, sobald es wieder da ist. |
| Die Erkennungswerte ändern sich beim Preset-Wechsel nicht | So gewollt: Sie gehören seit 2.1 zum Geigen-Preset (Spalte „Eingang“). |
| Nach einem Besuch in 2.0 meldet 2.1 „Erkennungswerte aus Version 2.0.0 nicht übernommen …“ | Es gilt das Profil. Wer die Werte aus 2.0 will: „…“ neben dem Profil → „Werte aus Version 2.0.0 übernehmen“. |

## Aufnahmen prüfen

Das Werkzeug `violinmidi_wav` schickt eine WAV- oder AIFF-Aufnahme durch dieselbe Erkennung
wie die App und listet die Noten:

```
violinmidi_wav aufnahme.wav --mode continuous --range 2 --trace verlauf.csv
```

Damit lässt sich die Erkennung an einer Aufnahme der eigenen Geige nachstellen und abstimmen.
`--settings datei.txt` liest die Einstellungen als `schlüssel=wert`-Text, etwa
`settings-after.txt` aus einem Diagnose-Ordner des Einmessens oder `settings.txt` aus einem Ordner
der [Diagnose-Aufnahme](#diagnose-aufnahme) (`violinmidi_wav input.wav --settings settings.txt`). `violinmidi_calibrate <Ordner>`
lässt die Auswertung des Einmessens noch einmal über einen Diagnose-Ordner laufen (Profimodus).

## Selbst bauen

Voraussetzung: CMake 3.22 oder neuer und ein C++17-Compiler (auf dem Mac Xcode). JUCE 9.0.6
wird beim Konfigurieren automatisch geladen.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
cmake --build build --parallel
./build/violinmidi_tests
```

Die App liegt danach unter `build/app/ViolinMIDI_artefacts/Release/ViolinMIDI.app`.
`ViolinMIDI --selftest` prüft ohne Fenster die Erkennung, Presets und Einstellungsdatei mit den
Geigen-Presets, das Speichern des Einmessens, das Layout aller Fenster-Varianten
(`--layout-check` allein) und den virtuellen MIDI-Port.

Jeder Push auf `main` baut die App bei GitHub (`.github/workflows/build.yml`) und lässt alle
Tests laufen. Eine neue Version entsteht so:

1. Versionsnummer in `CMakeLists.txt` erhöhen und in `CHANGELOG.md` einen Abschnitt dafür anlegen.
2. Auf GitHub unter **Actions → Build VioLogic for macOS → Run workflow** den Zweig `main` wählen,
   **Release** ankreuzen und starten. Alternativ ein Tag mit derselben Nummer pushen, zum Beispiel `v1.2.0`.

Besteht der Build mit allen Tests, legt er das Tag an, die Version erscheint auf der Projektseite
und der Update-Knopf findet sie. Eine schon veröffentlichte Nummer wird nie überschrieben.

| Ordner | Inhalt |
| --- | --- |
| `core/` | Tonhöhenerkennung und Notenlogik, reines C++ ohne Abhängigkeiten |
| `app/` | Fenster, Audio-Eingang, MIDI-Ausgang und Updater (JUCE) |
| `tests/` | Automatische Tests mit künstlichen Geigensignalen |
| `tools/` | `violinmidi_wav` zum Prüfen von Aufnahmen, `violinmidi_harmonize` für den Audio-Harmonizer, `violinmidi_calibrate` für Diagnose-Ordner des Einmessens |
| `assets/` | Das Emblem (`Emblem.png`, freigestellt aus dem Logo) und das App-Icon, erzeugt mit `ViolinMIDI --render-icon assets/AppIcon.png` |

## Erweitern

Die App ist so aufgebaut, dass Neues an genau einer Stelle dazukommt:

| Vorhaben | Wo |
| --- | --- |
| Name, Farben, Logo ändern | `app/Brand.h`, `app/Brand.cpp`, `assets/Emblem.png` (Anzeigename für macOS zusätzlich `VIOLINMIDI_DISPLAY_NAME` in `app/CMakeLists.txt`) |
| Aussehen aller Standard-Bedienelemente | `app/Theme.cpp`; Schalter mit grün/rot: `setSwitchStyle()` in `app/Theme.h` |
| Start-Animation, „Über VioLogic“ | `app/SplashOverlay.cpp`, `app/AboutPanel.cpp` |
| Neue Einstellung, die gespeichert wird | eine Zeile in der Tabelle in `core/SettingsText.cpp`; sie landet damit in der Einstellungsdatei, in den Presets und im Text der Diagnose-Ordner. Ihr Geltungsbereich (`Scope`) sagt, ob ein Preset sie mitbringt (`preset`), ob sie zum Geigen-Preset gehört (`profile`, dazu `core/Profiles.h`) oder zur Verkabelung (`wiring`, wie „Nur Harmoniestimmen“) |
| Kamera: was die Körperpunkte bedeuten | `app/CameraLogic.cpp` (Schnecken-Pad und Gesten, ohne JUCE, getestet in `tests/test_camera.h`); das Bild und die Punkte kommen aus `app/CameraTracker_mac.mm`, das Fadenkreuz ist `app/PadHud.cpp` |
| Klang der Audio-Harmonie | `core/Harmonizer.cpp`, die Kurven `core/Curve.h` und ihr Editor `app/CurveEditor.cpp`; ausprobieren ohne App mit `violinmidi_harmonize` |
| Smart Voicing | `core/SmartVoicing.h`, `core/OutputStage.cpp`, `app/VoicingPanel.cpp`, `tests/test_smart26.h` |
| Harmoniearten, Diatonisch/Chromatisch | `core/Scale.h` (Voicings als Abstände, getestet in `tests/test_v2.h`) |
| Neues Bedienelement im Fenster | im Konstruktor von `app/MainComponent.cpp` anlegen und mit `addItem()` in eine Spalte setzen; das Layout ergibt sich, auch im Vollbild (`app/WindowLayout.cpp`). Alle sechs Spalten haben schon fünf Einträge: Neues kommt in ein Fenster oder einen „…“-Aufruf. `ViolinMIDI --layout-check` prüft jede Variante |
| Regler per MIDI steuerbar machen | ein Eintrag in `app/Params.cpp`; er erscheint von selbst in der Mapping-Tabelle |
| Neue Live-Anzeige | `app/Widgets.cpp`, gefüttert aus `MainComponent::timerCallback()` |
| Andere Erkennung | `core/PitchDetector.cpp`, `core/NoteTracker.cpp` (ohne JUCE, Tests in `tests/`) |
| Was aus den erkannten Noten gesendet wird (Tonart, Harmonie, Freeze, MPE) | `core/OutputStage.cpp`; die Regeln stehen oben in `core/OutputStage.h` |
| Externe Chords: Akkorderkennung, Skalen, Modi | `core/Chord.cpp` und `core/ChordTracker.cpp` (Tests `tests/test_chord.h`, `tests/test_chordstage.h`); der MIDI-Eingang `app/ChordInput.cpp`, das Fenster `app/ChordPanel.cpp` |
| Einmessen: Schritte, Auswertung, Bericht | `core/Calibration*.cpp` (Tests `tests/test_calibration.h`); der Ablauf `app/CalibrationSession.cpp`, das Fenster `app/CalibrationWizard.cpp` |
| Auto-Scale, Intonationsanzeige, Piezo-EQ (2.4) | `core/AutoScale.cpp`, `core/Intonation.cpp`, `core/StringTone.cpp` und `core/PiezoEq.cpp` (Tests `tests/test_24s.h`, `test_24t.h`, `test_24e.h`); die Fenster `app/AutoScalePanel.cpp`, `app/IntonationView.cpp`, `app/AudioPanel.cpp` |
| Programmdokumentation | `docs/dokumentation/*.md`, gebaut mit `tools/build-docs.sh` zu `docs/VioLogic-Dokumentation.pdf` |
| Statuszeile | `MainComponent::updateStatus()`; Reihenfolge: Audio-Eingang, Harmonizer-Ausgang, MIDI-Ausgang, Akkord-Eingang, „Einmessen läuft“, Hinweise, Update |

Regeln, damit es schnell und sicher bleibt:

- Im Audio-Thread (`AudioHost::audioDeviceIOCallbackWithContext`, `vm::Engine::process`) nichts
  anlegen, nichts sperren, nicht warten. Die Erkennung braucht derzeit etwa 3 % eines
  Prozessorkerns.
- Anzeigen zeichnen sich nur neu, wenn sich etwas geändert hat (30 Bilder pro Sekunde).
- Bestehende Einstellungs-Schlüssel nie umbenennen: Alle Versionen lesen dieselbe Datei.
- `kSchema` (in `app/SettingsStore.h`) bleibt bei 3. Ältere Versionen schreiben beim Speichern
  wieder ihr Schema zurück; ein höheres würde deshalb nach jedem Besuch in 2.0 noch einmal
  umgerechnet. Ändert sich die Bedeutung eines Werts, erkennt man alte Daten stattdessen daran,
  dass ein Schlüssel fehlt, den erst die neue Version schreibt, und rechnet in `core/SettingsText.cpp`
  um, mit Test (Beispiel: `migrateHold()` an `harmonySource` für „Ton halten“).
- `harmonySource` wird mit dem Preset gespeichert: Ein Preset aus 2.0 lädt deshalb mit „Feste
  Tonart“. Das ist gewollt; wer mit externen Chords spielt, speichert seine Presets einmal neu.
- Die Kamera-Zuordnungen stehen im Preset als Objekt `camera` unter `settings`
  (`CameraSettings::assignmentsToVar()`); was nicht darin steht, bleibt app-weit in der
  Einstellungsdatei. Ältere Versionen lassen das Objekt beim Umbenennen und Zurückspeichern stehen.
- Das Repository hieß bis 2.0 `ViolinMIDI` und heißt jetzt `VioLogic`. Ältere Versionen fragen noch
  unter dem alten Namen nach Updates, GitHub leitet sie weiter. Deshalb unter diesem Konto nie wieder
  ein Repository `ViolinMIDI` anlegen, sonst finden sie keine Updates mehr.
- Dateiname, Programmname und Bundle-ID (`ViolinMIDI`, `app.violinmidi.ViolinMIDI`) nicht ändern:
  Ältere Versionen erkennen Updates daran, und macOS hängt die Mikrofon-Freigabe daran.

## Lizenz

Die App verwendet JUCE und steht deshalb wie JUCE unter der AGPLv3. Der Quelltext liegt
vollständig in diesem Repository.
