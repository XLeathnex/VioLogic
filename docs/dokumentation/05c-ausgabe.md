## Ausgabestufe: `OutputStage` {#outputstage}

Der NoteTracker erkennt die gespielte Note. Die Ausgabestufe (`core/OutputStage.h/.cpp`,
`core/MidiEffects.h` und `core/MpeOutput.cpp`) wendet Tonartfilter an, bildet Akkorde,
hält Stimmen und verteilt die MIDI-Ereignisse auf die gewählten Kanäle. Sie arbeitet
im Audiothread mit vorbereiteten Puffern und ohne Sperren.

Ihr Kopfkommentar ist eine **nummerierte Spezifikation (R0–R12)**, auf die die Tests verweisen
(`tests/test_stage*.h`). Wer die Ausgabestufe ändert, ändert zuerst die Regel im Kommentar und
dann den Code und die Tests. Die folgenden Abschnitte fassen die Regeln zusammen; der Wortlaut im
Kopf von `OutputStage.h` ist maßgeblich.

**Eingabe** sind die Ereignisse des Trackers eines Hops, alle auf `midiChannel`: ein Legato-Wechsel
kommt als „Bend, [Controller], Note-on neu, Note-off alt“, eine frische Note als „Bend,
[Controller], Note-on“. Die Controller 1, 2 und 11 tragen die Bogenlautstärke.

### R0: Durchreichen

Sind Tonart-Filter, Pentatonik-Filter, Harmonie, MPE und beide Freezes aus, ist die Ausgabe gleich
der Eingabe, Byte für Byte und in derselben Reihenfolge. Diese Regel ist der Anker aller
Regressionstests: Was der Tracker richtig macht, darf die Stufe nicht verändern.

### R1–R3: Tonart-Filter, „Ton halten“, Hineingleiten

- **R1 – Filter:** Mit „Nur Töne der Tonart“ (`keyFilter`) ist eine Note erlaubt, wenn ihre
  Tonklasse in `scale::mask(keyRoot, scaleMode, pentatonic)` liegt; mit „Nur Pentatonik-Töne“
  (`pentaFilter`, 2.1) in der Pentatonik der Tonart (gewinnt über `keyFilter`); mit externen
  Akkorden in der Akkord-Skala (R9a). Ein nicht erlaubter Note-on wird nicht gesendet; die bis dahin
  klingende Note endet sofort – außer „Ton halten“ (`pentaSustain`) ist an: Dann bleibt sie stehen
  („gehalten“), auch über den Note-off des Trackers hinweg, solange der Pegel über der Out-Schwelle
  ist. Eine gehaltene Note endet mit der nächsten erlaubten Note, unter der Out-Schwelle oder bei
  einer Einstellungsänderung (R5). Nie ein Note-off für eine nicht klingende Note, nie ein doppelter
  Note-on (R1e).
- **R2 – Bend bei gehaltenen Noten:** Eine gehaltene Note wird nicht gebogen; der Bend geht auf die
  Mitte und die Bends des Trackers werden zurückgehalten, bis das Halten endet.
- **R3 – Hineingleiten:** Hat der Tracker eine Note, die nicht gesendet wurde (R1b), wird ihre
  Tonhöhe (Note + Bend) beobachtet. Bleibt sie 30 ms innerhalb 0,30 Halbtönen einer erlaubten Note,
  startet diese, mit der Anschlagstärke des zurückgehaltenen Note-on und auf die exakte Tonhöhe
  gebogen. Ein Spieler, der von einem fremden Ton in die Tonart rutscht, wird also eingefangen.

::: warum
**Warum filtern statt korrigieren?** Ein Tonart-Filter, der falsche Töne auf den nächsten
Skalenton *verschiebt*, würde aus einer Intonationsschwäche einen hörbar falschen Ton machen. Der
Filter von VioLogic sendet einen fremden Ton gar nicht oder hält den letzten erlaubten (mit „Ton
halten“). Gedacht ist das für Pads und Bässe, bei denen ein Durchgangston stört, nicht für die
Solostimme. Die Skalen sind seit 1.3 dieselben wie die der Harmonie (`core/Scale.h`).
:::

### Skalen und Voicings (`core/Scale.h`)

`Scale.h` ist eine reine Header-Datei mit Tabellen. Die **Indizes sind Dateiformat**: Sie stehen in
`Settings::scaleMode` und `Settings::voicing` und damit in jedem Preset. Neue Skalen und Voicings
kommen deshalb immer ans Ende.

| Index | Skala | Index | Skala |
|---|---|---|---|
| 0 | Dur (ionisch) | 7 | harmonisch Moll |
| 1 | dorisch | 8 | melodisch Moll |
| 2 | phrygisch | 9 | phrygisch-dominant |
| 3 | lydisch | 10 | Dur-Pentatonik (harmonisiert als Dur) |
| 4 | mixolydisch | 11 | Moll-Pentatonik (harmonisiert als natürliches Moll) |
| 5 | natürliches Moll (äolisch) | 12 | Blues (harmonisiert als natürliches Moll) |
| 6 | lokrisch | | |

Jede Skala hat eine „Eltern“-Skala mit sieben Tönen, in der die Harmonie-Stufen gezählt werden,
und eine Angabe, ob „Pentatonik“ die Dur- oder die Moll-Pentatonik ihrer Familie meint.

**Voicings** sind seit 2.0 Mengen von Abständen zum gespielten Ton, −24 bis +24 Halbtöne, als Bits
einer 64-Bit-Maske (Bit = Halbtöne + 24, `kMaskOffset`). Die 12 voreingestellten Voicings sind nur
Startpunkte: enger Dreiklang 1-3-5, Septakkord 1-3-5-7, offen 1-5-10, Power 1-5-8, Quarten 1-4-7,
Duett in Terzen, Duett in Sexten, Oktave darunter, zwei Oktaven darunter, Oktave darunter und
darüber, Oktave darüber, zwei Oktaven darüber; Index 12 ist das freie Voicing („Total Free
Voicing“, `kFreeVoicing`). In der Voicing-Matrix (unter dem Voicing-Menü) lassen sich jedem Voicing
Stimmen hinzufügen oder wegnehmen (`voicingEdited`, `voicingVoices`, Anzeige „FV“); das freie
Voicing hat seine eigene Maske (`freeVoicing`). Seit 2.3 kann man eigene Voicings unter einem Namen
speichern (App-weit, `AppSettings::ownVoicingsJson`). Höchstens 10 Stimmen (`kMaxVoices`).

**Diatonisch oder chromatisch** (`HarmonyMode`): Chromatisch spielt die Abstände, wie sie sind.
Diatonisch liest jeden Abstand als Stufe der Skala – kleine oder große Terz als „die Terz“, Quinte
als „die Quinte“ (`kStepOfSemitone`) – und zählt diese Stufe in der Tonart. Dieselbe Vorlage gibt
so Dur-, Moll- oder verminderte Akkorde, je nachdem, was die Stufe verlangt. Ein gespielter Ton
außerhalb der Skala hat keine Stufe und bekommt die Vorlage chromatisch.

::: warum
**Warum Masken statt Listen?** Eine 64-Bit-Maske ist ein Wert: Sie lässt sich kopieren,
vergleichen („klingen schon genau diese Stimmen?“, R5b) und speichern, ohne Allokation und ohne
Reihenfolgeprobleme. Doppelte Stimmen sind ausgeschlossen. Der Bereich ±24 Halbtöne (49 Zellen)
passt in 64 Bit.
:::

### R4: Harmonie

Mit „Harmonie“ (`triad`) erklingen die Stimmen des Voicings auf `triadChannel` (Voreinstellung 2),
mit der Anschlagstärke der Hauptnote:

- **R4a – Grundton nach Tonhöhe:** Der Grundton ist der Halbton, der der *klingenden* Tonhöhe
  (Note + Bend) am nächsten liegt, nicht die Notennummer. Eine Note, die einen Ganzton hochgezogen
  wird, wird als der Ton harmonisiert, der sie geworden ist. So wird ein Akkord nie in einen fremden
  gebogen.
- **R4b – Start** mit jedem Note-on der Hauptstimme, sofort danach.
- **R4c – Wechsel:** Solange die Tonhöhe innerhalb 0,65 Halbtönen des Grundtons bleibt, bleibt er.
  Liegt sie 30 ms lang näher an einem anderen Halbton, werden die Stimmen getauscht: alte Noten aus,
  Bend für den neuen Grundton, neue Noten an, alles am selben Sample.
- **R4d – Ende** am selben Sample wie die Hauptnote.
- **R4e – Kein Bend auf dem Harmonie-Kanal (2.2):** Die Stimmen sind feste Halbtöne, auch bei
  „Stufenlos“. Dynamik-Controller der Hauptstimme werden auf dem Harmonie-Kanal wiederholt.
- **R4f – Gemeinsamer Kanal:** Ist `triadChannel == midiChannel`, wird die Hauptnote nicht
  verdoppelt und bei Legato endet die alte Hauptnote vor der neuen.
- **R4g – Glissando-Sperre (2.2, `glissLock`):** Während eines Rutschers seit dem letzten Anschlag
  (erkannt vom `GlissDetector`, Regeln G1–G4 in `core/GlissDetector.h`: Kreuzung 0,5 Halbtöne,
  Bewegung 0,5, Zittern 0,1, Schritt 0,3, Ruhe 0,3, Fenster 80 ms, Ruhezeit 40 ms) bleibt die
  Harmonie auf ihren Noten: kein Tausch, und ein Legato-Wechsel der Hauptstimme startet sie nicht
  neu. Ein Fingerschritt beendet das Halten; ein neuer Anschlag startet die Harmonie wie immer.
- **R4h und R4k · Akkordkanäle** · Unter **05 Akkorde** lässt sich für Audio und MIDI
  getrennt zwischen **Solo + Akkorde** und **Nur Akkorde** wählen. Bei Audio bestimmt
  `audioChordsWithSolo`, ob die gespielte Note dazugehört. Ist sie enthalten, sperrt
  die Engine den separaten Soloausgang zum Phasenschutz. Für MIDI entscheidet
  `rootInHarmony`. Auf einem gemeinsamen MIDI-Kanal erklingt die gespielte Note einmal.

Der **MIDI-Akkord-Offset** (`harmonyOffset`, −0,5 bis 0, R4i) multipliziert die
Anschlagstärke der Begleitstimmen mit 1 + Offset. Der **Audio-Akkord-Offset**
(`audioChordsOffset`) senkt im Modus **Solo + Akkorde** deren Audiopegel ab.
Bei **Nur Akkorde** bleibt der Audiowert gespeichert und wirkt erst nach dem
Zurückschalten. Die gespielte Note behält ihren Pegel.
Änderungen wirken auf laufende Dynamik-Controller, wenn der Kanal für Begleitstimmen
reserviert ist. In der Lower Zone gilt die Absenkung auch für Channel Pressure. Teilen sich
Begleitstimmen und Grundton einen Kanal, greift die Absenkung über die Anschlagstärke beim
nächsten Note-on. So bleibt der Grundton unverändert, auch bei festem Anschlag.

### R5: Einstellungsänderungen

Jede Änderung wird gegen den vorigen Aufruf verglichen und so umgesetzt, dass kein Ton hängen bleibt
und kein unnötiger Ton neu angeschlagen wird: Ändern sich Tonart oder Filter, endet eine gehaltene
Note sofort, eine nicht mehr erlaubte klingende Note auch (mit ihrer Harmonie), eine erlaubte klingt
weiter und ihre Harmonie wird getauscht, falls nötig. Ändern sich Voicing oder Harmonie-Kanal, wird
geprüft, ob die neuen Einstellungen *genau die klingenden Stimmen* verlangen – dann passiert nichts.
Verlässt die Harmonie einen Kanal, werden dort Bend und Controller in die Ruhestellung gebracht.
Seit 2.4 gilt für einen Tonartwechsel durch Auto-Scale, der mit einem Notenbeginn zusammenfällt,
zusätzlich R5e (Kapitel 8.4).

### R6 und R12 · MPE

Bei **MPE alt** (R6, Presets bis 2.5) nimmt die Hauptstimme für jeden Note-on den nächsten
freien der Member-Kanäle 2 bis 16 (belegte – die vorige Note bis zu ihrem Note-off, eine
eingefrorene Note, der Harmonie-Kanal – werden übersprungen). Bend, Dynamik und – mit demselben
Wert – Channel Pressure gehen an den Kanal der Note. Bei Legato behält die alte Note ihre Tonhöhe bis
zu ihrem Note-off; das ist der eigentliche Gewinn von MPE: Ein Glissando verstimmt den Ausklang der
alten Note nicht. Beim Einschalten wird die Zone auf Kanal 1 angekündigt (RPN 6: CC101 = 0,
CC100 = 6, CC6 = 15), beim Ausschalten CC6 = 0. Der Bend-Bereich ist mit MPE immer 48 Halbtöne.

Bei **MPE** und **MPE + Y** (R12, ab 2.6) bekommt auch jede Harmoniestimme einen eigenen
Kanal. Die `OutputStage` trennt intern Melodie und Harmonie. Nach den beiden MIDI-Schaltern
verteilt `MpeOutput` die hörbaren Noten reihum auf die freien Kanäle 2 bis 16. Kanal 1 meldet
die Lower Zone mit 15 Mitgliedern an (RPN 6). Alle Mitglieder erhalten ±48 Halbtöne (RPN 0).
Zu jeder Note speichert VioLogic den Kanal bis zum Note-off. Sind alle 15 belegt, endet
zuerst das älteste MIDI-Partikel, andernfalls die älteste aktive Note. Ein Partikel
kann keine gespielte Note verdrängen.

Die Melodie bekommt 14-Bit-Pitch-Bend. Für die Harmonie bleibt der Bend in der Mitte.
Der RMS-Pegel zwischen −54 und −12 dBFS steuert den Druck pro Kanal (Channel Pressure),
auch bei fester Anschlagstärke. **MPE + Y** berechnet zusätzlich den spektralen Schwerpunkt
aus 512 Samples des gefilterten Eingangs und sendet ihn als CC 74 (0 bis 5 kHz).
Eingefrorene Stimmen behalten ihren Ausdruck. Ein Wechsel zwischen Lower Zone und festem
Harmonie-Kanal beendet zuvor alle klingenden Noten, einschließlich der eingefrorenen.

### R7: Freeze

Die Matrix in 3.1 steuert Solo (`freezeSolo`) und Akkorde (`freezeHarmony`) unabhängig.
Jede Spalte hat ihren eigenen Modus und ihre eigene Mute-Toleranz. Das Sound-Preset
speichert die Auswahl und die Zeitwerte. Die gehaltenen Noten und die Zähler für
einzelne Tastendrücke bleiben auf die laufende Sitzung beschränkt.

- **Hold** übernimmt die klingenden Noten oder wartet in einer Pause auf den nächsten
  Ton. Ein weiterer Druck gibt die gehaltenen Stimmen frei. Spielst du gerade, folgt
  die Ausgabe wieder dem erkannten Ton. Ist er mit dem gehaltenen identisch, klingt
  er ohne neuen Anschlag weiter.
- **Step für Akkorde (R7f/g)** erhöht bei jedem Druck `freezeHarmonyStep`. Die
  Ausgabestufe wertet zuerst die Notenereignisse des aktuellen Analyseschritts aus.
  Falls ein Akkord erklingt, übernimmt sie ihn sofort. Ansonsten darf der bisherige
  Akkord bis zum Ablauf von `freezeGraceMs` weiterklingen.
- **Step für Solo (R7h)** wertet `freezeSoloStep` und `freezeSoloGraceMs` nach
  demselben Prinzip für die gespielte Note aus. Beide Fristen laufen unabhängig
  voneinander. Die Vorgabe ist jeweils 100 ms. Der Bereich reicht von 0 bis 300 ms.
  Sobald eine Frist ohne neuen Ton abläuft, sendet die zugehörige Spur die
  ausstehenden Note-offs. Der nächste Ton ist frei.
- Während eine Spur eingefroren ist, verfolgt die Erkennung das Spiel weiter.
  `core/ChordFreeze.h` verarbeitet den Druck per Taste, Pedal oder Kopfnicken.
  Für den Fußtaster auf CC 25 löst ausschließlich 127 aus. Erst 0 lässt einen
  neuen Druck zu. Jede Spalte wertet die Flanken ihres Tasters getrennt aus.

Der Audio-Harmonizer spielt die gehaltenen Akkordstimmen aus einer Schleife weiter
(Kapitel 5.6). Ein vor der Note vorgemerkter Akkord braucht 0,25 s Vorlauf
(`Engine::kFreezeLeadInSec`), damit die Schleife einen eingeschwungenen Ton hat.

`core/SoloFreeze.h` hält den Ton im Audioweg **Solo Wet** vor den weiteren Effekten
fest. Der Ringspeicher umfasst bis zu 180 ms derselben Note. Eine neue Note bekommt
120 ms Vorlauf, bei kürzeren Noten genügt das verfügbare Material. Für den Übergang
sucht die Engine zwei möglichst ähnliche Signalabschnitte und überblendet sie.
Die Übernahme einer Schleife, ihr Austausch und die Rückkehr zum Live-Signal haben
jeweils eine Überblendung von 18 ms. **Solo Dry** liefert weiter das Live-Signal.

### R8 · MIDI-Effekte ab 2.7

Nach den MIDI-Ausgabeschaltern verarbeitet `MidiEffects` die tatsächlich gesendeten Noten.
Für jedes Preset lassen sich Solo und Harmonien einzeln oder zusammen auswählen. Der Hall-Mix
steuert CC 91 (0–127). Für getrennten Hall müssen die Stimmen eigene Kanäle haben. Wenn
ein gemeinsamer Kanal nur für eine der beiden Spuren Hall erhalten soll, bleibt CC 91 aus.
Der Klangerzeuger muss den Controller unterstützen.

Crazy-Grains erzeugt aus den gespielten Noten bis zu acht gleichzeitige kurze MIDI-Noten.
Mit Oktavbindung bleibt die Tonklasse erhalten. Ohne sie können im Granular- und Spiegelmodus
Quinten hinzukommen. Zeit, Modus und Aktivität beeinflussen die Folge, Mix und Ducking die
Anschlagstärke. Wiederholungen verklingen nach spätestens sechs weiteren Partikeln pro Spur.
Bei einem Konflikt auf demselben Kanal und Ton endet zuerst das Partikel. Das Abschalten
einer Spur und „Alle Noten aus“ beenden auch ihre Partikel. Die Quellnoten selbst enden
ohne zusätzliche Verzögerung.

### R9: Externe Chords

Siehe den folgenden Abschnitt.

Die frühere Regel R10 für einen zweiten gleichzeitig gespielten Ton ist seit
3.1 entfallen. Die übrigen Regeln behalten ihre Nummern.

### R11 · Smart Voicing

Bei fester Tonart und Auto-Scale kann `smartVoicing` die Intervall-Matrix ersetzen.
`core/SmartVoicing.h` bestimmt die Stimmen einmal für MIDI und Audio. Externe Akkorde
verwenden weiter das gewählte Matrix-Voicing. Beim Zurückschalten gilt die
gespeicherte Smart-Auswahl wieder.

**Akkord und Melodierolle (R11a)**

Wähle Dreiklang (1, 3, 5) oder Powerchord (1, 5). Der Powerchord verwendet immer die reine
Quinte, auch auf Stufen mit verminderter Quinte. Die Geige kann den Grundton, die Terz,
die Quinte oder die Oberstimme spielen. Beim Powerchord ist die Terz gesperrt.
„Automatisch“ prüft zuerst, ob der Melodieton zur vorherigen Harmonie passt, und bevorzugt
sonst Tonika, Subdominante und Dominante. Die Skala liefert die Tonstufen.

**Stimmführung und Dynamik (R11b/c)**

Die Stimmführung minimiert die Summe der Wege in Halbtönen. Ändert sich die Stimmenzahl,
zählt die günstigste Zuordnung der verbleibenden Stimmen. Drop-2 senkt die zweithöchste
Stimme um eine Oktave, sofern die Melodierolle, die Bassvorgabe und das Register dies zulassen.
Das zusätzliche Drop-Voicing des Audio-Harmonizers entfällt.

Mit „Dynamik für 7 und 9“ ist zusätzlich der Eingangspegel entscheidend. Ab der eingestellten
RMS-Schwelle (−60 bis 0 dBFS, anfangs −24 dBFS) dürfen passende Septimen und Nonen dazukommen.
Erst 3 dB unter dieser Schwelle fallen sie wieder weg. Gemeinsame Stimmen klingen weiter.
Eingefrorene Akkorde ändern sich erst bei Freigabe oder dem nächsten Step.

**Freigaben und Klangfarbe (R11d)**

Die fünf Schalter erlauben Erweiterungen einzeln oder in Kombination. Bei jedem Anschlag
prüft die App die aktuelle Tonart, die vorherige Harmonie und die letzten Melodieschritte.
Ohne passende Freigabe erklingt der Dreiklang. Ein 2.6-Preset mit einem gewählten Septakkord
erlaubt künftig die Septime. Das gilt entsprechend für die anderen vier Erweiterungen.

- **7** passt besonders zur Dominante, zu Mollstufen, zu Durchgängen und beim Ansteuern
  der Sexte oder Septime.
- **add9** erlaubt die None ohne Septime, **7/9** beide zusammen. Eine ruhige Tonika oder
  Subdominante begünstigt add9. Zwischen None und Terz vermeidet die App Halbtonreibungen.
- **sus2** und **sus4** ersetzen die Terz für einen vorbereiteten Vorhalt. Mit „Automatisch“
  kann beispielsweise D nach C als Sekundvorhalt über C stehen. Das folgende E löst ihn auf.
  Selbst bei Tonwiederholung endet der Vorhalt am nächsten Anschlag.

| Klangfarbe | Wirkung |
|---|---|
| 0 % · Geradeaus | Dreiklang oder Powerchord |
| 33 % · Dezent | gelegentliche Vorhalte oder add9 |
| 66 % · Ausgewogen | passende Erweiterungen nach Stufe und Melodie, Voreinstellung |
| 100 % · Jazzig | auch spannungsreichere Septimen und Nonen |

Die Klangfarbe beeinflusst die musikalischen Auswahlkriterien. Ein höherer Wert lockert sie.
Der Powerchord bleibt zweistimmig.

**Register und Bass (R11e)**

„Tiefster Harmonieton“ und „Höchster Harmonieton“ begrenzen die Harmoniestimmen in MIDI und
Audio. Die Anzeige nennt jeweils Ton und MIDI-Nummer. Stimmen außerhalb der Grenzen werden
oktavweise versetzt, der Soloton bleibt unverändert. „Grundton im Bass“ hält den
Akkordgrundton unter den übrigen Stimmen. Ein zu enger Bereich kann Stimmen ausschließen.
Die Grenzen gelten zusätzlich zum Arbeitsbereich des Audio-Harmonizers von knapp vier Oktaven
in jede Richtung. Alle Einstellungen gehören ins Sound-Preset.

## Externe Chords {#externe-chords}

Seit 2.1 kann die Harmonie statt einer festen Tonart den Akkorden eines MIDI-Keyboards folgen
(`harmonySource = ExternalChords`), typischerweise vom Rechner des Keyboarders über Network MIDI.
Drei Teile arbeiten zusammen:

1. **`ChordInput`** (app): hört auf den gewählten MIDI-Eingang und legt jede Nachricht lock-frei in
   die Queue des `AudioHost`.
2. **`ChordTracker`** (`core/ChordTracker.h/.cpp`): folgt dem Keyboard im Audio-Thread – gehaltene
   Tasten (gedrückt oder vom Haltepedal CC64 ≥ 64 gehalten, auf allen Kanälen), der Akkordbereich
   (Tasten unter der Trenn-Note `chordSplit`, Voreinstellung C4, oder das ganze Keyboard), wann ein
   Anschlag vollständig ist, das automatische Halten (`chordLatch`) und der Tonart-Kontext. Seine
   Ausgabe ist pro Hop ein `chord::Context`.
3. **`chord::`** (`core/Chord.h/.cpp`): reine Funktionen und Tabellen – welcher Akkord eine Menge
   Tasten ist, welche Skala er im Kontext bekommt, seine Pentatonik, die Stimmen eines Voicings über
   ihm und die Namen für die Anzeige.

### Sammeln: wann ist ein Akkord angeschlagen?

Ein Anschlag ist vollständig, wenn 12 ms keine Taste mehr kam (`kQuietSec`) oder 35 ms nach seiner
ersten Taste (`kMaxGatherSec`). Losgelassene Tasten werden nach 40 ms erneut betrachtet
(`kShrinkSec`). So wird ein gebrochen angeschlagener Akkord ein Akkord, und zwischendurch blitzt kein
falscher auf. Eine Harmonie, die beginnen würde, während gerade Tasten angeschlagen werden, wartet
höchstens 35 ms auf diesen Akkord (R9e); die Hauptnote wird nie verzögert.

### Erkennen

Erkannt wird nur beim Abschluss eines Anschlags, nie pro Hop. Tonklassen sind 12-Bit-Masken. Jede
der 18 Akkordqualitäten hat Pflichttöne, optionale Töne (die Quinte) und Spannungen; Kandidaten werden
nach Übereinstimmung bewertet. Drei oder mehr Tonklassen brauchen 4 Punkte (`kMinScore`), zwei
Tonklassen 5 (`kMinScoreDyad`). Der tiefste gehaltene Ton wird als Bass gemerkt (Umkehrung,
Slash-Akkord).

### Akkord-Skala und Tonart-Kontext

Ein Akkord allein bestimmt keine Skala: Ein C-Dur-Akkord ist in C-Dur die I. Stufe (Skala
ionisch), in G-Dur die IV. (lydisch, mit Fis) und in F-Dur die V. (mixolydisch, mit B).
Der ChordTracker führt deshalb einen **Tonart-Kontext**: Für jede der 12 diatonischen Sammlungen
einen Punktestand, der mit jedem Anschlag um den Faktor 0,8 abklingt (`kDecay`); die Start-Tonart
hat einen Vorsprung von 3 Punkten (`kSeedScore`), und eine andere Sammlung übernimmt erst mit einem
Vorsprung von 25 % (`kSwitchMargin = 1.25`). Aus Akkord und Kontext wird eine von 21 Akkord-Skalen
gewählt (sieben Töne über einem Grundton) und ihre Pentatonik (3 bis 5 Töne).

### Wie die Stimmen entstehen: Chord-Modi

| `ChordMode` | Anzeige | Stimmen |
|---|---|---|
| `Pentatonic` | „Nur Pentatonik“ | Die Stimmen rasten auf die Pentatonik des Akkords ein. |
| `Diatonic` | „Diatonisch“ | Die Stimmen werden in der Akkord-Skala gezählt (wie bei fester Tonart). |
| `HybridA` | „Hybrid A“ (Voreinstellung) | Ist der gespielte Ton ein Akkordton, kommen die Stimmen aus den Akkordtönen; sonst diatonisch. Entschieden beim Start der Harmonie. |
| `HybridB` | „Hybrid B“ | Wie A; ein Nicht-Akkordton, der `hybridLockMs` (330 ms, 150–1000) bleibt, rastet einmal auf Akkordtöne um. |

**Neuer Akkord während einer Note (R9c/d):** Eine gestrichene Note klingt weiter, erlaubt oder nicht
(der Filter entscheidet nur an Notenanfängen). Die Harmonie wird **umgestimmt**: nur was sich
ändert – Note-offs der gehenden Stimmen, Note-ons der neuen, gleiche Stimmen klingen unberührt
weiter. Im Audio-Harmonizer gleiten die Stimmen dabei an ihren Platz (`Frame::revoice`).

::: warum
**Warum Hybrid A als Voreinstellung?** Spielt die Geige einen Akkordton, klingt eine Harmonie aus
Akkordtönen am vollsten und passt immer zum Keyboard. Spielt sie einen Durchgangston, würden
Akkordtöne darunter Reibungen erzeugen; dann ist die diatonische Harmonie in der Akkord-Skala
besser. Die Entscheidung fällt beim Start der Harmonie und nicht pro Hop, damit Stimmen bei
Vibrato oder Intonationsschwankungen nicht hin- und herspringen.
:::

**Anzeige:** Der Akkord, die Akkord-Skala, die Tonart des Kontexts und die gehaltenen Tasten stehen
in `Engine::Meter` (`chordRoot`, `chordQuality`, `chordBass`, `chordScaleRoot`, `chordScaleType`,
`keyTonic`, `chordKeys[4]`) und werden auch bei ausgeschalteter Erkennung aktualisiert.
