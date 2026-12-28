## Ausgabestufe: `OutputStage` {#outputstage}

Der NoteTracker entscheidet, *was die Geige spielt*. Die Ausgabestufe (`core/OutputStage.h/.cpp`,
knapp 2300 Zeilen mit Kopf) entscheidet, *was davon gesendet wird*: Tonart-Filter, „Ton halten“, die
Harmoniestimmen auf einem zweiten Kanal, externe Akkorde, Freeze, MPE, Nachklingen und der zweite
Ton von Double-String. Sie ist echtzeitsicher: feste Zustandsgrößen, keine Allokation, keine Locks.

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
- **R4h – Reduktion:** Ohne „Grundton in Harmonien“ (`rootInHarmony`) fällt die unverschobene
  Stimme weg; mit Double-String bleiben nur die Oktavstimmen und die unverschobene.

Der **Harmonie-Offset** (`harmonyOffset`, −0,5 … 0, R4i) multipliziert den Audiopegel und die
MIDI-Anschlagstärke der Begleitstimmen mit (1 + Offset). Der gespielte Ton behält seinen Pegel.
Dynamik-Controller werden nur abgesenkt, wenn der Kanal für Begleitstimmen reserviert ist.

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
zuerst die älteste ausklingende Note, andernfalls die älteste aktive Note.

Die Melodie bekommt 14-Bit-Pitch-Bend. Für die Harmonie bleibt der Bend in der Mitte.
Der RMS-Pegel zwischen −54 und −12 dBFS steuert den Druck pro Kanal (Channel Pressure),
auch bei fester Anschlagstärke. **MPE + Y** berechnet zusätzlich den spektralen Schwerpunkt
aus 512 Samples des gefilterten Eingangs und sendet ihn als CC 74 (0 bis 5 kHz).
Eingefrorene Stimmen behalten ihren Ausdruck. Ein Wechsel zwischen Lower Zone und festem
Harmonie-Kanal beendet zuvor alle klingenden Noten, einschließlich der eingefrorenen.

### R7: Freeze

Freeze gibt es getrennt für die Solostimme (`freezeSolo`) und die Harmonie (`freezeHarmony`):

- Beim Einschalten halten Solo und Harmonie im Modus **Hold** die gerade klingenden Noten.
  In einer Pause warten sie auf die nächste Note und frieren sie direkt nach ihrem Note-on ein.
- Von da an wird auf dieser Spur nichts gesendet, während die Stufe intern weiterarbeitet, als ob –
  die andere Spur folgt dem Spiel wie vorher.
- Ausgeschaltet: Die eingefrorenen Noten enden; spielt der Spieler gerade, wird die Spur aktualisiert
  und die Note startet – außer es ist genau die eingefrorene, dann klingt sie einfach weiter.
- **Step (R7f/g)** wählst du seit 2.6 direkt neben „Harmonie“. Das Sound-Preset speichert
  `freezeStepMode`. Jeder Druck erhöht den flüchtigen Zähler `freezeHarmonyStep`.
  Nach den Notenereignissen desselben Hops beendet die Ausgabestufe den alten Akkord und übernimmt
  die jetzt erkannte Harmonie. In einer Pause endet der Akkord und der nächste Ton bleibt frei.
  Der Audio-Thread meldet den Zähler samt tatsächlichem Freeze-Zustand an die Oberfläche zurück.
- `core/ChordFreeze.h` verarbeitet den Druck der Taste im Hauptfenster, in der Performance-Ansicht
  und per Kopfnicken. Das Pedal hat einen eigenen Schaltzustand. Für „Freeze Harmonie“ auf
  ChordsMidi, Kanal 1, CC 25 löst ausschließlich 127 aus. Erst 0 lässt einen neuen Druck zu.

Der Audio-Harmonizer friert mit: Er spielt die Stimmen aus einer Schleife weiter (Kapitel 5.6), und
ein Freeze, der vor der Note scharf geschaltet wurde, setzt erst nach 0,25 s Ton ein
(`Engine::kFreezeLeadInSec`), damit die Schleife einen eingeschwungenen Ton hat.

### R8: Nachklingen (Spiel-Überlappung, Ausklingen)

- **Überlappung** (`overlapMs`, 0–1500): Beim Tonwechsel klingt das Vorige so lange weiter und
  bekommt dann seine Note-offs.
- **Ausklingen** (`releaseMs`, 0–3000): Fällt der Pegel unter die Out-Schwelle, ohne dass etwas
  folgt, klingen Note und Harmonie weiter und werden über diese Zeit ausgeblendet.
- Ausgeblendet wird mit CC11 in Schritten bis 0 (mit MPE auch Channel Pressure); nach den Note-offs
  bekommt der Controller den Wert zurück, den er hätte. Höchstens 8 ausklingende Gruppen
  (`kMaxTails`).
- **R8g (2.2):** Eine Note, die kürzer als 50 ms klang, klingt nicht nach – eine kurze Fehlnote soll
  nicht zu einer hörbaren gedehnt werden.

### R9: Externe Chords

Siehe den folgenden Abschnitt.

### R10: Zweiter Ton (Double-String, Beta)

Der zweite Ton, den `DoubleString` findet, wird nur hier gesendet: auf `midiChannel` oder seit 2.3
auf einem eigenen Kanal (`doubleChannel`, „2. Ton auf“), solange eine nicht gehaltene Hauptnote
klingt, er weder die Hauptnote noch die alte eines Legato-Wechsels ist, der Filter ihn erlaubt und
die Solospur nicht eingefroren ist. Seine Harmonie (nur Oktavstimmen) erklingt auf dem
Harmonie-Kanal ohne die Noten, die die Harmonie der Hauptnote schon hat – nie derselbe Ton zweimal
auf einem Kanal.

### R11 · Smart Voicing

Bei fester Tonart und Auto-Scale kann `smartVoicing` die Intervall-Matrix ersetzen.
`core/SmartVoicing.h` bestimmt die Stimmen einmal für MIDI und Audio. Externe Chords und
Double-String verwenden weiter das gewählte Matrix-Voicing. Beim Zurückschalten gilt die
gespeicherte Smart-Auswahl wieder.

- **Akkord und Melodierolle (R11a)**. Die Palette umfasst Dreiklang, Sus2, Sus4, Septakkord,
  Nonakkord (7/9) und add9. Die Stufen folgen der Skala. In C-Dur ergeben sich so beispielsweise
  Cmaj7, Dm7 und G7. Die Geige spielt den Grundton oder bleibt als Oberstimme über den
  Begleitstimmen. Diese zweite Variante beginnt mit der Quinte oben.
- **Stimmführung (R11b)**. Die App vergleicht zulässige Umkehrungen mit dem vorherigen Akkord
  und minimiert die Summe der Wege in Halbtönen. Ändert sich die Stimmenzahl, zählt die günstigste
  Zuordnung der verbleibenden Stimmen. Drop-2 senkt die zweithöchste Stimme um eine Oktave.
  Die Geige bleibt stets auf ihrem Ton. Das zusätzliche Drop-Voicing des Audio-Harmonizers entfällt.
- **Dynamik (R11c)**. Ab der eingestellten RMS-Schwelle (−60 bis 0 dBFS, anfangs −24 dBFS)
  erklingen auch die gewählte Septime und/oder None. Erst 3 dB unter dieser Schwelle fallen sie
  wieder weg. Beim Wechsel bleiben gemeinsame Stimmen liegen. Eingefrorene Akkorde ändern sich
  erst bei Freigabe oder dem nächsten Step.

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
