# VMP 1.0 · Arbeitsfassung
Kanonische Fassung in XLeathnex/VirtualLogic unter docs/protocol, identischer Snapshot in XLeathnex/VioLogic.
Freie Implementierung ohne Gebühren. Vertrag, Vektoren, Simulator und Vmp.h unter 0BSD.
Anwendungsprofil für MIDI 1.0. Keine Audioübertragung, kein Echo.

## Betrieb
Eine Quelle für Melodie wählen, bei VioLogic den virtuellen Eingang „VioLogic VMP“ und nicht gleichzeitig den bisherigen Port.
Kanal entspricht der Hauptstimme (1–16), MPE untere Zone mit Master 1, Mitgliedern 2–16 und ±48 Halbtönen.
Andernfalls Bend-Range wie im Sender einstellen. Note On mit Velocity null bedeutet Off.
Bend LSB zuerst (Mitte 8192), Dynamik CC11, alternativ CC1/2. Nur vorhandene Werte übernehmen.
Ohne gültige Hersteller-ID und bei unbekannter Version bleiben Standardnachrichten unabhängig nutzbar.
Ein Master je Sitzung, intern oder extern F8 (24/Viertel), FA Start, FB Weiter, FC Stopp.
Nur für private Entwicklung mit -DVMP_ID=125 bauen. Für Verteilung eigene zugewiesene ID in Dezimalnotation
(z.B. drei durch Komma getrennte Bytes mit führender Null) und aktuelle MIDI-Regeln prüfen. Keine Fremd-ID nutzen.

## Rahmen
Hex F0 ID 56 4D 50 01 00 TT SL SH LL DATA F7. ID ein oder drei Bytes.
Alle Innenbytes 0–127. u14 als low + 128 × high. SL/SH laufende Nummer je Sitzung modulo 16384.
LL zählt 0–64 Nutzbytes, ohne F8–FF in Echtzeit. Lokale monotone Empfangszeit in ms.
Ein neues F0 verwirft Fragmente. Unbekannte Major-Versionen, Typen und ungültige Pakete ignorieren und zählen.
Neue Minor-Versionen dürfen Felder anhängen. Duplikate verwerfen, Sprünge zählen, nach Pause mit HELLO neu beginnen.
U = 127 unbekannt, S = 0–100 oder U, P = Tonklasse 0 (C) bis 11 (H) oder U.
Maske = u14 mit absoluten Tonklassen in Bits 0–11, 0 unbekannt.
Q = Quelle 0 unbekannt, 1 fest, 2 extern, 3 geschätzt. Konfidenzen sind Scores.

|TT|Nutzbytes in Reihenfolge|
|---|---|
|01 HELLO|Fähigkeiten u14 (Bits 0–5 Key, Chord, Performance, Phrase, Meter, Gesture), Sitzung u14|
|02 KEY|Grundton P, Skalenmaske, Konfidenz S, Q|
|03 CHORD|Grundton P, Akkordmaske, Bass P, Konfidenz S, Q|
|04 PERFORMANCE|Aktiv 0 Pause/1 spielt/2 gehalten/U, Dynamik S, Aktivität S, Vibrato S, Intensität S, Artikulation 0 neutral/1 legato/2 staccato/3 pizzicato/U, Konfidenz S|
|05 PHRASE|1 Start/2 Ende/3 Pause/4 Fortsetzung, Konfidenz S|
|06 METER|BPM × 10 u14 (0 unbekannt), Zähler 1–32/U, Nenner als Zweierexponent 0–4/U, Konfidenz S, Q|
|07 GESTURE|1 Glissando auf/2 ab/3 Nicken/4 Schütteln/5 frei, Stärke S, Konfidenz S|
|08 STATUS|Optionaler Rückweg separat. Zustand 0 Stopp/1 läuft/2 halten/3 gestört, Teil 0–125/U, Flags u14 (Bits 0–2 frisch, externe Clock, stumm)|

Explizite Stille der Harmonie ist CHORD [127,0,0,127,100,1], sonst leere Maske unbekannt.
HELLO zuerst, dann Key, Chord, Performance. Sitzung wechselt bei Neustart, alte Felder verwerfen.
Heartbeat alle 500 ms, Zustände bei Änderung und jede Sekunde, Performance höchstens 20 Hz.
Ereignisse nur bei Übergang. Ab 2 s ohne HELLO oder 2,5 s ohne Feldauffrischung keine Übernahme.
Bei Abbruch eigene Noten und Haltezustände auflösen. Vektoren in vectors.txt, ein Paket pro Zeile.
