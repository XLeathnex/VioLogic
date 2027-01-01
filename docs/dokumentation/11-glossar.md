# Glossar {.anhang #glossar}

| Begriff | Bedeutung |
|---|---|
| **Abklingfenster** | `bleedWindowMs` (2.4): wie lange nach dem Verlassen einer leeren Saite sie als bekannte Störfrequenz gilt und die Summenfrequenz gesucht wird. Es begrenzt nicht die Dämpfung von 2.3; diese läuft, bis die Saite verklungen ist. |
| **Ansprache** | `Settings::response`: Schnell, Normal, Sicher, Ganz sicher – Abwägung Latenz gegen Sicherheit. |
| **Anstreich-Schutz** | Wartet am Tonbeginn bis zu `octaveAttackMs`, wenn der Detector Oktavzweifel meldet (Oktav-„Pfeifen“). |
| **Akkordkanal** | Führt die Begleitstimmen und auf Wunsch die gespielte Note. Die Auswahl unter 05 Akkorde gilt für Audio und MIDI getrennt. |
| **Audio-Harmonizer** | Erzeugt aus dem Signal der Geige die Akkordstimmen mit TD-PSOLA. Seine Klangregler liegen auf Effektplatz 01. |
| **Ausklingzeit (T40)** | Zeit, in der eine frei klingende leere Saite um 40 dB fällt; das Einmessen (2.4) misst sie aus der Steigung (`stringCal[].decayMs`). |
| **Auto-Scale** | Ermittelt die Tonart aus den zuletzt gespielten 8–16 Noten und steht unter 04 Tonart als Akkordquelle zur Wahl. |
| **Bend-Bereich** | Halbtöne, die ein voller Pitch-Bend-Ausschlag bedeutet; muss im Instrument gleich eingestellt sein. |
| **Bleed** | Übersprechen: eine leere Saite, die in den nächsten Ton hineinklingt. |
| **Bogen-Cue** | Ankündigung eines Bogenwechsels durch die Kamera (Zeitfenster als 64-Bit-Wort). |
| **Brücke (Überbrückung)** | `bridgeMs`: Eine Note überlebt so lange ohne erkennbare Tonhöhe, solange der Pegel über Out bleibt. |
| **CertainGate** | Tor des Harmonizers bei „Ganz sicher“: stumm bei Zweifel (`core/AudioGuards.h`). |
| **Chord Freeze** | Hält den Akkord fest. Step wartet in einer Pause bis zum Ende der Mute-Toleranz auf eine neue Harmonie. |
| **Crazy-Grains** | Zerlegt das Audiosignal in kleine Klangstücke. Auf MIDI erzeugt das Modul zusätzliche kurze Noten. |
| **Clarity (Klarheit)** | Wert der NSDF an der gewählten Periode, 0…1; Maß für Periodizität. |
| **Dezimierung** | Herunterrechnen der Abtastrate (auf ≤ 48 kHz) nach einem Anti-Aliasing-Tiefpass. |
| **Diatonisch / Chromatisch** | Harmonie in Stufen der Tonart gezählt bzw. in festen Halbtönen. |
| **Drop Voicing** | Im Audio-Harmonizer erklingt die höchste Stimme ab A4 eine Oktave tiefer. |
| **Engine** | `vm::Engine`: Audio hinein, MIDI (und Klang) heraus; besitzt alle Echtzeit-Module. |
| **Ensemble-Entkopplung** | Verzögerung (8–22 ms) und langsame Verstimmung der Stimmen gegen Kammfilter-Effekte. |
| **Externe Chords** | Harmonie folgt den Akkorden eines MIDI-Keyboards (`ChordTracker`, R9). |
| **Formant** | Resonanz des Geigenkörpers; beim Verschieben behalten oder mitverschieben (`formantCurve`). |
| **Freeze** | Hält Solo und Akkorde unabhängig. Hold schaltet das Halten ein und aus. Step übernimmt bei jedem Druck den aktuellen Klang. |
| **FV** | „Free Voicing“: ein Voicing, dem Stimmen hinzugefügt oder weggenommen wurden. |
| **Ganz sicher** | Ansprache-Stufe (2.3): lieber still als falsch (C1–C3). |
| **Geigen-Preset (Profil)** | Werte, die zur Geige und ihrem Tonabnehmer gehören; bleiben beim Preset-Wechsel. |
| **Glissando-Sperre** | Harmonie bleibt bei einem Rutscher auf dem letzten Anschlag (R4g, `GlissDetector`). |
| **Grain** | Kurzes, gefenstertes Stück des Eingangs (zwei Perioden), aus dem PSOLA die Stimmen baut. |
| **Hint (Hinweis)** | Periode der klingenden Note, die der Detector bevorzugt, solange sie plausibel ist. |
| **Hop** | Analyseschritt: alle 64 Samples bei 48 kHz (≈ 1,33 ms). |
| **In-/Out-Schwelle** | Pegel, über dem eine Note beginnen darf bzw. unter dem sie endet (Hysterese). |
| **Intonationsanzeige** | Nadel unter der großen Note (2.4): vibratofreie Abweichung vom Zielton in Cent, grün innerhalb ±5 Cent. |
| **Key Maxima** | Höchste Punkte der positiven Keulen der NSDF nach dem ersten Nulldurchgang. |
| **Klang-Fingerabdruck** | `tone::Print` (2.4): Schwerpunkt, Hochton-Anteil über 2,5 kHz und Teiltöne 2–8 einer Saite in der 1. oder 3. Lage, beim Einmessen gemessen. |
| **Lage (1., 3.)** | Stellung der linken Hand: Die 1. Lage reicht von der leeren Saite bis zur Quinte, die 3. von der Quarte bis zur Oktave. Derselbe Ton klingt in der 3. Lage auf der tieferen Saite wärmer. |
| **Leersaiten-Dämpfung** | `BleedGuard`: rechnet eine nachklingende leere Saite per Kammfilter heraus (2.3; 2.4 mit Stärke, Abklingfenster, Re-Trigger, Summenfrequenz). |
| **Legato-Wechsel** | Tonwechsel ohne neuen Bogen: Note-on neu, dann Note-off alt, weiche Anschlagstärke. |
| **Lock Scale** | `autoScaleLock` hält die gefundene Tonart fest. Beim Laden eines Sound-Presets bleibt die Sperre nur erhalten, wenn beide Presets Auto-Scale mit derselben Starttonart nutzen. Eine andere Akkordquelle löst sie. |
| **Low-String Presence** | `lowPresenceDb` (2.4): Anhebung 1,8–2,8 kHz auf den tiefen Saiten durch den Piezo-EQ, 0 bis +6 dB. |
| **MainStage** | Apples Live-Software, die die MIDI-Noten mit Instrumenten spielt. |
| **Marke** | Punkt des Phasenrasters im Abstand einer Periode, um den ein Grain zentriert wird. |
| **MPE** | MIDI Polyphonic Expression: jede Note auf eigenem Kanal (2–16) mit eigenem Bend. |
| **Mute-Toleranz** | Wartezeit von Step auf den nächsten Ton. Für Solo und Akkorde getrennt zwischen 0 und 300 ms einstellbar. |
| **NSDF** | Normalised Square Difference Function (McLeod): Grundlage der Periodenschätzung. |
| **Oktavsprung-Sperre** | Ein Oktavsprung in einer Note muss `octaveSustainMs` halten. |
| **Phasenschutz** | Sperrt den separaten Audio-Soloweg, wenn der Audio-Akkordkanal den gespielten Ton mitführt. |
| **Piezo Harshness Tame** | `piezoTame` (2.4): Stärke der Absenkung bei 2,8–4,2 kHz und ab 6,5 kHz durch den Piezo-EQ, 0–100 %. |
| **Piezo-EQ** | `PiezoEq` (2.4): lagenabhängiger EQ auf dem Eingang des Harmonizers, gesteuert vom String-Brightness-Index; die Erkennung hört ihn nie. |
| **Profimodus** | Einmessen mit Ordner aller Aufnahmen, Telemetrie und Bericht. |
| **PSOLA** | Pitch-Synchronous Overlap-Add: Tonhöhenverschiebung durch Umsetzen von Grains. |
| **R0–R12** | Nummerierte Regeln der Ausgabestufe (`core/OutputStage.h`). |
| **Re-Trigger** | `bleedRetrigger` (2.4): wie leise ein neuer Strich auf der leeren Saite die Unterdrückung aufheben darf. |
| **Rein (Bezug)** | Intonation gegen die reinen 5-Limit-Intervalle über dem Grundton der aktiven Tonart. |
| **Ringing Hold** | Ein ausklingender Ton behält seine Tonhöhe, wenn die Schätzung auf einen Oberton kippt (2.3.1). |
| **Saitendaten** | Was das Einmessen (2.4) pro Saite misst und im Geigen-Preset speichert: Tonhöhe und Ausklingzeit der leeren Saite (`stringCal`), Klang-Fingerabdrücke (`stringTone`); je absoluter Saite, Index 0 = B♭1 … 6 = E5. |
| **Schicht (Layer)** | Satz von Harmonizer-Stimmen; ein neuer Anschlag beginnt eine neue Schicht. |
| **Solo Freeze** | Hält die gespielte Note auf dem Solo-MIDI-Kanal und auf Solo Wet. Solo Dry gibt die Geige weiter live aus. |
| **Sound-Preset** | Preset 1–128 mit allen musikalischen Einstellungen; Programmwechsel n−1. |
| **Sprung-Wächter (Sprungschutz)** | Ein weiter Sprung kurz nach Notenbeginn muss `jumpLockMs` halten. |
| **SpscRing** | Lock-freier Ringpuffer für einen Erzeuger und einen Verbraucher. |
| **Statusrückmeldung** | Zustand der MIDI-zugewiesenen Schalter zurück an MainStage/Controller (2.2). |
| **String-Brightness-Index** | 0…1 (2.4): wie hell der klingende Ton ist, aus der geschätzten Saite (E 1, A 0,71, D 0,42, G 0,13, tiefer 0) und dem Strich; steuert den Piezo-EQ. |
| **Summenfrequenz** | f_open + f_target; 2.4 rechnet f_target = f_sum − f_open und prüft es gegen das Restspektrum. |
| **Ton halten** | `pentaSustain`: der letzte erlaubte Ton klingt durch fremde Töne weiter (R1c). |
| **Totzone** | Bereich um den Nullpunkt des Kamera-Pads, in dem sich die Werte nicht ändern. |
| **Voicing** | Menge von Abständen (−24…+24 Halbtöne) der Harmoniestimmen zum gespielten Ton. |
| **Zielton** | Die Note, die der Spieler treffen will; die Intonationsanzeige hält sie mit Hysterese gegen Vibrato. |
