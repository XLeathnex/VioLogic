# VioLogic 2.5 und Virtualogic 0.9.1 · Anforderungsmatrix

Prüfstand vom 14.12.2026 für Entwicklungsauftrag 1.0, VMP 1.0. **Keine Bühnenfreigabe.**
V bezeichnet den Checkout von VioLogic, B den separaten Checkout von Virtualogic.
„Geprüft“ gilt ausschließlich für den angegebenen Nachweis. „Teilweise“ bedeutet, dass
die Funktion vorhanden ist, aber eine Eigenschaft, ein Test oder die Geräteabnahme fehlt.
Die Mac-Prüfung ist in [MAC.md](MAC.md) beschrieben.

## Architektur und Ausgangslage

V basiert auf `1168d279cd8072b5bcf271a8d1d53b5d92d791b9` (2.4.0).
Die mitgelieferte Architekturdokumentation entsprach dem PDF dieses Standes.
Die vorhandene Tonerkennung, Skalenanalyse, Akkorde, OutputStage und Audio-Harmonizer
bleiben die Signalquelle. Der zusätzliche Ausgang hängt hinter dem bisherigen MIDI-Versand.
Das vorhandene OutputRouting bietet bereits Gerät und Kanalpaar. Kein zweiter Audiotreiber.
Der Core und das Format der bestehenden MIDI-Ereignisse bleiben unverändert.

B beginnt mit `296bfe9` (Lizenz). Beide Anwendungen nutzen C++17 und JUCE 9.0.6.
Für die eigenständige Band wird die AGPL-3.0-Option von JUCE verwendet.
Die Wahl vermeidet ein weiteres Audio-Framework und unterstützt Geräteauswahl, native
Fenster, CoreAudio und CoreMIDI. Nachteil sind die Lizenzpflichten bei Weitergabe.
Vor einer proprietären Verteilung muss das Lizenzmodell neu geklärt werden. Die freie
Implementierung von VMP ist durch 0BSD getrennt geregelt. Kein paralleler Checkout als
Build-Voraussetzung. Beide Konfigurationen verifizieren das identische SHA-256-Manifest.
Die zusätzliche Prüfung mit zwei Checkouts vergleicht auch die Manifeste selbst.
Eine private Test-ID darf nicht in einer Veröffentlichung landen.

B trennt Song- und Musikmodell, MIDI-Auswertung und Klangerzeugung von der Geräteebene.
Die Oberfläche hält das bearbeitbare Projekt. Ein Worker rechnet bis zu vier Sechzehntel voraus.
Der Audio-Callback übernimmt vorab reservierte Pläne und den Mix über je drei wechselnde
Puffer. Stimmen und Effektspeicher stehen nach prepare bereit. Eingänge verwenden begrenzte
Warteschlangen. Der UI-Timer verarbeitet Steuerereignisse mit 60 Hz und aktualisiert sichtbare
Messwerte mit 20 Hz. Externe Clock unterliegt dadurch dem Timer-Jitter. Das ist relevant für
die Latenzabnahme. Die interne Zeitbasis arbeitet mit Samplepositionen.

## Funktionsnachweise

|ID|Pflicht und Umsetzung|Prüfung und Grenze|Stand|
|---|---|---|---|
|P0-01|V Historie, B eigene Git-Historie, getrennte CMake- und CI-Dateien|Getrennte Branches in [VioLogic](https://github.com/XLeathnex/VioLogic/tree/feature/vmp-routing) und [VirtualLogic](https://github.com/XLeathnex/VirtualLogic/tree/feature/live-band)|Geprüft|
|P0-02|V app/SettingsStore, Bundle ViolinMIDI, Updateweg|Bestehende Migrationstests und Selbsttest. Installation und Rückfall im Mac-Workflow bestanden|Geprüft|
|P0-03|V tools/compare-core.py, tests/test_main.cpp|236 Gruppen und zwei synthetische WAV-Raten. Originalaufnahmen fehlen|Teilweise|
|P0-04|Beide docs/protocol, protocol.sha256, protocol.cmake|Gleiche Prüfsummen für Vertrag, Lizenz, Simulator, Vektoren, Decoder und Tests|Geprüft|
|V-01|V app/AudioHost.cpp, app/VmpPort.h, core/Publisher.h, Hauptstimme, MPE, Bend und CC|tests/publisher.cpp prüft Auswahl, Ausschluss des Harmoniekanals und Tonerkennung. Parallele reale Ports offen|Teilweise|
|V-02|V core/Publisher.h, feste Skala, Auto-Scale, externer Akkord|Grundmaske und unbekannter Start, bestehende AutoScale- und ChordTracker-Gruppen. Externes Keyboard offen|Teilweise|
|V-03|V core/Publisher.h, Pegel, Aktivität, Phrase, Pause, Vibrato, Glissando|Synthetische Modulation, kurze und lange Lücken und 220-Hz-Ton. Artikulation und Tempo ohne Quelle unbekannt|Geprüft|
|V-04|V app/MainComponent.cpp, app/VmpPort.h, aktivierte Kopfgesten und Controller|Bestehende Kameratests. Keine Kamera an diesem Rechner, keine neue Pedalklassifikation|Teilweise|
|V-05|V app/VmpPort.h, begrenzte Ringe, Noten vor Kontext, Heartbeat, Sitzungswechsel|tests/publisher.cpp prüft Rate und Wiederherstellung von On/Bend. Physischer Portausfall unter Last offen|Teilweise|
|V-06|V app/VmpPanel.h, app/SettingsPanel.cpp, app/SettingsStore.cpp|Standardwerte aus, zwei globale Optionen und Sitzungsschalter, Status und A4-Impuls. Hörprobe offen|Teilweise|
|V-07|V app/OutputRouting.cpp, AudioHost.cpp, optionaler Direktmonitor|Stumm als Vorgabe, Harmonizer hat Vorrang. Kein automatischer Schutz vor extern verkabelten Schleifen. Geräteprüfung offen|Teilweise|
|M-01|Beide core/Vmp.h, Typen 01–08, 7 Bit und u14, unbekannte Werte|tests/protocol.cpp, acht Vektoren, Rundlauf, ID-Längen, Versionen, Grenzen, Echtzeitbytes, Duplikate, Lücken, Überlauf der Sequenz, Fristen, Zufallsbytes|Geprüft|
|M-02|V tests/publisher.cpp → B tests/main.cpp, docs/protocol/simulator.py|Zwei Sitzungen und unabhängiger Python-Sender durch Decoder, Listener und Planner. Byteübertragung über Dateien|Geprüft|
|M-03|B app/Ports.h, core/Control.h, fünf Eingänge, Kanalfilter, Expression und RPN|Noten, Velocity null, Bend und Akkorde. CoreMIDI, Hotplug und Dauerlast mit mehreren Eingängen offen|Teilweise|
|M-04|B app/Playback.h, core/Control.h, interne Zeitbasis, FA/FB/FC/F8|Pulszählung, Continue und Abbruch nach 650 ms. Jitter und Gleichlauf mit einem Hardware-Master offen|Teilweise|
|M-05|B core/Control.h, app/Main.cpp, Kontextpriorität, Timeout und Stop|Unklare Tonart, Sessionwechsel, Songvorrang, Freeze, Pausen und Antworten. Verbindungsabbruch am Gerät offen|Teilweise|
|B-01|B CMakeLists.txt, app/Main.cpp, app/Playback.h, Standalone und Transport|Nativer Linux-Start im Selbsttest, synthetischer Audio-Callback, Panik. Mac-Bundle und CI siehe unten|Teilweise|
|B-02|B core/Music.cpp, Song, Folge, Akkordsymbole, Bass, Umkehrung und Pausen|Akkordparser, sieben Teile in Leuchtspur, 496 Schritte ohne Loop, feste Folge und Seed|Geprüft|
|B-03|B app/Main.cpp, Raster, Teilverwaltung, Undo/Redo, Noten-Editor|Layout und Rücknahme automatisiert. Zusammenhängender Tastatur- und Editiertest auf macOS offen|Teilweise|
|B-04|B app/Ports.h und core/Music.cpp, MIDI-Import, Loop und Fixierung|PPQ-Datei, zu kurze Datei, feste Anschläge und Längen. Import quantisiert auf Sechzehntel|Geprüft|
|B-05|B core/Project.cpp, Format 3 mit Import der Formate 1 und 2|Rundlauf, abgeschnittene Daten, fehlende Klang-ID, WAV-Render beider Demos. Formatgrenzen siehe Handbuch|Geprüft|
|B-06|B core/Music.cpp, Rollen, Stimmenführung, Artikulation über Notenlänge, Persönlichkeiten und Schluss|Regelbasierte Varianten, Übergänge, Walking-Bass und Antworten. Musikalische Güte und Verteilung in großer Besetzung offen|Teilweise|
|B-07|B core/Music.h und Music.cpp, 20 Stile, Kombination, 16 Stimmungen, sieben Feels und kreative Makros|Unterschiedliche Ereignisfolgen bei Stil-, Stimmungs- und Parameterwechseln. Einzelner Hörvergleich aller Kombinationen offen|Teilweise|
|B-08|B core/Sound.h und Sound.cpp, Backend, sechs Instrumente mit 208 Aufnahmen und fünf Syntheseklänge|Alle Patches erzeugen endliche, hörpegelrelevante Signale bei beiden Raten. Keine Bewertung der Klangästhetik|Geprüft|
|B-09|B app/Main.cpp und core/Sound.cpp, Musiker-ID, Pan, Mute, Solo, Master und Raum|Zwei gleiche Rollen, isolierter Kanal, Stille nach Ausklang, Stereo- und Clipmessung. Hörtest von Schaltvorgängen offen|Teilweise|
|B-10|B core/Control.h, app/Main.cpp, MIDI-Learn, CC, Note, Program, Port, Kurve und Flanke|Makro, Übernahme, Schalter und gespeicherte Zuordnungen. Physische Pedale und individuelle Setups offen|Teilweise|
|B-11|B core/Music.cpp, Szenen, Solo bis Orchester, Fill, Break, Aufbau, Hold, Antwort, Vor/Zurück|Szenen-Endwerte, Sperre und Pause, Belastungslauf mit Morphing, Ausgänge werden geglättet. Hörtest offen|Teilweise|
|B-12|B app/Style.h und Main.cpp, sieben Ansichten, Fokus, Tooltip, Status und Dialoge|14 native Screenshots, Grenzen der Komponenten, Fehlerzustand ohne Gerät. Retina und Bühnenlicht offen|Teilweise|
|B-13|B app/Main.cpp, Stereo, Geräte, Puffer, Rate und Kanalpaar|JUCE-Geräteauswahl. Keine Hardwareprüfung, kein MainStage oder Logic in der Cloud|Teilweise|
|Q-01|B tests/soak.cpp, tools/render.cpp, Last und Reproduzierbarkeit|Sechs Offline-Läufe über jeweils 300 und weitere sechs über je 1800 Sekunden, Details unten|Geprüft|
|Q-02|Beide docs/MAC.md|30 Minuten auf Apple Silicon, vollständige CPU-, RAM-, Latenz-, Dropout- und Hörabnahme|Offen|
|Q-03|B docs/HANDBUCH.md, docs/SOUNDS.md, V docs/VioLogic-Dokumentation.pdf, beide CHANGELOG.md|Anleitungen und PDF erstellt. Beide Entwicklungszweige auf GitHub|Geprüft|

## Reproduktion unter Linux

GCC 14.2, CMake 3.31.6, Release-Kern, virtuelle X11-Anzeige für JUCE. Für die App-Builds
wurde ein lokal ausgechecktes JUCE verwendet. Der Testbetrieb von B verwendet die private
ID 125. Die Standardkonfiguration sendet keine privaten SysEx-Pakete.

Im Checkout V mit einem getrennt gebauten unveränderten 2.4-Core in `../base`. Der
synthetische Vergleich benötigt Python 3 mit NumPy.

```sh
cmake -S . -B build-core -DVIOLINMIDI_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --parallel 3
ctest --test-dir build-core --output-on-failure
build-core/violinmidi_tests --long --verbose
python3 tools/compare-core.py ../base build-core
cmake -S . -B build-app -DCMAKE_BUILD_TYPE=Release
cmake --build build-app --target ViolinMIDI --parallel 3
build-app/app/ViolinMIDI_artefacts/Release/ViolinMIDI --selftest
build-app/app/ViolinMIDI_artefacts/Release/ViolinMIDI --layout-check
```

Der letzte Pfad gilt für Linux. Auf dem Mac folgt hinter Release der Pfad
`ViolinMIDI.app/Contents/MacOS/ViolinMIDI`. Im Checkout B gelten die Befehle in README.md
sowie `tools/interop.sh ../VioLogic`. Für Sanitizer den B-Core zusätzlich mit
`-DCMAKE_CXX_FLAGS="-Og -fsanitize=address,undefined -fno-omit-frame-pointer"` konfigurieren.

## Messungen und Einschränkungen

- V 2.4 hatte unter paralleler Last einen zeitabhängigen Fehler im Test „camera marker“.
  695 ms für 100 Frames bei einer Grenze von 200 ms. Isoliert lag der Test bei 124,8 ms.
  V 2.5 bestand alle 236 Gruppen auch mit `--long`. Für den langen Vergleich wurden die
  unveränderten optimierten Testobjekte gegen den aktuell gebauten Core gelinkt.
  Die Kameraauswertung nutzt auf Linux den Stub für die Geräteschicht.
- In beiden zwölfsekündigen Signalen mit 24 Tönen stimmen die CLI-Notenlisten und
  Harmonizer-WAVs byteweise überein. Das prüft die Core-Ergebnisse, keine vollständige
  Aufnahme sämtlicher ausgehender MIDI-Bytes auf dem Mac. Die ursprünglichen 46 Aufnahmen
  standen nicht zur Verfügung. Die erste synthetische Note bei 48 kHz erscheint bei 17 ms.
  Das ist ein Erkennungszeitpunkt, keine Messung der gesamten Audiokette.
- B bestand die CTest-Ziele protocol, music und soak. Der Protokolltest enthält 500 000
  deterministische Zufallsbytes. Der gegenseitige Test führt echte Publisher-Bytes und
  die unabhängige Simulation durch die Empfängerlogik. Der virtuelle Linux-Rechner
  besitzt keinen ALSA-Sequenzer. Ein Betrieb über zwei reale MIDI-Ports wurde nicht simuliert.
- Leuchtspur bei 48 kHz ergab 4 248 558 Stereoframes, Spitzenwert 0,645477 und RMS 0,102019.
  Nachtfahrt ergab 3 402 667 Frames, Spitzenwert 0,608779 und RMS 0,119376. Beide
  Renderings ohne Ereignisse im Übersteuerungszähler und ohne Stimmenersetzung.
  ffmpeg mit ebur128 und True Peak meldete −17,7 LUFS und −3,8 dBTP für Leuchtspur,
  −16,4 LUFS und −4,3 dBTP für Nachtfahrt.
- Die neue Bank ist im Programm eingebettet. Tests lesen alle 208 Einträge und prüfen
  Lage, Länge, Auswahl, Pegel und Abspielgeschwindigkeit. Die Wirkung der Arrangements
  auf Musiker und die Eignung als Begleitung einer Geige sind noch offen.
  Die heuristische Skalenwahl nutzt bestätigten VMP-Kontext. Ohne diesen bleibt die
  gespeicherte Tonart als Rahmen. Es gibt keine automatische Bestimmung der Spieltechnik.
  Die Band gibt Stereo aus. Plugins, externe Einzelspuren und Rückkanal gehören nicht zu V1.

- Virtualogic 0.9.1 bestand sechs weitere Offline-Durchläufe über je 1800 Sekunden
  mit Morphing, Fills und Steigerungen. Für 64, 128 und 256 Frames je Block ergaben
  sich bei 44,1 kHz maximal 0,659181 und bei 48 kHz maximal 0,659492. Alle sechs
  Durchläufe blieben ohne Übersteuerungsmeldung und ohne vorzeitige Stimmenersetzung.
  Diese Messung umfasst keinen Gerätetreiber.

### Rechenzeit der Referenzwerkzeuge

Pro Kombination ein Aufwärmlauf und fünf Messungen mit wechselnder Reihenfolge.
Median der Prozesszeit einschließlich Systemzeit für zwölf Sekunden Audio, ohne
gleichzeitig laufenden Build. Die Messwerte stammen aus der Linux-Cloud.

|Rate|Werkzeug|2.4 in s|2.5 in s|
|---|---|---:|---:|
|44,1 kHz|violinmidi_wav|0,2421|0,2483|
|44,1 kHz|violinmidi_harmonize|0,4916|0,4605|
|48 kHz|violinmidi_wav|0,2595|0,2361|
|48 kHz|violinmidi_harmonize|0,5195|0,5646|

Die jeweiligen ausführbaren Dateien hatten vor und nach der Änderung identische SHA-256-Werte.
Die Schwankung ist entsprechend kein belastbarer Hinweis auf den Aufwand der neuen App-Schicht.
Eine erste Messreihe unter paralleler Kompilierung streute deutlich stärker, bis 1,218 s für den
Harmonizer. Für einen fairen Vergleich der laufenden Apps mit und ohne VMP bleibt der Mac-Test nötig.

### Weitere Prüfungen

- Native Linux-Selbsttests beider Programme erfolgreich. V meldete zusätzlich
  `LAYOUT CHECK OK`. Die neue VMP-Seite wurde mit geschlossenem Port, bei fehlendem
  Sequenzgerät und nach erneutem Ausschalten in einem virtuellen Display geprüft.
  Die Linux-Kompilierung meldete bestehende Warnungen zu JUCE-Anzeigefeldern,
  ALSA-Headern und zur Sortierung in CameraBow. Dort begrenzt der Zähler die Daten
  auf vier Einträge. Keine Änderung der Kameraerkennung.
- B erzeugte bei beiden Raten im selbst angesteuerten Audiocallback ein Signal und danach
  bei Panic Stille. Der native Test prüfte einen MIDI-Import, Ablehnung einer verkürzten
  Datei und die Komponentenpositionen bei 960 und 1440 Pixeln Fensterbreite.
- VMP mit ein- und dreiteiliger ID im Codec geprüft. Ein zusätzlicher B-Konfigurationslauf
  mit drei ID-Bytes kompilierte den Protokolltest. Dezimal 126 wurde bei der Konfiguration
  abgewiesen. Die Kanaltests decken gleiche Noten auf mehreren Kanälen, Haltepedal,
  Soft-Takeover, Triggerflanken und Pitch-Bend-Bereich ab. Das Rücksetzen einer Sitzung
  verwirft veralteten Kontext. AddressSanitizer und UndefinedBehaviorSanitizer meldeten
  in B bei den Protokoll- und Musiktests mit beiden Bytefolgen keinen Fehler.
- Der vollständige Sender-/Empfängertest lief mit V `31bcdd6` und dem eigenständigen
  B-Code. Der zweite [macOS-Lauf](https://github.com/XLeathnex/VioLogic/actions/runs/49353205952)
  enthält den V-Programmstand einschließlich des Workflow-Tests. Der erste Lauf erhielt
  keinen Runner. Der [Entwurf für VioLogic](https://github.com/XLeathnex/VioLogic/pull/1)
  bleibt bis zur gemeinsamen Abnahme offen.

### Frühere Prüfstände · VioLogic 2.5 und Virtualogic 0.9.0

Die dateigleichen Stände nach der Korrektur der Git-Identität sind für V `31bcdd6ed3db34755b133d65f7e98905bbc472ec`, für B
`88a0a3c0466416f0c7094cd08e1fa71eae0d5e3c`. Für B gelten die jüngeren Messungen zu 0.9.1 oben.

- V bestand den macOS-Workflow am 14.12.2026. Beide Prozessorpfade meldeten je
  236 Testgruppen ohne Fehler. Der Intel-Code lief über Rosetta. Snapshot, Decoder,
  Publisher, Bundle, Selbsttest, Update, Rückfall, Installationsskript, Ad-hoc-Signatur
  und Paketierung waren erfolgreich. Im bestehenden virtuellen MIDI-Test kamen je ein
  Note-On, Note-Off, Pitch-Bend und Expression an. Das bestätigt den bisherigen
  virtuellen Port. Der neue VMP-Port ist im Mac-Selbsttest nicht mit B verbunden.
  [Internes Mac-Artefakt](https://github.com/XLeathnex/VioLogic/actions/runs/49353205952/artifacts/16792426897).
  Kein Release, kein Merge.
- B wurde aus dem Git-Bundle in einem neuen Verzeichnis geklont. Git-Objektprüfung,
  separater Release-Core-Build, CTest, Einlesen beider VMP-Sitzungen und bytegleicher
  Render von Leuchtspur waren erfolgreich. Beide Demo-Dateien und die erneut gespeicherte
  Leuchtspur ergaben die erwarteten WAV-Dateien. Der zusätzliche Test mit 500 gezielten
  Ein-Byte-Änderungen an Projekten sowie 24 Musikern bei bewusst überschrittener Polyphonie
  bestand auch unter den Sanitizern. Bei diesem absichtlichen Stresstest wurden Stimmen
  ersetzt. Nach Reset herrschte digitale Stille.
- B rechnete mit `soak 1800` zusätzlich je 30 Minuten Musik für 44,1 und 48 kHz, jeweils
  mit 64, 128 und 256 Samples. Maximalpegel bei 44,1 kHz 0,537952, bei 48 kHz 0,543350.
  In allen sechs Läufen null Übersteuerungen und null vorzeitig ersetzte Stimmen.
  Die aktuellere Projektformatierung berührt diesen DSP-Pfad nicht. Die geprüfte Dauer
  beschreibt erzeugtes Audiomaterial und ersetzt nicht den Test unter Echtzeitbedingungen.


### GitHub und aktuelle Mac-Prüfung

Die Mac-Prüfungen und Artefakte sind den jeweiligen Commits zugeordnet.
[VioLogic PR 1](https://github.com/XLeathnex/VioLogic/pull/1) und
[Virtualogic CI](https://github.com/XLeathnex/VirtualLogic/actions) dokumentieren
den laufenden Stand. Ein grüner Build gibt die Bühne nicht frei.
