#include "Language.h"
#include "Params.h"

#include "Scale.h"

#include <cmath>

namespace
{
    juce::String text (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    using E = vm::Settings;

    Param toggle (const char* id, const char* name, bool E::* field)
    {
        Param p;
        p.id = id;
        p.name = text (name);
        p.kind = Param::Kind::Toggle;
        p.get = [field] (const AppSettings& s) { return s.engine.*field ? 1.0 : 0.0; };
        p.set = [field] (AppSettings& s, double v) { s.engine.*field = v >= 0.5; };
        return p;
    }

    // Matrix clicks, Note On and latched CC assignments all see the
    // audible state, including legacy monitors and the phase guard.
    Param lane (const char* id, const char* name, bool E::* field)
    {
        auto p = toggle (id, name, field);
        p.get = [field] (const AppSettings& s)
        {
            const auto& e = s.engine;
            if (field == &E::audioSolo) return e.soloEnabled() ? 1.0 : 0.0;
            return e.*field && (field == &E::midiMain || e.triad) ? 1.0 : 0.0;
        };
        p.set = [field, read = p.get] (AppSettings& s, double value)
        {
            auto& e = s.engine;
            const bool on = value >= 0.5;
            if ((read (s) >= 0.5) == on) return;
            const bool legacyMuted = ! e.splitChordChannels && (! e.triad || ! e.audioHarmony);
            if (field == &E::audioSolo && ! legacyMuted && e.audioIncludesSolo()) return;

            // With both old audio lanes off, a MIDI edit must not lock
            // the solo monitor. Only explicit channel A stays protected.
            const bool solo = e.soloEnabled();
            e.splitChords();
            if (legacyMuted && field != &E::audioHarmony)
                e.audioChordsWithSolo = false;
            if (field == &E::audioSolo)
            {
                e.soloExplicit = true;
                if (on) e.dryKill = false;
            }
            if (field == &E::audioHarmony || field == &E::midiHarmony)
            {
                if (! e.soloExplicit && (field == &E::audioHarmony || ! e.triad))
                {
                    e.audioSolo = solo;
                    e.soloExplicit = true;
                }
                if (! e.triad)
                {
                    e.audioHarmony = e.midiHarmony = false;
                    e.triad = true;
                }
            }
            e.*field = on;
        };
        return p;
    }

    /** An int field holding first, first + 1, ... first + count - 1. */
    Param choice (const char* id, const char* name, int E::* field, int first, int count)
    {
        Param p;
        p.id = id;
        p.name = text (name);
        p.kind = Param::Kind::Choice;
        p.high = count - 1;
        p.get = [field, first] (const AppSettings& s) { return (double) (s.engine.*field - first); };
        p.set = [field, first, count] (AppSettings& s, double v) { s.engine.*field = first + juce::jlimit (0, count - 1, juce::roundToInt (v)); };
        return p;
    }

    template <typename Enum>
    Param enumChoice (const char* id, const char* name, Enum E::* field, int count)
    {
        Param p;
        p.id = id;
        p.name = text (name);
        p.kind = Param::Kind::Choice;
        p.high = count - 1;
        p.get = [field] (const AppSettings& s) { return (double) (int) (s.engine.*field); };
        p.set = [field, count] (AppSettings& s, double v) { s.engine.*field = (Enum) juce::jlimit (0, count - 1, juce::roundToInt (v)); };
        return p;
    }

    Param range (const char* id, const char* name, float E::* field, double low, double high, double step)
    {
        Param p;
        p.id = id;
        p.name = text (name);
        p.kind = Param::Kind::Range;
        p.low = low;
        p.high = high;
        p.get = [field] (const AppSettings& s) { return (double) (s.engine.*field); };
        p.set = [field, low, high, step] (AppSettings& s, double v)
        {
            // Snap the end steps to the exact limits. On hardware with
            // fused multiply-add, -0.5 + 50 * 0.01 can be slightly positive.
            if (step > 0.0 && v > low && v < high)
            {
                const double index = std::round ((v - low) / step);
                v = index <= 0.0 ? low : index >= (high - low) / step ? high : low + index * step;
            }
            s.engine.*field = (float) juce::jlimit (low, high, v);
        };
        return p;
    }

    Param action (const char* id, const char* name)
    {
        Param p;
        p.id = id;
        p.name = text (name);
        p.kind = Param::Kind::Trigger;
        p.get = [] (const AppSettings&) { return 0.0; };
        p.set = [] (AppSettings&, double) {};
        return p;
    }

    std::vector<Param> build()
    {
        std::vector<Param> list;

        // The order is the mapping table's. Bindings are stored by id, so 2.1 inserts its
        // entries where they belong; 2.0 keeps the ids it does not know.
        list.push_back (toggle ("enabled", "Tonh\xc3\xb6henerkennung", &E::enabled));
        list.push_back (toggle ("keyFilter", "Nur T\xc3\xb6ne der Tonart", &E::keyFilter));
        list.push_back (toggle ("pentaFilter", "Nur Pentatonik-T\xc3\xb6ne", &E::pentaFilter));
        list.push_back (choice ("keyRoot", "Grundton", &E::keyRoot, 0, 12));
        list.push_back (choice ("scaleMode", "Skala", &E::scaleMode, 0, vm::scale::kScaleCount));
        {
            // The foot switch between the two sources: on = the chords of the keyboard.
            // 2.4: the id keeps this meaning for the bindings of 2.3 (a controller at 127 must not pick
            // Auto-Scale); off leaves Externe Chords for the fixed key and does not end Auto-Scale.
            Param p;
            p.id = "harmonySource";
            p.name = "Externe Akkorde";
            p.kind = Param::Kind::Toggle;
            p.get = [] (const AppSettings& s) { return s.engine.harmonySource == vm::HarmonySource::ExternalChords ? 1.0 : 0.0; };
            p.set = [] (AppSettings& s, double v)
            {
                if (v >= 0.5)
                    s.engine.harmonySource = vm::HarmonySource::ExternalChords;
                else if (s.engine.harmonySource == vm::HarmonySource::ExternalChords)
                    s.engine.harmonySource = vm::HarmonySource::FixedKey;
            };
            list.push_back (p);
        }
        // 2.4: the three sources as one choice (Feste Tonart, Externe Chords, Auto-Scale; a note steps through
        // them, a controller spreads 0..127 over them) and Auto-Scale's lock
        list.push_back (enumChoice ("harmonySourceChoice", "Akkordquelle (Fest / Extern / Auto-Scale)", &E::harmonySource, 3));
        list.push_back (toggle ("autoScaleLock", "Lock Scale (Auto-Scale)", &E::autoScaleLock));
        list.push_back (toggle ("pentaSustain", "Ton halten", &E::pentaSustain));   // id of 1.3 ("Pentatonik-Ton halten")
        list.push_back (toggle ("triad", "Akkorde", &E::triad));
        {
            // A new voicing starts with its own voices: what was added to the previous one is not carried over.
            Param p = choice ("voicing", "Voicing", &E::voicing, 0, vm::scale::kVoicingCount);
            const auto setVoicing = p.set;
            p.set = [setVoicing] (AppSettings& s, double v)
            {
                const int before = s.engine.voicing;
                setVoicing (s, v);
                if (s.engine.voicing != before)
                {
                    s.engine.smartVoicing = false;
                    s.engine.voicingEdited = false;
                    s.engine.voicingVoices = vm::scale::presetMask (s.engine.voicing);
                }
            };
            list.push_back (p);
        }
        list.push_back (toggle ("smartVoicing", "Smart Voicing", &E::smartVoicing));
        {
            // Keep the 2.6 CC ranges. Each old choice now allows one extension.
            using C = vm::SmartChord;
            Param p = enumChoice ("smartChord", "Smart Voicing – Einzelfreigabe (2.6)", &E::smartChord, (int) C::Power);
            p.get = [] (const AppSettings& a) {
                const auto& s = a.engine;
                return (double) (int) (s.smartSus2 ? C::Sus2 : s.smartSus4 ? C::Sus4 : s.smartSeventh ? C::Seventh
                                       : s.smartNinth ? C::Ninth : s.smartAdd9 ? C::Add9 : C::Triad);
            };
            p.set = [] (AppSettings& a, double v) {
                auto& s = a.engine;
                const auto choice = static_cast<C> (juce::roundToInt (v));
                s.smartSus2 = choice == C::Sus2;
                s.smartSus4 = choice == C::Sus4;
                s.smartSeventh = choice == C::Seventh;
                s.smartNinth = choice == C::Ninth;
                s.smartAdd9 = choice == C::Add9;
            };
            list.push_back (p);
        }
        {
            Param p = action ("smartPower", "Smart Voicing – Powerchord");
            p.kind = Param::Kind::Toggle;
            p.get = [] (const AppSettings& a) { return a.engine.smartChord == vm::SmartChord::Power ? 1.0 : 0.0; };
            p.set = [] (AppSettings& a, double v) { a.engine.smartChord = v >= 0.5 ? vm::SmartChord::Power : vm::SmartChord::Triad; };
            list.push_back (p);
        }
        {
            Param p = action ("smartMelodyTop", "Smart Voicing – Oberstimme (2.6)");
            p.kind = Param::Kind::Toggle;
            p.get = [] (const AppSettings& a) { return a.engine.smartRole == vm::SmartRole::Top ? 1.0 : 0.0; };
            p.set = [] (AppSettings& a, double v) {
                if (v >= 0.5 || a.engine.smartRole == vm::SmartRole::Top)
                    a.engine.smartRole = v >= 0.5 ? vm::SmartRole::Top : vm::SmartRole::Root;
            };
            list.push_back (p);
        }
        list.push_back (enumChoice ("smartRole", "Smart Voicing – Melodierolle", &E::smartRole, (int) vm::SmartRole::Count));
        list.push_back (toggle ("smartSus2", "Smart Voicing – sus2", &E::smartSus2));
        list.push_back (toggle ("smartSus4", "Smart Voicing – sus4", &E::smartSus4));
        list.push_back (toggle ("smartSeventh", "Smart Voicing – 7", &E::smartSeventh));
        list.push_back (toggle ("smartNinth", "Smart Voicing – 7/9", &E::smartNinth));
        list.push_back (toggle ("smartAdd9", "Smart Voicing – add9", &E::smartAdd9));
        list.push_back (choice ("smartColour", "Smart Voicing – Klangfarbe", &E::smartColour, 0, 101));
        list.push_back (toggle ("smartBass", "Smart Voicing – Grundton im Bass", &E::smartBass));
        {
            Param low = choice ("smartLow", "Smart Voicing – Tiefster Ton", &E::smartLow, 0, 128);
            Param high = choice ("smartHigh", "Smart Voicing – Höchster Ton", &E::smartHigh, 0, 128);
            low.set = [] (AppSettings& a, double v) { a.engine.smartLow = juce::jlimit (0, a.engine.smartHigh, juce::roundToInt (v)); };
            high.set = [] (AppSettings& a, double v) { a.engine.smartHigh = juce::jlimit (a.engine.smartLow, 127, juce::roundToInt (v)); };
            list.push_back (low);
            list.push_back (high);
        }
        list.push_back (toggle ("smartLeading", "Smart Voicing – Stimmführung", &E::smartLeading));
        list.push_back (toggle ("smartDrop2", "Smart Voicing – Drop-2", &E::smartDrop2));
        list.push_back (toggle ("smartDynamics", "Smart Voicing – Dynamik", &E::smartDynamics));
        list.push_back (range ("smartThresholdDb", "Smart Voicing – RMS-Schwelle", &E::smartThresholdDb, -60.0, 0.0, 1.0));
        list.push_back (enumChoice ("harmonyMode", "Akkordmodus", &E::harmonyMode, 2));
        list.push_back (enumChoice ("chordMode", "Akkordmodus (Externe Akkorde)", &E::chordMode, 4));
        list.push_back (choice ("triadChannel", "Akkordkanal", &E::triadChannel, 1, 16));
        list.push_back (range ("harmonyOffset", "MIDI · Akkord-Offset", &E::harmonyOffset, -0.5, 0.0, 0.01));
        {
            auto mode = toggle ("rootInHarmony", "MIDI · Solo + Akkorde", &E::rootInHarmony);
            mode.get = [] (const AppSettings& s) { return s.engine.midiIncludesSolo() ? 1.0 : 0.0; };
            list.push_back (mode);
        }
        {
            auto mode = toggle ("audioChordsWithSolo", "Audio · Solo + Akkorde", &E::audioChordsWithSolo);
            mode.get = [] (const AppSettings& s) { return s.engine.audioIncludesSolo() ? 1.0 : 0.0; };
            list.push_back (mode);
            auto offset = range ("audioChordsOffset", "Audio · Akkord-Offset", &E::audioChordsOffset, -0.5, 0.0, 0.01);
            offset.get = [] (const AppSettings& s)
            {
                return double (s.engine.splitChordChannels ? s.engine.audioChordsOffset : s.engine.harmonyOffset);
            };
            list.push_back (offset);
        }
        list.push_back (toggle ("glissLock", "Glissando-Sperre", &E::glissLock));                   // 2.2
        list.push_back (lane ("midiMain", "MIDI Solo", &E::midiMain));
        list.push_back (lane ("midiHarmony", "MIDI Akkorde", &E::midiHarmony));
        list.push_back (lane ("audioSolo", "Audio Solo", &E::audioSolo));
        list.push_back (lane ("audioHarmony", "Audio Akkorde", &E::audioHarmony));
        list.push_back (range ("harmonyGain", "Akkordpegel (Audio)", &E::harmonyGainDb, -60.0, 6.0, 0.5));
        list.push_back (range ("harmonyTrim", "Harmonizer-Eingang (Trim)", &E::harmonyTrimDb, -24.0, 12.0, 0.5));   // 2.2
        list.push_back (toggle ("dropVoicing", "Drop-Voicing (Audio)", &E::dropVoicing));
        list.push_back (range ("ensemble", "Ensemble-Entkopplung", &E::ensemble, 0.0, 1.0, 0.01));
        list.push_back (range ("harmonyPitchSmoothing", "Tonh\xc3\xb6hen-Gl\xc3\xa4ttung (Audio)", &E::harmonyPitchSmoothing, 0.0, 1.0, 0.01));   // 2.3
        list.push_back (range ("piezoTame", "Piezo Harshness Tame (Audio)", &E::piezoTame, 0.0, 1.0, 0.01));        // 2.4
        list.push_back (range ("lowPresenceDb", "Low-String Presence (Audio)", &E::lowPresenceDb, 0.0, 6.0, 0.5)); // 2.4
        list.push_back (toggle ("dryKill", "Nur Akkordstimmen (Wet)", &E::dryKill));   // id of 1.5 ("Dry-Kill")
        {
            Param pedal = toggle ("freezeSolo", "Freeze Solo", &E::freezeSolo);
            pedal.momentary = true;
            list.push_back (pedal);
        }
        list.push_back (toggle ("freezeSoloStepMode", "Freeze Solo · Step-Modus", &E::freezeSoloStepMode));
        list.push_back (range ("freezeSoloGraceMs", "Freeze Solo · Mute-Toleranz", &E::freezeSoloGraceMs, 0.0, 300.0, 1.0));
        {
            Param pedal = toggle ("freezeHarmony", "Freeze Akkorde", &E::freezeHarmony);
            pedal.momentary = true;
            list.push_back (pedal);
        }
        list.push_back (toggle ("artifactGate", "Audio · Krächzfilter", &E::artifactGate));
        list.push_back (toggle ("artifactRumble", "Audio · Rumpelsperre", &E::artifactRumble));
        list.push_back (range ("artifactStrength", "Audio · Krächzfilter · Stärke", &E::artifactStrength, 0, 1, 0.01));
        list.push_back (range ("artifactThreshold", "Audio · Krächzfilter · Schwelle", &E::artifactThreshold, 0, 1, 0.01));
        list.push_back (action ("presetNext", "N\xc3\xa4" "chstes Preset"));
        list.push_back (action ("presetPrevious", "Vorheriges Preset"));

        {
            // The switch the foot pedal wants: bends on or off.
            Param p;
            p.id = "continuous";
            p.name = "Stufenlos";
            p.kind = Param::Kind::Toggle;
            p.get = [] (const AppSettings& s) { return s.engine.bendMode == vm::BendMode::Continuous ? 1.0 : 0.0; };
            p.set = [] (AppSettings& s, double v) { s.engine.bendMode = v >= 0.5 ? vm::BendMode::Continuous : vm::BendMode::Quantized; };
            list.push_back (p);
        }

        list.push_back (enumChoice ("bendMode", "Bewegung", &E::bendMode, 3));
        list.push_back (range ("vibratoSmoothing", "Vibrato-Gl\xc3\xa4ttung", &E::vibratoSmoothing, 0.0, 1.0, 0.01));

        {
            Param p;
            p.id = "bendRange";
            p.name = "Pitch-Bend-Bereich";
            p.kind = Param::Kind::Choice;
            p.high = SettingsStore::kNumBendRanges - 1;
            p.get = [] (const AppSettings& s) { return (double) SettingsStore::bendRangeIndex (s.engine.bendRangeSemis); };
            p.set = [] (AppSettings& s, double v)
            {
                s.engine.bendRangeSemis = SettingsStore::kBendRanges[juce::jlimit (0, SettingsStore::kNumBendRanges - 1, juce::roundToInt (v))];
            };
            list.push_back (p);
        }

        {
            // Schnell, Normal, Sicher as up to 2.2 (a controller's three ranges, the feedback 0..2).
            // 2.3: "Ganz sicher" counts as Sicher here and stays on while Sicher comes in again (a
            // host resending its value); it has its own switch, "responseCertain".
            Param p;
            p.id = "response";
            p.name = "Ansprache";
            p.kind = Param::Kind::Choice;
            p.high = 2;
            p.get = [] (const AppSettings& s) { return (double) juce::jmin (2, (int) s.engine.response); };
            p.set = [] (AppSettings& s, double v)
            {
                const int index = juce::jlimit (0, 2, juce::roundToInt (v));
                if (index == 2 && s.engine.response == vm::Response::Certain)
                    return;
                s.engine.response = (vm::Response) index;
            };
            list.push_back (p);
        }
        list.push_back (toggle ("octaveAttackGuard", "Anstreich-Schutz", &E::octaveAttackGuard));
        list.push_back (toggle ("octaveSustainGuard", "Oktavsprung-Sperre", &E::octaveSustainGuard));
        list.push_back (enumChoice ("articulation", "Artikulation", &E::articulation, 3));
        list.push_back (toggle ("jumpGuard", "Sprungschutz", &E::jumpGuard));
        list.push_back (toggle ("bleedSuppression", "Leersaiten-D\xc3\xa4mpfung", &E::bleedSuppression));   // 2.3
        list.push_back (range ("bleedStrength", "Leersaiten-D\xc3\xa4mpfung: St\xc3\xa4rke", &E::bleedStrength, 0.0, 1.0, 0.01));   // 2.4
        list.push_back (range ("bleedWindowMs", "Leersaiten-D\xc3\xa4mpfung: Abklingfenster", &E::bleedWindowMs, 100.0, 2500.0, 10.0));
        list.push_back (choice ("bleedRetrigger", "Leersaiten-D\xc3\xa4mpfung: Re-Trigger", &E::bleedRetrigger, 0, 3));
        list.push_back (range ("bridge", "\xc3\x9c" "berbr\xc3\xbc" "ckung", &E::bridgeMs, 0.0, 200.0, 1.0));

        {
            // The two thresholds keep their order: Out never above In.
            Param in = range ("gate", "In-Schwelle", &E::gateDb, -70.0, -20.0, 0.5);
            const auto setIn = in.set;
            in.set = [setIn] (AppSettings& s, double v)
            {
                setIn (s, v);
                s.engine.gateOffDb = juce::jmin (s.engine.gateOffDb, s.engine.gateDb);
            };
            list.push_back (in);

            Param out = range ("gateOff", "Out-Schwelle", &E::gateOffDb, -80.0, -20.0, 0.5);
            const auto setOut = out.set;
            out.set = [setOut] (AppSettings& s, double v)
            {
                setOut (s, v);
                s.engine.gateOffDb = juce::jmin (s.engine.gateOffDb, s.engine.gateDb);
            };
            list.push_back (out);
        }
        list.push_back (range ("gain", "Verst\xc3\xa4rkung", &E::inputGainDb, -12.0, 36.0, 0.5));
        list.push_back (enumChoice ("dynamics", "Dynamik", &E::dynamics, 3));
        list.push_back (enumChoice ("dynamicsTarget", "Dynamik-Ziel", &E::dynamicsTarget, 4));
        list.push_back (range ("dynamicsSmoothing", "Dynamik-Gl\xc3\xa4ttung", &E::dynamicsSmoothingMs, 0.0, 150.0, 1.0));

        {
            Param p;
            p.id = "fixedVelocity";
            p.name = text ("Feste Anschlagst\xc3\xa4rke");
            p.kind = Param::Kind::Range;
            p.low = 1.0;
            p.high = 127.0;
            p.get = [] (const AppSettings& s) { return (double) s.engine.fixedVelocity; };
            p.set = [] (AppSettings& s, double v) { s.engine.fixedVelocity = juce::jlimit (1, 127, juce::roundToInt (v)); };
            list.push_back (p);
        }

        list.push_back (choice ("midiChannel", "MIDI-Kanal", &E::midiChannel, 1, 16));
        list.push_back (toggle ("mpe", "MPE-Modus", &E::mpe));
        list.push_back (choice ("lowestNote", "Tiefster Ton", &E::lowestNote, vm::kAbsLowestNote, 60 - vm::kAbsLowestNote + 1));
        list.push_back (range ("tuning", "Kammerton", &E::a4Hz, 430.0, 450.0, 0.5));

        list.push_back (action ("panic", "Alle Noten aus"));

        // --- 2.1
        {
            // The keyboardist's rig: app-wide, not in presets.
            Param p;
            p.id = "chordLatch";
            p.name = "Akkord halten (Auto-Latch)";
            p.kind = Param::Kind::Toggle;
            p.get = [] (const AppSettings& s) { return s.chordLatch ? 1.0 : 0.0; };
            p.set = [] (AppSettings& s, double v) { s.chordLatch = v >= 0.5; };
            list.push_back (p);
        }
        list.push_back (action ("chordReset", "Akkord zur\xc3\xbc" "cksetzen"));
        list.push_back (action ("padZero", "Kamera: Nullpunkt setzen"));
        list.push_back (action ("padCentre", "Kamera: Totzone mittig setzen"));
        list.push_back (action ("profileNext", "N\xc3\xa4" "chstes Geigen-Preset"));   // 2.2: the profile is the Geigen-Preset
        list.push_back (action ("profilePrevious", "Vorheriges Geigen-Preset"));

        // --- 2.2 (handled in MainComponent like the other actions)
        list.push_back (action ("gestureNod", "Kamera: Kopfnicken an/aus"));
        list.push_back (action ("gestureShake", "Kamera: Kopfsch\xc3\xbctteln an/aus"));
        list.push_back (action ("performanceView", "Performance-Ansicht an/aus"));

        // --- 2.3 (handled in MainComponent like the other actions; they report their state)
        list.push_back (action ("freezeStep", "Freeze Akkorde: Step-Modus an/aus"));
        list.push_back (action ("midiOutputs", "MIDI an/aus"));
        {
            // Keep the second binding ID for saved pedal assignments.
            Param p = toggle ("freezeHarmonyButton", "Akkorde halten (Taster)", &E::freezeHarmony);
            p.momentary = true;
            list.push_back (p);
        }
        {
            // "Ganz sicher" on its own switch: the "response" id keeps the three-way split of 2.2.
            Param p;
            p.id = "responseCertain";
            p.name = text ("Ansprache: Ganz sicher an/aus");
            p.kind = Param::Kind::Toggle;
            p.get = [] (const AppSettings& s) { return s.engine.response == vm::Response::Certain ? 1.0 : 0.0; };
            p.set = [] (AppSettings& s, double v)
            {
                if (v >= 0.5)
                    s.engine.response = vm::Response::Certain;
                else if (s.engine.response == vm::Response::Certain)
                    s.engine.response = vm::Response::Safe;   // off: back to "Sicher"
            };
            list.push_back (p);
        }

        // --- 2.4: the intonation display, app-wide (handled like the other app values)
        {
            Param p;
            p.id = "intonationShow";
            p.name = text ("Intonationsanzeige");
            p.kind = Param::Kind::Toggle;
            p.get = [] (const AppSettings& s) { return s.intonationShow ? 1.0 : 0.0; };
            p.set = [] (AppSettings& s, double v) { s.intonationShow = v >= 0.5; };
            list.push_back (p);
        }
        {
            Param p;
            p.id = "intonationReference";
            p.name = text ("Intonation: Bezug (Temperiert / Rein)");
            p.kind = Param::Kind::Choice;
            p.high = 1;
            p.get = [] (const AppSettings& s) { return (double) s.intonationReference; };
            p.set = [] (AppSettings& s, double v) { s.intonationReference = juce::jlimit (0, 1, juce::roundToInt (v)); };
            list.push_back (p);
        }

        // --- 2.6: the space and grain controls usable from a foot pedal
        list.push_back (range ("freezeGraceMs", "Freeze Akkorde · Mute-Toleranz", &E::freezeGraceMs, 0.0, 300.0, 1.0));
        list.push_back (toggle ("fxAudioSolo", "Effekte · Audio Solo", &E::fxAudioSolo));
        list.push_back (toggle ("fxAudioHarmony", "Effekte · Audio Akkorde", &E::fxAudioHarmony));
        list.push_back (toggle ("fxMidiSolo", "Effekte · MIDI Solo", &E::fxMidiSolo));
        list.push_back (toggle ("fxMidiHarmony", "Effekte · MIDI Akkorde", &E::fxMidiHarmony));
        list.push_back (range ("grainDucking", "Crazy-Grains · Ducking", &E::grainDucking, 0.0, 1.0, 0.01));
        list.push_back (toggle ("hallEnabled", "Diffuser Hall", &E::hallEnabled));
        list.push_back (range ("hallMix", "Hall: Mix", &E::hallMix, 0.0, 1.0, 0.01));
        list.push_back (range ("hallDecaySec", "Hall: Dauer", &E::hallDecaySec, 0.5, 8.0, 0.1));
        list.push_back (toggle ("crazyGrains", "Crazy-Grains", &E::crazyGrains));
        list.push_back (choice ("grainMode", "Crazy-Grains: Modus", &E::grainMode, 0, 5));
        list.push_back (range ("grainTimeMs", "Crazy-Grains: Time", &E::grainTimeMs, 15.0, 500.0, 1.0));
        list.push_back (range ("grainRepeat", "Crazy-Grains: Repeat", &E::grainRepeat, 0.0, 1.0, 0.01));
        list.push_back (range ("grainMix", "Crazy-Grains: Mix", &E::grainMix, 0.0, 1.0, 0.01));
        list.push_back (range ("grainSpace", "Crazy-Grains: Space", &E::grainSpace, 0.0, 1.0, 0.01));
        list.push_back (range ("grainActivity", "Crazy-Grains: Bling-Bling", &E::grainActivity, 0.0, 1.0, 0.01));

        return list;
    }
}

namespace params
{

const std::vector<Param>& all()
{
    static const std::vector<Param> list = build();
    return list;
}

int indexOf (const juce::String& id)
{
    const auto& list = all();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].id == id)
            return (int) i;
    return -1;
}

bool applyMidi (const Param& p, AppSettings& settings, bool isNote, int value)
{
    value = juce::jlimit (0, 127, value);
    const double before = p.get (settings);
    // The old single-choice controller can also clear extra permissions
    // without changing the first one (the value visible to its feedback).
    auto& e = settings.engine;
    if (p.id == "audioChordsOffset" && ! e.audioIncludesSolo()) return false;
    const bool split = ! e.splitChordChannels && (p.id == "harmonyOffset" || p.id == "rootInHarmony"
                       || p.id == "audioChordsWithSolo" || p.id == "audioChordsOffset");
    if (split) e.splitChords (p.id == "harmonyOffset" || p.id == "rootInHarmony");
    const bool replacingList = p.id == "smartChord"
        && (e.smartSus2 + e.smartSus4 + e.smartSeventh + e.smartNinth + e.smartAdd9 > 1);

    switch (p.kind)
    {
        case Param::Kind::Trigger:
            return isNote || value >= 64;

        case Param::Kind::Toggle:
            p.set (settings, isNote ? (before >= 0.5 ? 0.0 : 1.0) : (value >= 64 ? 1.0 : 0.0));
            break;

        case Param::Kind::Choice:
        {
            const int count = juce::roundToInt (p.high) + 1;
            const int index = isNote ? (juce::roundToInt (before) + 1) % count
                                     : juce::jmin (count - 1, value * count / 128);
            p.set (settings, (double) index);
            break;
        }

        case Param::Kind::Range:
            p.set (settings, value == 0 ? p.low : value == 127 ? p.high : p.low + (p.high - p.low) * (double) value / 127.0);
            break;
    }

    const double after = p.get (settings);
    if (p.id == "audioChordsWithSolo" && e.audioChordsWithSolo)
    {
        e.audioSolo = false;
        e.soloExplicit = true;
    }
    return split || replacingList || after < before || after > before;
}

} // namespace params
