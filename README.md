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

## Neu in 3.1

- In der Matrix oben links schaltest du Audio und MIDI für Solo und Akkorde einzeln.
  Beide Spalten haben jetzt **Hold** und **Step** mit eigener Mute-Toleranz.
- **01 Eingang** enthält beide Pegelschwellen. **03 Filter** bündelt die Filter
  und zeigt live die geschätzte Verzögerung für MIDI und Audio-Akkorde.
- Unter **05 Akkorde** bestimmst du für Audio und MIDI getrennt, ob der Soloton
  auf dem Akkordkanal mitspielt und wie laut die Begleitstimmen sind.
- Der Audio-Harmonizer liegt unter **06 Effekte** auf Platz 01. Jede seiner
  drei Kurven hat einen eigenen Schalter und Editor. Crazy-Grains und Hall
  können eigene Presets speichern. Die Beta-Funktion „Double“ entfällt.

[Bedienung der Version 3.1](docs/dokumentation/08i-version-3-1.md)

## Historie

Die folgenden Hinweise beschreiben die Bedienung der jeweiligen früheren Version.

### Neu in 3.0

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

### Neu in 2.7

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

### Neu in 2.6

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

### Prüfstand 2.5 · VMP 1.0

Unter **Einstellungen → VMP** lässt sich eine zweite virtuelle MIDI-Quelle einschalten.
Sie heißt **VioLogic VMP**. In der Band nur diese Melodiequelle auswählen, damit keine
Note doppelt ankommt. In Standard-MIDI Hauptstimme und Harmonie auf getrennte Kanäle legen.
MPE Lower Zone verteilt die Stimmen automatisch. Der bisherige
Port bleibt erhalten. Der Direktmonitor ist beim Start aus und gilt nur für die Sitzung.

Standard-MIDI funktioniert ohne Hersteller-ID. Die [VMP-Spezifikation](docs/protocol/VMP-1.0.md)
beschreibt die zusätzlich mögliche Kontextübertragung und den privaten Testbetrieb.
[Prüfergebnisse](docs/IMPLEMENTATION_STATUS.md) und [Mac-Testplan](docs/MAC.md) vor einer
Freigabe beachten. Der komplette Geräte- und Bühnentest steht aus.

### Neu in 2.4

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

### Neu in 2.3.1

- **„Ganz sicher“ beim Ausklingen:** Klingt ein Ton unter der In-Schwelle aus, bleibt die Harmonie
  stehen, bis Out erreicht ist, statt zu flattern; Sprünge der Erkennung auf Obertöne beenden oder
  verändern den Ton dort nicht mehr, solange er selbst noch klingt.
- **Gezupfte leere Saiten:** Klingt die Nachbarsaite im Quintabstand noch, springt die Erkennung
  nicht mehr ein oder zwei Oktaven zu tief (G3 mit klingender D4 wurde G2, D4 mit A4 wurde D2).

### Neu in 2.3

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

1. **Einstellungen → Audio** öffnen, das Interface und den Eingang wählen, an dem die Geige hängt.
   Puffergröße so klein wie möglich (64 oder 128 Samples). Die Abtastrate nicht verändern,
   sie gilt für alle Programme am Interface.
2. Unter **01 Eingang** kräftig spielen und die **Verstärkung** so stellen, dass der
   Pegelbalken weit nach rechts geht, ohne gelb zu werden. Gelb zeigt Übersteuerung an.
3. In einer Spielpause die **In-Schwelle** knapp über das Grundrauschen legen. Die
   **Out-Schwelle** etwas tiefer stellen, damit leise Töne ausklingen können.
4. Unter **Einstellungen → MIDI-Steuerung** den **Solo-Kanal** und den **Akkordkanal**
   wählen. Für unterschiedliche Klänge in MainStage zwei verschiedene Kanäle nehmen.
5. Oben links in der orangefarbenen Zeile **MIDI** die Spalte **Solo** einschalten.
   Einen Ton spielen und die erkannte Note links neben der Grafik prüfen.

[Automatisches Einmessen](#automatisches-einmessen) übernimmt unter anderem die Schritte 2
und 3. Die Werte landen im Geigen-Preset unter **01 Eingang**.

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

- Unter **Einstellungen → MIDI-Steuerung** einen eigenen **Solo-Kanal** wählen, den kein anderes Gerät benutzt.
- In MainStage im Layout-Modus ein eigenes Keyboard-Bedienelement für die Geige anlegen und ihm
  den MIDI-Ausgang von VioLogic zuweisen. Den übrigen Bedienelementen ihr jeweiliges Gerät zuweisen
  statt „Alle“.
- Schnelle Abhilfe ohne Umbau: „Dynamik“ auf „Nur Anschlag“ stellen. Dann sendet die App keine
  Expression mehr.

## Bedienung

### Ausgänge und Freeze

Die Matrix oben links trennt **Audio** (blau) und **MIDI** (orange). In beiden Zeilen
schaltest du **Solo** und **Akkorde** einzeln. Grün bedeutet an, Rot aus. Die Schalter
**Erkennung** und **MIDI** darüber wirken weiterhin auf beide Spalten.

Unter **05 Akkorde** wählst du für **Audio · Akkordkanal** und **MIDI · Akkordkanal**
jeweils eine der beiden Varianten.

| Auswahl | Audio | MIDI |
| --- | --- | --- |
| **Solo + Akkorde** | Der Soloton spielt im Akkordkanal mit. VioLogic schaltet den separaten Audio-Soloweg stumm, damit sich die beiden Signale nicht überlagern. | Der Akkordkanal enthält den gespielten Ton auch bei ausgeschaltetem MIDI-Solo. Nutzen beide Wege dieselbe Kanalnummer, sendet VioLogic die Note nur einmal. |
| **Nur Akkorde** | Du kannst Audio-Solo wieder separat einschalten. Der Akkordkanal liefert nur die Begleitstimmen. | Die Begleitstimmen laufen über den Akkordkanal. MIDI-Solo lässt sich unabhängig schalten. |

Mit dem jeweiligen **Akkord-Offset** senkst du die Begleitstimmen um bis zu 50 % ab.
Der Soloton behält seinen Pegel. Der Audio-Regler wirkt nur bei **Solo + Akkorde**.
Unter **Nur Akkorde** bleibt der Wert gespeichert. Für einzelne Audio-Stimmen
findest du rechts in **05 Akkorde** Pegel, Panorama und Stummschaltung.

Ältere Sound-Presets behalten zunächst die bisherige Stimmenverteilung und den
gemeinsamen Offset. Beim ersten Ändern eines Ausgangs, des Kanalinhalts oder
eines Offsets übernimmt VioLogic die bisherigen Werte für die getrennte Steuerung.

In der Zeile **Freeze** wählst du für jede Spalte **Hold** oder **Step**.
Ein Druck auf den bereits gewählten Modus löst ihn aus. In der Grafik erscheinen
**CHORD FREEZE** und direkt darunter **SOLO FREEZE** jeweils nur bei aktivem Freeze.

- **Hold** hält den aktuellen Ton oder Akkord bis zum nächsten Druck. In einer Pause
  wartet Hold auf den nächsten Ton.
- **Step** übernimmt bei jedem Druck den aktuellen Ton oder Akkord. Drückst du in
  einer Pause, wartet Step auf den nächsten Ton. Verstreicht die **Mute-Toleranz**
  ohne neuen Ton, gibt Step den gehaltenen Klang frei. Unter **02 Erkennung** stellst
  du die Zeit für Solo und Akkorde getrennt ein, von 0 bis 300 ms, ab Werk 100 ms.

Für eine Melodie über einem stehenden Akkord wähle für Audio **Nur Akkorde**,
schalte beide Audio-Wege ein und aktiviere unter **06 Effekte** den Harmonizer
für **AA**. Spiele den Ausgangston und drücke in der Spalte **Akkorde** auf das
markierte **Hold**. Jetzt kannst du darüber weiterspielen. Ein zweiter Druck auf
**Hold** gibt den Akkord frei. **Alle Noten aus** und **Erkennung aus** lösen beide Spuren.

### Einstellungen im Überblick
| Einstellung | Wirkung |
| --- | --- |
| **Stufenlos** (Taste 1) | Pitch Bend folgt der Saite exakt, mit Glissando und Vibrato. |
| **Vibrato geglättet** (Taste 2) | Glissando wird übertragen, Vibrato bis etwa ±40 Cent herausgefiltert. |
| **Halbtöne** (Taste 3) | Kein Pitch Bend. Beim Rutschen wird jeder erreichte Halbton neu angeschlagen. |
| **Pitch-Bend-Bereich** | Muss zum Instrument passen, ±0,2 bis ±48 Halbtöne. Der Bend (14 Bit, Mitte 8192) wird genau auf den Bereich skaliert und bleibt darüber bei 0 bzw. 16383 stehen. Erreicht ein Glissando den nächsten Halbton außerhalb des Bereichs, wird neu angeschlagen. |
| **Vibrato-Glättung** | Wie stark „Geglättet“ das Vibrato herausfiltert, 0 bis 100 %. |
| **Erkennung an/aus** (Leertaste) | Aus beendet sofort alle Noten und hält die Echtzeit-Grafik an. |
| **MIDI an/aus** | Schaltet MIDI-Solo und MIDI-Akkorde zusammen aus. Die Audioausgabe läuft weiter. Beim Einschalten kommen die zuvor gewählten MIDI-Wege zurück. |
| **Geigen-Preset** | Unter **01 Eingang** kannst du über „…“ Geigen-Presets anlegen, umbenennen, löschen und einmessen. Jedes speichert Saitenzahl, Verstärkung, In- und Out-Schwelle, Tracking-Filter, tiefsten Ton, Kamera-Totzone, Pegel je Saite und die eingemessenen Saitendaten. Ein Wechsel des Sound-Presets lässt diese Werte unverändert. |
| **Akkordquelle** | Unter **04 Tonart** wählst du „Feste Tonart“, [Externe Akkorde](#externe-akkorde) oder [Auto-Scale](#auto-scale). Die Quelle gehört zum Sound-Preset. Rechts daneben steht der aktuelle Akkord bzw. die erkannte Tonart. |
| **Tonart / Skala** | Wähle einen Grundton. Als Skalen gibt es Dur, natürliches, harmonisches und melodisches Moll, Dorisch, Mixolydisch, Phrygisch, Phrygisch Dominant, Lydisch, Lokrisch, Dur- und Moll-Pentatonik, Blues-Skala. In der Liste steht unter jedem Namen, wofür die Skala typisch ist. Bei externen Akkorden die Tonart, mit der die Erkennung beginnt. |
| **Nur Töne der Tonart** | Fremde Töne werden nicht angeschlagen und beenden die laufende Note. Rutscht der Finger in einen Ton der Skala, beginnt dieser. Bei externen Akkorden gilt die Skala des aktuellen Akkords. |
| **Nur Pentatonik-Töne** | Lässt bei fester Tonart die fünf Töne der zugehörigen Pentatonik durch. Bei externen Akkorden gilt die zum Akkord passende Pentatonik. |
| **Ton halten** | Gilt für jeden Ton-Filter: Der letzte gültige Ton klingt bei fremden Tönen weiter, bis ein passender Ton kommt oder der Pegel unter die Out-Schwelle fällt. (Hieß bis 2.0 „Pentatonik-Ton halten“ und wirkte nur bei Skalen mit weniger als sieben Tönen; Einstellungen von dort bleiben so, wie sie klangen.) |
| **Akkorde** | Zu jedem Ton erklingen die Stimmen des Voicings. Im Standard-MIDI bleiben die Begleitstimmen auf festen Halbtönen. Gleitet der Soloton in C-Dur von C nach D, kann aus dem C-Dur-Dreiklang nach 30 ms D-Moll werden. |
| **Smart Voicing** | Öffne oben im Voicing-Menü „Smart Voicing“. Wähle **Dreiklang** oder **Powerchord** (Grundton und reine Quinte). Beim Dreiklang erlaubst du mit sus2, sus4, 7, 7/9 und add9 einzelne Erweiterungen. Die App wählt passend zu Tonart und Melodieverlauf. Passt keine oder ist keine erlaubt, bleibt der Dreiklang. MIDI und Audio verwenden dieselben Stimmen. Das gilt bei fester Tonart und Auto-Scale. Bei externen Akkorden gilt die Matrix. |
| **Klangfarbe** | 0 % spielt nur Dreiklang oder Powerchord. Bei 33 % hörst du gelegentlich einen Vorhalt oder add9. 66 % ist die Voreinstellung für eine ausgewogene Mischung. 100 % lässt auch spannungsreichere Klänge zu. „Dynamik für 7 und 9“ setzt für diese Erweiterungen zusätzlich eine RMS-Schwelle. Alle Einstellungen gehören zum Sound-Preset. |
| **Rolle der Melodie und Register** | Die Geige kann Grundton, Terz, Quinte oder Oberstimme spielen. „Automatisch“ berücksichtigt den vorherigen Akkord. Die Stimmführung sucht kurze Wege, Drop-2 setzt die zweithöchste Stimme eine Oktave tiefer. „Grundton im Bass“ hält den Akkordgrundton unten. Die Registergrenzen verschieben erzeugte Stimmen in passenden Oktaven. Stimmen ohne Platz entfallen. Der Soloton bleibt unverändert. |
| **Voicing** | „Total Free Voicing“ bietet bis zu 10 eigene Stimmen zwischen −24 und +24 Halbtönen. Dann Enger Dreiklang (1-3-5), Septakkord (1-3-5-7), Open (1-5-10), Power (1-5-8), Quart (1-4-7), Terz-Duett, Sexten-Duett und fünf Oktav-Voicings (bei diesen klingen nur die genannten Oktaven). Nach der Wahl öffnet sich die Intervall-Matrix mit den Stimmen des Voicings (wieder über „…“). Dort lassen sich Töne hinzufügen und abwählen. Das veränderte Voicing heißt dann zum Beispiel „Enger Dreiklang FV“ und wird mit dem Preset gespeichert. „Zurücksetzen“ holt die ursprüngliche Auswahl zurück. Unter **Eigene Voicings** im selben Menü lässt sich das aktuelle Voicing mit eigenem Namen speichern, später wieder aufrufen, umbenennen und löschen. Diese Liste gilt für die ganze App, unabhängig von den Presets. |
| **Akkordmodus** | **Diatonisch** zählt die Tonstufen der Skala ab. So kann eine Terz je nach Stufe groß oder klein ausfallen. **Chromatisch** übernimmt die Halbtonabstände der Matrix. Außerhalb der Tonart gelten ebenfalls diese Abstände. Smart Voicing folgt der Tonart, der Powerchord verwendet die reine Quinte. Bei [externen Akkorden](#externe-akkorde) gibt es vier Modi. |
| **Glissando-Sperre** | Beim Rutschen ohne neuen Bogenstrich bleiben die Akkorde auf der zuletzt angestrichenen Note. Ein sauberer Fingerwechsel oder ein neuer Strich nimmt sie sofort mit. Die Vibrato-Kopplung bleibt aktiv. Für MIDI brauchst du einen eigenen Akkordkanal. Sehr langsames Rutschen unter etwa 6 Halbtönen pro Sekunde nimmt die Akkorde mit. |
| **In-Schwelle / Out-Schwelle** | Über der In-Schwelle kann ein Ton beginnen, erst unter der Out-Schwelle endet er. Die Out-Schwelle liegt nie über der In-Schwelle. |
| **Filter** | Alle Regler für Erkennung, Audiostörungen und Tracking stehen unter [03 Filter](#03-filter). |
| **MIDI-Effekte** | Unter **06 Effekte** wählst du pro Platz **MS** für MIDI-Solo und **MA** für MIDI-Akkorde. [Hall und Crazy-Grains](#hall-und-crazy-grains) können beide Wege bearbeiten. |
| **Artikulation** | Aus, Sanft oder Stark: Ein steiler Tonanfang (gezupft) bekommt eine hohe, ein weicher (gestrichen) eine niedrige Anschlagstärke. Verzögert nichts. Auf den tiefsten Saiten ist der Unterschied kleiner. |
| **Werks-Preset „Lowest Latenz“** | Im Preset-Menü ganz oben. Stellt Ansprache auf „Schnell“, Bewegung auf „Stufenlos“, alle Glättungen auf null und den Audio-Puffer auf die kleinste Größe ab 64 Samples. Das Geigen-Preset (Verstärkung, Schwellen, Tracking-Filter, tiefster Ton, Totzone) bleibt erhalten. Die Statuszeile meldet einen aktiven Sprungschutz. Tonart, Akkorde, Audio-Harmonizer, MIDI-Einstellungen und Kamera-Zuordnungen bleiben ebenfalls. |
| **Sound-Presets** | Oben im Fenster Klänge mit ihren Kamera-Zuordnungen speichern, laden, umbenennen oder löschen. Geigen-Preset, Audio-Ausgänge und Kamera-Einrichtung bleiben beim Laden erhalten. Jedes Preset hat einen Platz von 001 bis 128 und liegt als lesbare JSON-Datei im Preset-Ordner („…“ → „Preset-Ordner zeigen“). |
| **Dynamik: Anschlag und Verlauf** | Anschlagstärke plus laufender Controller: An- und Abschwellen des Bogens steuert das Instrument. |
| **Dynamik: Nur Anschlag** | Velocity aus dem Pegel beim Tonbeginn, danach keine Dynamikdaten. |
| **Dynamik: Feste Stärke** | Jede Note mit derselben Velocity, eingestellt unter „Anschlagstärke“ (sie steht dann am Platz der Dynamik-Glättung). |
| **Dynamik-Ziel** | Welcher Controller den Verlauf trägt: CC11 (Expression), CC1 (Modwheel), CC2 (Breath) oder CC1 und CC11 zusammen. |
| **Dynamik-Glättung** | 0 bis 150 ms. Glättet schnelle Pegelschwankungen des Bogens im Controller. Wirkt nur bei „Anschlag und Verlauf“; bei „Feste Stärke“ zeigt derselbe Platz die Anschlagstärke. |
| **Ansprache** | Schnell, Normal, Sicher oder Ganz sicher („Ganz“), siehe [Verzögerung](#verzögerung). Bei „Ganz sicher“ beginnt ein Ton erst nach mehreren eindeutigen Messungen. Bei unsicherem Ansatz bleiben die Akkordstimmen still und die Grafik zeigt „unsicher“. Klingt der Ton unter der In-Schwelle aus, halten die Akkorde bis zur Out-Schwelle oder zum nächsten Ton. |
| **Tiefster Ton / Saiten** | Töne darunter werden ignoriert. Höher gesetzt reagieren auch tiefe Lagen schneller. Die Saitenwahl 4/5/6/7 daneben stellt den tiefsten Ton passend ein (G3, C3, F2, B♭1). |
| **Kammerton A** | Bezugston für die Notenzuordnung, 430 bis 450 Hz. |
| **Intonationsanzeige** | Unter der großen Note, siehe [Intonationsanzeige](#intonationsanzeige). Ein Klick darauf wählt den Bezug oder blendet sie aus. |
| **MIDI-Kanäle** | Unter **Einstellungen → MIDI-Steuerung** für Standard-MIDI Kanal 1 bis 16 wählen. **MPE** verteilt Melodie und jede Akkordstimme automatisch auf die Kanäle 2 bis 16 der Lower Zone. Am Synthesizer MPE aktivieren. VioLogic richtet ±48 Halbtöne Pitch Bend ein und sendet den Pegel als Channel Pressure, auch bei fester Anschlagstärke. **MPE + Y** sendet zusätzlich die Klanghelligkeit als CC 74. Bei **MPE alt** behalten die Akkordstimmen ihren festen Kanal wie in den bisherigen MPE-Presets. |
| **Alle Noten aus** | Beendet alle Noten, auch eingefrorene, und stellt Pitch Bend und Controller zurück. |
| **Einmessen …** | Oben im Fenster: das automatische Einmessen, siehe unten. |
| **Vollbild** | Der Knopf ganz rechts oben oder Ctrl + Cmd + F; ESC beendet es. Siehe [Vollbild](#vollbild). |

Die Einstellungen werden gespeichert, aber nicht pro MainStage-Patch. Der Modus lässt sich
mit den Tasten 1, 2 und 3 umschalten, solange das VioLogic-Fenster vorne ist. Jedes
Bedienelement erklärt sich, wenn die Maus kurz darauf stehen bleibt.

### 03 Filter

Die Filter stehen von links nach rechts in der Reihenfolge der Signalverarbeitung.

1. **Erkennung · Frequenzfilter** entfernt Netzbrummen vor der Tonhöhenerkennung.
   Stelle den **Brummfilter** auf die Netzfrequenz, etwa 50 Hz. Eine höhere **Güte Q**
   lässt mehr benachbarte Frequenzen durch. **Hochpass** und **Tiefpass** begrenzen den
   Bereich, in dem VioLogic die Tonhöhe sucht.
2. **Audio · Störfilter** enthält die **Rumpelsperre** für tiefe Griffgeräusche und den
   **Krächzfilter** gegen raue Ansätze vor der Tonverschiebung. Spiele kurze Striche und
   leise Töne im Wechsel. Erhöhe die **Schwelle**, bis die Anzeige **Dämpfung** bei
   Kratzern ausschlägt. Wenn der Filter auch leise Töne erwischt, nimm die Schwelle
   etwas zurück. **Stärke** begrenzt die Dämpfung. Solo Dry und MIDI-Erkennung bleiben
   von diesen beiden Filtern unberührt.
3. **MIDI + Akkorde · Tracking** prüft unsichere Oktaven. Der **Anstreich-Schutz**
   wartet am Tonbeginn bis zu 60 ms, die **Oktavsprung-Sperre** während des Tons bis
   zu 100 ms. Der **Sprungschutz** prüft im gewählten **Fenster** nach dem Anstreichen
   Sprünge ab dem eingestellten **Intervall** in Halbtönen. Erst wenn der Sprung die
   **Sperrzeit** überdauert, übernimmt VioLogic den neuen Ton.
4. **MIDI + Akkorde · Saiten** enthält die **Überbrückung** für kurze Lücken der Erkennung
   beim Bogenwechsel, solange der Pegel über der Out-Schwelle bleibt. Die
   **Leersaiten-Dämpfung** blendet eine nachklingende Leersaite samt Obertönen aus
   der Erkennung aus. **Stärke** und **Abklingfenster** regeln, wie stark und wie lange
   das passiert. Ab Werk sind es 75 % und 900 ms. Das Einmessen passt die Dauer je Saite
   an. Bei hohem **Re-Trigger** hebt schon ein leiser neuer Strich die Dämpfung auf.

Unten zeigt **Theoretische Latenz** laufend die geschätzte Verzögerung in Millisekunden
für MIDI und Audio-Akkorde. Die Berechnung verwendet die aktuelle Tonhöhe, in Spielpausen
A4. **inkl. Treiber** berücksichtigt die vom Gerät gemeldeten Zeiten. **DSP** zeigt nur
die Signalverarbeitung. Unsichere Ansätze können die tatsächliche Wartezeit verlängern.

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
Namen, die MIDI-Akkorde heller orange, die Stimmen des Audio-Harmonizers grün. Ein grauer Balken
ist die erkannte Note, wenn die MIDI-Hauptstimme aus ist. Gestrichelte Balken zeigen, wo der
Sprungschutz („Sprung“) oder die Glissando-Sperre („Gliss“) etwas zurückgehalten hat.

Im unteren Viertel, im selben Zeitraster, die Lautstärkekurve des Bogens mit den Linien der In- und
der Out-Schwelle: Steigt die Kurve über In, kann ein Ton beginnen, fällt sie unter Out, endet er.
Ein schmales Band um die Kurve zeigt, wie weit der Pegel zwischen zwei Bildern schwankt. In der Ecke
stellen „Zeit −/+“ und „Höhe −/+“ den Ausschnitt getrennt ein: die Zeit von 1,5 bis 24 Sekunden, die
Höhe von 5 bis 36 Halbtönen (der Pegel zoomt mit); „Standard“ holt beides zurück. Der Zoom wird
gespeichert. Bei externen Akkorden steht der aktuelle Akkord links bei der Note.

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
feste Tonart, bei externen Akkorden die Skala des Akkords, bei Auto-Scale die erkannte Tonart). Die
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
Kamera oder ist ihr Fenster offen, sitzt die Kamera-Steuerung rechts im Hauptfenster.
„Kamera …“ zeigt und verbirgt sie dort, ohne die Kamera auszuschalten.
Nach dem Vollbild kommt das Kamera-Fenster nur wieder, wenn es vorher offen war. Die App startet
immer im Fenster. Das Vollbild ist kein eigener Space von macOS (dessen Vollbildmodus nimmt VioLogic
nicht): MainStage erreicht man wie gewohnt mit Cmd + Tab.

### Steuerung per MIDI

Unter Einstellungen, Seite „MIDI-Steuerung“: einen MIDI-Eingang wählen (zum Beispiel ein
Fußpedal) und jedem Regler einen Controller oder eine Note zuweisen. „Lernen“ übernimmt die
nächste eintreffende Nachricht. Ein Controller schaltet Schalter ab Wert 64 ein, verteilt sich
bei Auswahlen auf die Möglichkeiten und stellt Regler stufenlos; eine Note schaltet um oder
springt zur nächsten Möglichkeit. Die Zuweisungen werden gespeichert.

Ein Program Change lädt das Preset mit dieser Nummer. Program 0 lädt Preset 001.
Auf derselben Seite wählst du den Kanal dafür. Du kannst einem Fußschalter auch
„Nächstes Preset“, „Vorheriges Preset“ oder den Wechsel des Geigen-Presets zuweisen.

Die vier Wege **Audio Solo**, **Audio Akkorde**, **MIDI Solo** und **MIDI Akkorde**
sind einzeln zuweisbar. Die Liste enthält außerdem die beiden Einstellungen für
**Solo + Akkorde**, beide Akkord-Offsets, die Akkordquelle, den Akkordmodus und die
Glissando-Sperre. „MIDI an/aus“ schaltet beide MIDI-Wege gemeinsam.

**Pedal für Hold und Step**

Weise unter **Einstellungen → MIDI-Steuerung** die Funktion **Freeze Solo** oder
**Freeze Akkorde** einem Taster zu. Für **CC 25** löst der Wert 127 einmal aus.
Erst 0 gibt den Taster für den nächsten Druck frei. Die Dauer und Zwischenwerte
spielen keine Rolle. Andere CCs schalten im Hold-Modus direkt an und aus.
Für einen Akkordtaster auf einem anderen CC wähle „Akkorde halten (Taster)“.
Ab 64 zählt der Druck, unter 64 das Loslassen. Eine zugewiesene Note arbeitet als Taster.

Im Step-Modus übernimmt ein Druck den gerade erkannten Ton oder Akkord. Nur bei
Stille läuft die Mute-Toleranz der jeweiligen Spur. Lässt du den Taster vorher los,
bleibt das Zeitfenster offen. Ein erneuter Druck startet es neu. Step-Modus und
Mute-Toleranz lassen sich für Solo und Akkorde auch per MIDI einstellen.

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
Einmessen stellt (Verstärkung, Schwellen, Tracking-Filter, tiefster Ton, Akkordpegel),
gesperrt. Freeze, „Erkennung an/aus“ und alles andere funktionieren weiter.

### Audio-Harmonizer

Öffne **06 Effekte** und klicke links auf **01 Harmonizer**. Am Einschaltsymbol
aktivierst du den Platz, rechts vergleichst du **A Original** und **B Neu**.
Für Begleitstimmen schalte oben links **Audio → Akkorde** und auf Platz 01 **AA** ein.
VioLogic verschiebt den Klang deiner Geige in die Töne des gewählten Voicings.
Die Tonart und die Akkordquelle findest du unter **04 Tonart**, Voicing, Akkordmodus,
Glissando-Sperre und den Inhalt des Akkordkanals unter **05 Akkorde**.

Unter **Einstellungen → Audio** wählst du das **Ausgabegerät** und das **Kanalpaar**.
„Automatisch“ verwendet den Standard-Ausgang von macOS. Mit **Vier Stereo-Busse**
kannst du die Signale einzeln auf bis zu 16 Ausgänge verteilen. **Solo Dry** liefert
das Eingangssignal nach der Verstärkung, **Solo Wet** das bearbeitete Solo einschließlich
Solo Freeze. **Akkorde Dry** enthält die Akkordstimmen vor den Effekten 02–05,
**Akkorde Wet** danach. Die Ausgangszuordnung gilt für alle Sound-Presets.

Fehlt ein gewähltes Gerät, bleibt der Eingang offen und die Statuszeile meldet die
stumme Ausgabe. Sobald das Gerät wieder da ist, verwendet VioLogic es erneut.
Bei unterschiedlichen Ein- und Ausgabegeräten hilft ein Aggregate Device mit
Drift-Korrektur im Audio-MIDI-Setup.

**MainStage über BlackHole** – In MainStage BlackHole als Eingang und das Interface als
Ausgang einstellen. In VioLogic BlackHole als Ausgang wählen. VioLogic übernimmt die aktuelle
Abtastrate von BlackHole und verwendet nach Möglichkeit 64 oder 128 Samples. Stimmen die
unterstützten Raten nicht überein, bleibt die Ausgabe stumm. Dann in „Audio-MIDI-Setup“ eine
gemeinsame Rate wählen, zum Beispiel 44,1 oder 48 kHz. Der Direktmonitor ist bei BlackHole
gesperrt. Hörst du die Geige in MainStage schon trocken, wähle in **05 Akkorde**
für Audio **Nur Akkorde** und schalte **Audio Solo** in der Matrix aus.

Unter **01 Harmonizer** stehen **Akkordpegel** und **Eingang · Trim**. Leuchtet bei
kräftigen Strichen die rote Clip-Lampe, senke den Trim. Die Erkennung bleibt dabei
unverändert. Ein weicher Limiter schützt die Akkordspur zusätzlich.

**Formanten**, **High-Cut** und **Pegel** haben je einen eigenen An/Aus-Schalter.
Klicke auf den Namen, um die jeweilige Kurve in einem eigenen Fenster zu bearbeiten.
Die Punkte bleiben beim Ausschalten erhalten. Die Kurven reichen von der tiefsten
Saite des Geigen-Presets bis E6, mit einem Anfasser je leerer Saite. Ein Klick setzt
einen Stützpunkt, Ziehen verschiebt ihn und ein Doppelklick löscht ihn. **Standard**
setzt nur die offene Kurve zurück. Eine rote Linie zeigt den gespielten Ton.

| Regler | Wirkung |
| --- | --- |
| **Formanten** | Bei 100 % bleibt die Korpusresonanz der Geige in den verschobenen Akkordstimmen erhalten. Bei 0 % wandert sie mit der Tonhöhe. Der Soloton bleibt unverändert. |
| **High-Cut** | Ein Tiefpass mit 12 dB pro Oktave begrenzt die Höhen im bearbeiteten Solo und in jeder verschobenen Akkordstimme je nach Tonhöhe. |
| **Pegel** | Gleicht Lautstärkeunterschiede zwischen den Saiten im bearbeiteten Solo und im Akkordkanal aus. Unter der Kurve steht ein Regler pro Saite. Die Kurve gehört zum Geigen-Preset und kann eingemessen werden. |
| **Drop-Voicing** | Bei Akkorden ab drei Tönen, ab A4 gespielt, klingt die oberste Audio-Stimme eine Oktave tiefer. Die MIDI-Akkorde bleiben unverändert. Bei Smart Voicing gilt die eigene Drop-2-Einstellung für beide Ausgaben. |
| **Ensemble-Entkopplung** | Bei 100 % kommt jede Stimme etwas später (Stimme 1 um 8 bis 12 ms, Stimme 2 um 16 bis 22 ms usw.) und ist langsam um ±4 bis 6 Cent verstimmt (0,2 bis 0,5 Hz). Das bricht den Kammfilter-Klang zwischen Geige und Stimmen auf. Bei 0 % kommen die Stimmen so früh wie möglich. |
| **Vibrato-Kopplung** | Wie stark die Stimmen dem eigenen Vibrato folgen. |
| **Tonhöhen-Glättung** | Beruhigt die Tonhöhenkorrektur der Akkordstimmen um bis zu 150 ms. Das Vibrato der Geige bleibt hörbar, die Intonation wird weiter korrigiert. Neue Töne, ein neuer Strich oder ein Sprung werden sofort übernommen. Die zusätzliche Glättung des Frequenzverhältnisses beträgt 5 bis 25 ms. Im Sound-Preset, auch per MIDI. |
| **Stereo-Panorama** | Verteilt die Stimmen links und rechts, Standard ±35 %; die Geige bleibt in der Mitte. |
| **Akkordpegel** | Regelt die Lautstärke der Audio-Akkordstimmen. |
| **Piezo-Schärfe mildern** | Dämpft obere Mitten bei 2,8–4,2 kHz um bis zu 9 dB und Höhen ab 6,5 kHz um bis zu 6 dB. Je heller Saite und Strich klingen, desto stärker wirkt der Filter. Die Erkennung bleibt unverändert. Ab Werk 65 %, bei 0 % aus. |
| **Präsenz tiefer Saiten** | Hebt die tiefen Saiten G, C, F und B♭ bei 1,8–2,8 kHz um bis zu 6 dB an. Ab Werk +2 dB. |
| **Saite und Lage** | Die Anzeige unten zeigt, welcher Saite und Lage der EQ folgt, etwa „D / 3. Lage“. Der Maushinweis erklärt, ob die Schätzung auf dem eingemessenen Klang oder der Tonhöhe und den letzten Tönen beruht. |
| **Alle Presets …** | Übernimmt nach Bestätigung die Formant- und High-Cut-Kurve sowie den Akkordpegel in alle Sound-Presets. |

Ohne Ensemble-Entkopplung kommen die Stimmen etwa eine halbe Schwingung des gespielten
Tons später als die Geige. Das sind unter 2 ms in hohen Lagen und 7 bis 12 ms auf der
tiefsten Saite. Der [Krächzfilter](#03-filter) steht zusammen mit der Rumpelsperre
unter **03 Filter**.

#### Hall und Crazy-Grains

Wähle unter **06 Effekte** auf einem der Plätze **02–05** den Effekt **Hall** oder
**Crazy-Grains**. Jeder Platz hat in der Übersicht einen Regler **Direkt / Effekt**
und vier kombinierbare Signalwege.

- **AS** bearbeitet Audio-Solo, **AA** die Audio-Akkorde.
- **MS** und **MA** schicken bei Crazy-Grains über MIDI zusätzliche Partikelnoten für Solo oder Akkorde.
  Beim Hall sendet der **Mix** den Hallanteil über CC 91. Der empfangende Synthesizer
  muss diesen Controller unterstützen. Verwende getrennte Kanäle, wenn nur eine der beiden
  Stimmen Hall bekommen soll. Im reinen MIDI-Betrieb sind die Audio-Regler grau. Halte den
  Mauszeiger darüber, um den Grund zu sehen.

Wähle rechts unter dem Effektnamen einen Werksklang. Probiere **Holzsaal** mit
kurzen Strichen. **Glasregen** verteilt helle Partikel im Panorama. **Polarlicht**
baut aus einem langen Ton eine bewegte Klangwolke auf. **Zeitspiegel** lässt die
Stimmen rückwärts anschwellen. Lass nach dem Strich etwas Platz für die Antwort.

Mit **Speichern** rechts legst du einen eigenen Klang für den ausgewählten Effekt an.
Das Menü **…** bietet Speichern unter, Umbenennen und Löschen. Ein Einzelpreset
übernimmt die Regler einschließlich Mix. Die gewählten Signalwege, der Schaltzustand
und die anderen Plätze bleiben erhalten. **Effekt-Preset** links oben speichert
dagegen die gesamte Kette der Plätze 02–05.

- **Diffuser Hall** bildet den Raum für Tonwechsel und Ausklang. **Dauer** regelt die
  Nachhallzeit von 0,5 bis 8 Sekunden. Ältere Presets laden ohne die früheren
  Nachklangschleifen und ohne verlängerte MIDI-Noten.
- **Mix** mischt den Hall zu den Stimmen. **Vorlauf** lässt dem Strich 0 bis 100 ms
  Vorsprung. **Dämpfung** nimmt Höhen aus der Hallfahne, **Tiefensperre** hält tiefe Frequenzen aus
  dem Raum. Mehr **Diffusion** verteilt die Reflexionen dichter. **Ducking** senkt den Hall
  während des Spiels ab.
- **Crazy-Grains** hat fünf Modi. **Microloop** wiederholt einen Ausschnitt rhythmisch.
  **Grains** erzeugt einzelne weich gefensterte Partikel. **Granular** streut sie als dichte
  Wolke. **Multidelay** kombiniert vier leicht verstimmte Wiederholungen. **Spiegel** spielt
  Ausschnitte rückwärts und legt eine wechselnde Oktave darüber.
- **Zeit** wählt die Länge der Ausschnitte oder die Verzögerung in Millisekunden. **Repeat**
  bestimmt Wiederholungen oder Rückkopplung, **Mix** den Anteil des Effekts.
- **Space** schickt die Partikel in einen diffusen Raum, auch ohne zusätzlichen Hall.
  30 % entspricht dem bisherigen Maximum. Alte Presets werden beim Laden umgerechnet.
  Probiere **Granular** mit 50 % und drehe langsam weiter auf. Die einzelnen Anschläge
  verschmelzen zu einer schwebenden, weicheren Stereo-Fläche.
- **Ducking** nimmt die Partikel beim Streichen zurück. In den Pausen schwellen sie
  wieder an, auch wenn du einen Akkord mit Freeze stehen lässt.
- **Bling-Bling** erhöht die Dichte, verändert die Abstände und verteilt Sprünge um Quinten
  und Oktaven im Panorama. Bei **Granular** und **Spiegel** wirkt die Bogendynamik mit.
  **Nur Oktaven** erhält alle Tonklassen, auch bei Auto-Scale. Für das Pedal lassen sich
  unter anderem Crazy-Grains, Mix, Space und Bling-Bling per MIDI zuweisen.

### Performance-Ansicht

Die Bühnenansicht öffnest du über das Nadelsymbol oben rechts, die Taste P oder einen
MIDI-Befehl. Sie zeigt den gespielten Ton, den klingenden Akkord und den externen
Akkord. Große Schalter steuern Erkennung, MIDI-Solo und MIDI-Akkorde, Audio-Harmonizer,
beide Varianten von „Solo + Akkorde“, Glissando-Sperre, Akkord-Freeze, Kopfgesten und
„Alle Noten aus“. Darunter stehen die CPU-Last von VioLogic (Tonhöhenerkennung, Audio-Harmonizer, Kamera und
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
  oder der Akkord-Mix. Die Hand am Geigenhals steht dabei für die Schnecke. Beim Einschalten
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
- **Schnecken-Geste (Chord Freeze)** – Eine schnelle Aufwärtsbewegung der Schnecke hält den
  Akkord, eine schnelle Abwärtsbewegung gibt ihn frei. Über der Grafik erscheint **CHORD FREEZE**.
  Solche Bewegungen werden aus dem XY-Pad herausgerechnet, langsame Bewegungen steuern weiter.
- **Bogenhand:** Die Kamera verfolgt die Bogenhand und erkennt den Richtungswechsel. Den
  Zeitpunkt bestimmt weiter der Ton: Die Kamera sieht einen Bogenwechsel etwa 0,1 s zu spät, um
  ihn selbst auszulösen; sie kündigt ihn an, und dann genügt ein leiser Einbruch im Ton (3 bis
  8 dB, „Neuanschlag ab“) statt der üblichen 9 dB, damit derselbe Ton neu angeschlagen wird. Ein
  Bogenwechsel ganz ohne Einbruch im Ton bleibt eine Note, und sehr kurze Striche (unter etwa
  0,3 s) werden selten rechtzeitig angekündigt. Gutes Licht und 30 Bilder pro Sekunde helfen.
- **Kopf-Gesten** – Nicken und Kopfschütteln können Akkorde, Freeze, Presets oder die Erkennung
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


### Externe Akkorde

Wähle unter **04 Tonart → Akkordquelle** den Eintrag **Externe Akkorde**. VioLogic richtet
die Begleitstimmen nach den Akkorden, die ein Keyboard über MIDI schickt. Auf dem Rechner
des Keyboarders muss VioLogic dafür nicht installiert sein.

**Verbinden.** Auf beiden Macs im Programm „Audio-MIDI-Setup“ das MIDI-Studio öffnen
(Fenster → MIDI-Studio einblenden), dort „Netzwerk“ doppelklicken, eine Session anlegen und
aktivieren und den anderen Mac verbinden. Auf der Bühne ein Netzwerkkabel nehmen, WLAN oder
Bluetooth nur zum Ausprobieren. Auf dem Mac des Keyboarders schickt MainStage die Keyboard-Spur
an diese Session. In VioLogic öffnet „…“ neben der Akkordquelle die Verbindungseinstellungen.

- **MIDI-Eingang:** die Session (oder ein anderes MIDI-Gerät). Alle Kanäle werden ausgewertet.
  Den eigenen Ausgang „VioLogic“ bietet die Liste nicht an.
- **Akkordbereich** – Nur Tasten unterhalb der Trenn-Note zählen, ab Werk C4
  (das mittlere C, in MainStage und Logic C3). So verändert die Melodie der rechten
  Hand den Akkord nicht. „Lernen“ übernimmt die nächste gedrückte Taste als Trenn-Note.
  Du kannst auch „Ganzes Keyboard“ wählen.
- **Akkord halten (Auto-Latch):** Nach dem Loslassen von Tasten und Pedal bleibt der letzte
  Akkord, bis ein neuer kommt.
- **Einrasten nach (Hybrid B):** wie lange ein Nicht-Akkordton klingen muss, bis die Stimmen
  einrasten (Standard 330 ms).
- Darunter, was gerade ankommt: die gehaltenen Tasten, der erkannte Akkord und seine Skala.
  „Akkord zurücksetzen“ vergisst alles, etwa nach einer abgerissenen Verbindung.

Ein Akkord besteht aus den gedrückten Tasten und den Noten, die das Sustain-Pedal (CC 64) hält.
Jeder Akkord bekommt sofort seine Skala, gewählt im Zusammenhang der letzten Akkorde: Am nach
C–F–G ist Moll in C-Dur, D7 als Zwischendominante bekommt seine eigene Skala. Bis der erste Akkord
kommt, gilt die eingestellte Tonart. Der Akkord steht neben „Akkordquelle“ und in der Grafik.
Fehlt der MIDI-Eingang, steht dort „kein MIDI“ oder „getrennt“, und die Statuszeile sagt es.

Für externe Akkorde bietet **05 Akkorde → Akkordmodus** vier Möglichkeiten.

| Modus | Die Stimmen … |
| --- | --- |
| **Pentatonik** | … liegen nur auf der zum Akkord passenden Pentatonik: offen, ohne Reibungstöne. |
| **Diatonisch** | … bleiben in der Skala des aktuellen Akkords. |
| **Hybrid A – beim Tonanfang** | … nehmen Akkordtöne, wenn der gespielte Ton ein Akkordton ist, sonst laufen sie in der Skala mit. Entschieden wird beim Tonanfang, ohne Verzögerung und ohne Umspringen im Ton. |
| **Hybrid B – Halteton rastet ein** | … wie bei A; ein länger gehaltener Nicht-Akkordton lässt sie nach etwa einer Drittelsekunde auf Akkordtöne springen. Schnelle Durchgangstöne bleiben in der Skala. |

Die Voicings und die Intervall-Matrix gelten weiter. Die Stimmen rasten auf den nächsten
passenden Ton ein, die Oktav-Voicings bleiben erhalten. „Nur Töne der Tonart“, „Nur
Pentatonik-Töne“ und „Ton halten“ folgen der Skala des aktuellen Akkords. Akkordquelle und
Akkordmodus gehören zum Preset. MIDI-Eingang, Trenn-Note und „Akkord halten“ sind Teil der
Keyboard-Einrichtung und gelten für alle Presets.

### Auto-Scale

Wähle unter **04 Tonart → Akkordquelle** den Eintrag **Auto-Scale**. VioLogic erkennt
die Tonart aus den letzten 8 bis 16 Tönen (**Analysefenster**). Lange und betonte Töne
zählen mehr, der Schlusston einer Phrase und lange Töne zeigen den Grundton. Erkannt
werden Dur, Moll, Dorisch, Mixolydisch, harmonisch und melodisch Moll. MIDI-Akkorde,
Audio-Harmonizer, „Nur Töne der Tonart“ und die Pentatonik folgen der erkannten Tonart.
Voicing und Akkordmodus bleiben, wie sie eingestellt sind.

Auto-Scale beginnt in der eingestellten Tonart und wechselt erst, wenn es sicher ist: mindestens 6
gehörte Töne, eine Sicherheit über der **Confidence-Schwelle**, zwei Bestätigungen und zwei Töne,
die in der bisherigen Tonart fehlen. Ein einzelnes Fis in C-Dur oder chromatische Durchgangstöne
wechseln also nichts, eine echte Modulation nach einigen Tönen schon. Gewechselt wird nur beim
Tonbeginn oder in einer Pause, nie mitten in einem Ton.

Neben „Akkordquelle“ steht die erkannte Tonart mit ihrer Sicherheit, etwa „D-Dur · 82 %“.
Ein Klick darauf hält sie fest (**Lock Scale**, dann „D-Dur · Lock“), ein zweiter Klick
gibt sie frei. Unter „…“ stellst du die Confidence-Schwelle (30–95 %, Standard 60 %)
und das Analysefenster (8–16 Töne, Standard 12) ein. Beide Werte gehören zum Sound-Preset.
Beim Preset-Wechsel bleibt eine festgehaltene Tonart nur erhalten, wenn auch das neue
Preset Auto-Scale mit derselben Start-Tonart nutzt. Per MIDI lassen sich „Akkordquelle
(Fest / Extern / Auto-Scale)“ und „Lock Scale (Auto-Scale)“ steuern.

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
- Der **Pegel je Saite** zum Ausgleich von Lautstärkeunterschieden geht ins Geigen-Preset.
- Die **Saitendaten** (2.4: Tonhöhe und Ausklingzeit jeder leeren Saite, Klang-Fingerabdruck der 1.
  und 3. Lage) gehen ins Geigen-Preset. Leersaiten-Dämpfung und Piezo-EQ richten sich danach; ein
  Geigen-Preset aus 2.3 gilt als nicht eingemessen, bis man neu einmisst. Gespeichert wird je
  Saite (B♭1 bis E5): Wird beim Einmessen einer Fünfsaiter die C-Saite übersprungen und die Geige
  danach als Viersaiter gespielt, hat jede Saite trotzdem ihre eigenen Werte.
- **Audio-Harmonizer** übernimmt Formantkurve, High-Cut und Akkordpegel ins aktuelle
  Preset. „Auf alle Presets anwenden“ überträgt sie auf alle Presets und berücksichtigt
  dabei die Zahl der Stimmen beim Pegel.
- **Normalmodus** stellt nur die vorhandenen Regler ein. **Profimodus** nimmt zusätzlich
  das Roh-Audio und die Messwerte auf und legt einen Diagnose-Ordner „VioLogic Einmessen …“
  auf dem Schreibtisch an. macOS fragt einmal nach dem Zugriff. Der Bericht hält fest, ob
  neue Werte genügen oder weitere Anpassungen nötig sind. Nach „Abbrechen“ wandert der
  Ordner in den Papierkorb, außer „Diagnose-Ordner behalten“ ist an.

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

- **Einstimmig.** VioLogic verfolgt eine Tonhöhe. Bei Doppelgriffen gewinnt meist der
  lautere Ton. Sind beide gleich laut, kann eine falsche, tiefere Note entstehen.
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
| Eine leere Saite klingt in den nächsten Ton hinein | Unter **03 Filter** die Leersaiten-Dämpfung einschalten. |
| Das Audio-Solo lässt sich nicht einschalten | Unter **05 Akkorde** für Audio **Nur Akkorde** wählen und in der Matrix **Audio Solo** einschalten. |
| Ein Fehler soll untersucht werden | Gleich danach „Diagnose speichern …“ unten im Fenster drücken und den Ordner weitergeben, siehe [Diagnose-Aufnahme](#diagnose-aufnahme). |
| Zu träge | Werks-Preset „Lowest Latenz“ wählen. Unten im Fenster steht die Puffergröße: 64 oder 128 Samples sind gut, 512 kosten etwa 10 ms. Im Audio-Harmonizer kommen die Stimmen mit Ensemble-Entkopplung bewusst 8 bis 22 ms später; für die kürzeste Verzögerung auf 0 % stellen. |
| Instrument klingt verstimmt oder springt | Pitch-Bend-Bereich in App und Instrument angleichen. |
| Instrument bleibt leise | „Dynamik“ auf „Nur Anschlag“ stellen oder „Alle Noten aus“ drücken, das setzt Expression zurück. |
| MainStage sieht den MIDI-Ausgang nicht | VioLogic vor MainStage starten. Nach dem Update auf 2.0 heißt der Ausgang „VioLogic“: in MainStage neu zuordnen. |
| Eine neue Version macht Ärger | Unter **Einstellungen → Version** die vorige Version wählen. |
| Externe Akkorde folgen der Start-Tonart | Unter **04 Tonart → Akkordquelle → …** den MIDI-Eingang wählen. Bei „getrennt“ die Netzwerk-MIDI-Session im Audio-MIDI-Setup wieder verbinden. Kommen Tasten an, aber kein Akkord, Trenn-Note prüfen oder „Ganzes Keyboard“ wählen. |
| Audio-Akkorde bleiben stumm | In der Matrix **Audio Akkorde** und in **06 Effekte** auf Platz 01 den Harmonizer sowie **AA** einschalten. Mischwert und Akkordpegel prüfen. Unter **Einstellungen → Audio** das Ausgabegerät und die zugeordneten Kanäle kontrollieren. Die Statuszeile meldet fehlende Geräte. |
| Die Erkennungswerte ändern sich beim Preset-Wechsel nicht | Sie gehören zum Geigen-Preset unter **01 Eingang** und bleiben beim Wechsel des Sound-Presets erhalten. |
| Alte Erkennungswerte aus 2.0 fehlen | „…“ neben dem Geigen-Preset öffnen und „Werte aus Version 2.0.0 übernehmen“ wählen. |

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

Die Tabelle zeigt, welche Programmteile du für eine Änderung brauchst.

| Vorhaben | Wo |
| --- | --- |
| Name, Farben, Logo ändern | `app/Brand.h`, `app/Brand.cpp`, `assets/Emblem.png` (Anzeigename für macOS zusätzlich `VIOLINMIDI_DISPLAY_NAME` in `app/CMakeLists.txt`) |
| Aussehen aller Standard-Bedienelemente | `app/Theme.cpp`; Schalter mit grün/rot: `setSwitchStyle()` in `app/Theme.h` |
| Start-Animation, „Über VioLogic“ | `app/SplashOverlay.cpp`, `app/AboutPanel.cpp` |
| Neue Einstellung, die gespeichert wird | Die Tabelle in `core/SettingsText.cpp` bestimmt die Schlüssel für Einstellungen, Presets und Diagnose. Der Geltungsbereich (`Scope`) unterscheidet Sound-Preset (`preset`), Geigen-Preset (`profile`, dazu `core/Profiles.h`) und Verkabelung (`wiring`). |
| Kamera: was die Körperpunkte bedeuten | `app/CameraLogic.cpp` (Schnecken-Pad und Gesten, ohne JUCE, getestet in `tests/test_camera.h`); das Bild und die Punkte kommen aus `app/CameraTracker_mac.mm`, das Fadenkreuz ist `app/PadHud.cpp` |
| Klang der Audio-Akkorde | `core/Harmonizer.cpp` und `core/Curve.h`, Regler und Editoren in `app/AudioPanel.cpp` und `app/CurveEditor.cpp`. Zum Testen ohne App dient `violinmidi_harmonize`. |
| Effektkette und Effekt-Presets | `app/RackPanel.cpp`, `app/FxPresets.cpp`, `core/EffectRack.cpp` und `core/FxParameters.cpp` |
| Smart Voicing | `core/SmartVoicing.h`, `core/OutputStage.cpp`, `app/VoicingPanel.cpp`, `tests/test_smart26.h` |
| Voicings, Diatonisch/Chromatisch | `core/Scale.h` (Voicings als Abstände, getestet in `tests/test_v2.h`) |
| Neues Bedienelement im Fenster | `app/MainComponent.cpp` und `app/Studio.cpp` für die sechs Bereiche, `app/TrackingPanel.cpp` für Filter und Latenz, `app/FreezeBadge.cpp` für die Matrix. `ViolinMIDI --layout-check` prüft die Fenstergrößen. |
| Regler per MIDI steuerbar machen | ein Eintrag in `app/Params.cpp`; er erscheint von selbst in der Mapping-Tabelle |
| Neue Live-Anzeige | `app/Widgets.cpp`, gefüttert aus `MainComponent::timerCallback()` |
| Andere Erkennung | `core/PitchDetector.cpp`, `core/NoteTracker.cpp` (ohne JUCE, Tests in `tests/`) |
| Was aus den erkannten Noten gesendet wird (Tonart, Akkorde, Freeze, MPE) | `core/OutputStage.cpp`, `core/Engine.cpp`, `core/ChordFreeze.h` und `core/SoloFreeze.h` |
| Akkorderkennung, Skalen und Modi für externe Akkorde | `core/Chord.cpp` und `core/ChordTracker.cpp` (Tests `tests/test_chord.h`, `tests/test_chordstage.h`). Der MIDI-Eingang `app/ChordInput.cpp`, das Fenster `app/ChordPanel.cpp` |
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
  Tonart“. Wer mit externen Akkorden spielt, speichert seine Presets einmal neu.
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
