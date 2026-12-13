// ViolinMIDI - tests for the calibration changes of 2.2: the example synth
// (core/CalibrationExample.h), the Profimodus double stops in the protocol, the
// open-string hint and the analyzer fixes (the search keeps the current value
// without evidence, re-strikes are no dropouts, runs split at re-bow dips).
//
// Included by test_main.cpp after test_calibration.h (it uses cal:: and check()).
#pragma once

// core/CalibrationExample.h is included at the top of test_main.cpp.

/** The median of the clear pitches VioLogic's own measuring pass hears in a mono signal. */
inline float cal22HeardPitch (const std::vector<float>& audio, double fs, std::vector<int>* notes = nullptr)
{
    cal::Take take;
    take.id.step = cal::Step::openLong;
    take.id.string = 0;
    take.sampleRate = fs;
    take.audio = audio;
    vm::Settings s;
    s.lowestNote = 33;
    const auto rows = cal::measurePass (take, s);
    std::vector<float> pitches;
    for (const auto& r : rows)
        if (r.voiced && r.clarity >= 0.9f && r.levelDb0 > -60.0f)
        {
            pitches.push_back (r.pitch);
            if (notes != nullptr)
            {
                const int n = (int) std::lround (r.pitch);
                if (std::find (notes->begin(), notes->end(), n) == notes->end())
                    notes->push_back (n);
            }
        }
    return cal::detail::median (pitches, -1.0f);
}

void calib22Example()
{
    const double fs = 48000.0;
    // every take of a 7-string protocol with the double stops, and a 4-string one
    for (int strings : { 4, 7 })
    {
        const auto in = cal::Instrument::withStrings (strings);
        const auto takes = cal::protocol (in, true);
        for (const auto& id : takes)
        {
            const int length = cal::exampleLength (id, in, fs);
            if (id.step == cal::Step::silence)
            {
                check (length == 0, "no example for the quiet take");
                continue;
            }
            const std::string name = cal::takeName (id, in);
            check (length >= (int) (2.0 * fs) && length <= (int) (cal::kExampleMaxSec * fs), "%s: example of %.2f s (2 .. 4.5 s)",
                   name.c_str(), length / fs);
            std::vector<float> out ((size_t) length + 100, 0.0f);
            const int n = cal::renderExample (id, in, fs, out.data(), (int) out.size());
            check (n == length, "%s: rendered %d of %d samples", name.c_str(), n, length);
            float peak = 0.0f;
            bool finite = true;
            double energy = 0.0;
            for (int i = 0; i < n; ++i)
            {
                finite = finite && std::isfinite (out[(size_t) i]);
                peak = std::max (peak, std::abs (out[(size_t) i]));
                energy += (double) out[(size_t) i] * out[(size_t) i];
            }
            check (finite, "%s: no NaN or inf", name.c_str());
            check (peak < 1.0f && peak <= cal::kExamplePeak + 1.0e-4f && peak > 0.02f, "%s: peak %.3f (audible, below the limit)",
                   name.c_str(), (double) peak);
            check (std::sqrt (energy / std::max (n, 1)) > 0.005, "%s: the example sounds", name.c_str());

            // fix round 2.2: the example plays what the take wants - the strokes or notes it counts and the
            // sustain it waits for - and played as heard it completes the take
            const cal::Goal goal = cal::goalFor (id, in);
            const auto plan = cal::examplePlan (id, in);
            double held = 0.0;
            for (const auto& note : plan.notes)
                held = std::max (held, note.off - note.on);
            if (id.step == cal::Step::doubleStop && ! plan.notes.empty())
                held = plan.notes.back().off - plan.notes.front().on;   // one double stop after the other
            check ((int) plan.notes.size() >= goal.notes && (goal.sustainSec <= 0.0f || held >= (double) goal.sustainSec + 0.2),
                   "%s: %zu notes for %d wanted, %.2f s held for %.1f s", name.c_str(), plan.notes.size(), goal.notes, held,
                   (double) goal.sustainSec);
            out.resize ((size_t) n + (size_t) fs, 0.0f);   // then a second of silence
            for (float noise : { -120.0f, -80.0f })
            {
                cal::LiveCounter counter;
                counter.begin (id, in, fs, noise);
                counter.push (out.data(), (int) out.size());
                const auto& p = counter.progress();
                check (p.done && p.wrongNotes == 0, "%s: the example completes its take (noise %.0f: %d of %d notes, %.2f of %.1f s, %d wrong)",
                       name.c_str(), (double) noise, p.notes, p.needed, (double) p.sustainSec, (double) goal.sustainSec, p.wrongNotes);
            }
        }
    }

    // the pitch: VioLogic's own measuring pass hears the open string, down to B-flat 1
    for (int strings : { 4, 5, 6, 7 })
    {
        const auto in = cal::Instrument::withStrings (strings);
        for (int s = 0; s < strings; ++s)
        {
            cal::TakeId id;
            id.step = cal::Step::openLong;
            id.string = s;
            std::vector<float> out ((size_t) cal::exampleLength (id, in, fs));
            cal::renderExample (id, in, fs, out.data(), (int) out.size());
            const float heard = cal22HeardPitch (out, fs);
            check (std::abs (heard - (float) in.open[s]) < 0.3f, "%d strings, step 1 on %d: heard %.2f", strings, in.open[s], (double) heard);
        }
    }

    // a run: the notes of the first position on the string, as the step's goal wants them
    {
        const auto in = cal::Instrument::withStrings (4);
        for (cal::Step st : { cal::Step::runLegato, cal::Step::runDetache, cal::Step::runStaccato })
        {
            cal::TakeId id;
            id.step = st;
            id.string = 1;   // D
            std::vector<float> out ((size_t) cal::exampleLength (id, in, fs));
            cal::renderExample (id, in, fs, out.data(), (int) out.size());
            std::vector<int> notes;
            cal22HeardPitch (out, fs, &notes);
            const cal::Goal g = cal::goalFor (id, in);
            int inRange = 0;
            for (int n : notes)
                inRange += (float) n >= g.lowNote && (float) n <= g.highNote ? 1 : 0;
            check (inRange >= 5 && std::find (notes.begin(), notes.end(), 62) != notes.end()
                   && std::find (notes.begin(), notes.end(), 69) != notes.end(),
                   "step %d on D: %d notes heard in the goal's range (D4 and A4 among them)", (int) st, inRange);
        }
    }

    // the style: staccato strokes are short with silence between, legato has none
    {
        const auto in = cal::Instrument::withStrings (4);
        const auto quietShare = [&] (cal::Step st)
        {
            cal::TakeId id;
            id.step = st;
            id.string = 0;
            std::vector<float> out ((size_t) cal::exampleLength (id, in, fs));
            const int n = cal::renderExample (id, in, fs, out.data(), (int) out.size());
            // 5 ms windows between the first and the last note that are 30 dB under the peak
            const int w = (int) (0.005 * fs);
            float peak = 0.0f;
            for (float x : out)
                peak = std::max (peak, std::abs (x));
            int quiet = 0, all = 0;
            for (int a = (int) (0.2 * fs); a + w < n - (int) (0.5 * fs); a += w)
            {
                double e = 0.0;
                for (int i = a; i < a + w; ++i)
                    e += (double) out[(size_t) i] * out[(size_t) i];
                ++all;
                quiet += std::sqrt (e / w) < peak * 0.0316 ? 1 : 0;
            }
            return all > 0 ? (double) quiet / all : 0.0;
        };
        const double legato = quietShare (cal::Step::runLegato), staccato = quietShare (cal::Step::runStaccato);
        check (legato < 0.02 && staccato > 0.3, "legato %.2f vs staccato %.2f of the time quiet", legato, staccato);
    }

    // deterministic, and the double stops sound two notes
    {
        const auto in = cal::Instrument::withStrings (5);
        cal::TakeId id;
        id.step = cal::Step::doubleStop;
        id.variant = 0;
        std::vector<float> a ((size_t) cal::exampleLength (id, in, fs)), b (a.size());
        cal::renderExample (id, in, fs, a.data(), (int) a.size());
        cal::renderExample (id, in, fs, b.data(), (int) b.size());
        check (a == b, "the same example twice: identical");
        const auto plan = cal::examplePlan (id, in);
        check (plan.notes.size() == 1 && plan.notes[0].note == 62.0f && plan.notes[0].note2 == 69.0f, "double stop: D4 + A4");
        std::vector<float> small (1000, 0.0f);
        check (cal::renderExample (id, in, fs, small.data(), (int) small.size()) == 1000, "cut at the capacity");
    }
}

void calib22Protocol()
{
    const auto in = cal::Instrument::withStrings (4);
    const auto normal = cal::protocol (in);
    const auto pro = cal::protocol (in, true);
    // 2.4: the 3rd position (Step value 9) is step 8 on the page, the double stops step 9
    check (pro.size() == normal.size() + 3 && cal::lastStep (normal) == 9 && cal::lastStep (pro) == 9
           && cal::stepCount (normal) == 8 && cal::stepCount (pro) == 9,
           "Profimodus: three double-stop takes, step 8 (%zu vs %zu)", pro.size(), normal.size());
    check (cal::takeName (pro.back(), in) == "s8-doppel-terz-sexte" && cal::takeName (pro[pro.size() - 3], in) == "s8-doppel-quinte",
           "double-stop names");
    const auto oct = cal::doubleStopOf (pro[pro.size() - 2], in);
    check (oct.count == 1 && oct.low[0] == 55 && oct.high[0] == 67, "the octave: G3 + G4");
    check (cal::instruction (pro.back(), in).find ("Sexte") != std::string::npos, "step 8 instruction");

    // the flow ends after step 8 in Profimodus, after step 7 otherwise
    for (int mode = 0; mode < 2; ++mode)
    {
        cal::detail::TakeFlow f;
        f.reset (mode == 1 ? pro : normal);
        f.start();
        int steps = 0;
        for (int guard = 0; guard < 200 && ! f.complete(); ++guard)
        {
            while (f.current() >= 0)
                f.finishCurrent();
            if (! f.complete() && f.next())
                ++steps;
        }
        check (f.complete() && steps == (mode == 1 ? 9 : 8), "mode %d: complete after %d steps", mode, steps);   // 2.4: + the 3rd position
    }

    // the live counter: a double stop counts as a steady tone, whatever note the detector follows
    {
        const double fs = 48000.0;
        Synth s (fs, 31);
        const auto sig = s.render ({ rest (0.3), tone (50, 3.6, -20.0, 0.03), rest (0.3) }, Timbre());   // the common period of D4 + A4
        cal::LiveCounter lc;
        lc.begin (pro[pro.size() - 3], in, fs, -85.0f);
        for (size_t pos = 0; pos < sig.samples.size(); pos += 512)
            lc.push (sig.samples.data() + pos, (int) std::min<size_t> (512, sig.samples.size() - pos));
        check (lc.progress().done && lc.progress().wrongNotes == 0, "double stop: done (%.1f s), no wrong notes (%d)",
               (double) lc.progress().sustainSec, lc.progress().wrongNotes);
    }

    // the hint of the open-string steps: nothing but the open string
    {
        cal::TakeId g2;
        g2.step = cal::Step::openShort;
        g2.string = 0;
        cal::Progress p;
        p.wrongNotes = 1;
        p.heardPitch = 57.0f;
        const auto hint = cal::hintText (p, g2, in);
        check (hint.find ("Nur die leere G-Saite") != std::string::npos, "open-string hint: %s", hint.c_str());
        check (cal::instruction (g2, in).find ("Nur die leere Saite") != std::string::npos, "open-string instruction");
        cal::TakeId run;
        run.step = cal::Step::runLegato;
        run.string = 0;
        check (cal::hintText (p, run, in).find ("Nur die leere") == std::string::npos, "no such hint on a run");
    }
}

void calib22Search()
{
    const auto run = [] (std::vector<int> errors, float current, cal::Limit& limit)
    {
        std::vector<float> cands;
        for (size_t i = 0; i < errors.size(); ++i)
            cands.push_back ((float) (10 * (i + 1)));
        const auto errorsFor = [&] (float v)
        {
            const int i = (int) std::lround (v / 10.0f) - 1;
            return i >= 0 && i < (int) errors.size() && std::abs (v - 10.0f * (float) (i + 1)) < 0.01f ? errors[(size_t) i] : errors.back();
        };
        return cal::pickSmallestMinimal (cands, errorsFor, 1, limit, nullptr, current);
    };
    cal::Limit limit = cal::Limit::none;
    // the parameter changes nothing: the current value stays (it was lowered 60 -> 20 before)
    float v = run ({ 3, 3, 3, 3, 3, 3 }, 60.0f, limit);
    check (std::abs (v - 60.0f) < 0.01f && limit == cal::Limit::high, "errors everywhere alike: keeps 60 (%.0f)", (double) v);
    v = run ({ 3, 3, 3, 3 }, 25.0f, limit);
    check (std::abs (v - 25.0f) < 0.01f, "a current value between the candidates stays (%.0f)", (double) v);
    // a value with fewer errors wins, with the margin step
    v = run ({ 4, 3, 2, 1, 0, 0 }, 20.0f, limit);
    check (std::abs (v - 60.0f) < 0.01f && limit == cal::Limit::none, "fewer errors further up: 60 (%.0f)", (double) v);
    // errors remain: a protection is never lowered
    v = run ({ 1, 2, 3 }, 30.0f, limit);
    check (std::abs (v - 30.0f) < 0.01f && limit == cal::Limit::high, "errors remain: not below 30 (%.0f)", (double) v);
    // measured error-free values are the evidence: the smallest + the margin, also below the current value
    v = run ({ 1, 0, 0, 0, 0, 0 }, 60.0f, limit);
    check (std::abs (v - 30.0f) < 0.01f && limit == cal::Limit::none, "error-free from 20: 30 (%.0f)", (double) v);
    // no current value: as in 2.1
    v = run ({ 3, 3, 3, 3, 3, 3 }, -1.0f, limit);
    check (std::abs (v - 20.0f) < 0.01f, "without a current value the 2.1 rule (%.0f)", (double) v);
}

void calib22Restrikes()
{
    // an open G bowed four times without a gap: the string keeps its clear pitch through each
    // bow change, the level dips 18 dB and comes back
    const double fs = 48000.0;
    const auto in = cal::Instrument::withStrings (4);
    std::vector<Segment> segs = { rest (0.3) };
    for (int k = 0; k < 4; ++k)
    {
        Segment hold = tone (55, 0.45, -20.0, k == 0 ? 0.02 : 0.0);
        segs.push_back (hold);
        if (k < 3)
        {
            Segment down = tone (55, 0.03, -20.0, 0.0);
            down.levelEndDb = -38.0;
            Segment up = tone (55, 0.03, -38.0, 0.0);
            up.levelEndDb = -20.0;
            segs.push_back (down);
            segs.push_back (up);
        }
    }
    segs.push_back (rest (0.4));
    Synth s (fs, 41);
    Timbre timbre;
    timbre.bowNoiseDb = -60.0;
    const auto sig = s.render (segs, timbre);

    cal::Take take;
    take.id.step = cal::Step::openShort;
    take.id.string = 0;
    take.sampleRate = fs;
    take.audio = sig.samples;
    vm::Settings before;
    before.lowestNote = 54;
    before.releaseMs = 240.0f;   // the player's ringing: the detection runs leave it out
    before.overlapMs = 110.0f;
    const auto rows = cal::measurePass (take, before);
    const auto refs = cal::referenceNotes (rows, take, in, -85.0f);
    check (refs.size() == 4, "four strokes in one clear run: %zu reference notes", refs.size());

    vm::Settings candidate = cal::detail::probeBase (before, 54);
    candidate.gateDb = -60.0f;
    candidate.gateOffDb = -66.0f;
    const auto d = cal::detail::evaluateDetail (take, refs, candidate, nullptr);
    check (d.pitchDropouts == 0 && d.m.dropouts == 0, "re-strikes are no dropouts: %d dropouts, %d re-strikes, %d missed re-bows",
           d.m.dropouts, d.restrikes, d.m.missedRetriggers);
}

/** Fix round 2.2: the calibrated level per string reaches the Geigen-Preset and stays there (save ->
    settings file -> profile -> reload -> a Sound-Preset load), report.json files it under the profile,
    and a Sound-Preset with Double-String on does not change what the calibration measures. */
void calib22LevelCurve()
{
    namespace sf = vm::settingsfile;
    const auto sameNear = [] (const vm::Curve& a, const vm::Curve& b)
    {
        bool same = a.count == b.count;
        for (int i = 0; same && i < a.count; ++i)
            same = std::abs (a.x[i] - b.x[i]) < 1.0e-4f && std::abs (a.y[i] - b.y[i]) < 1.0e-4f;
        return same;
    };

    // neutralised and the probes switch Double-String off (its restrictions would hide what is measured)
    vm::Settings ds;
    ds.doubleString = true;
    ds.jumpGuard = true;
    check (! cal::neutralised (ds).doubleString && ! cal::detail::probeBase (ds, 55).doubleString,
           "neutralised and probeBase: doubleString off");
    check (cal::neutralised (ds).jumpGuard, "neutralised keeps the jump guard the search starts from");

    // G and D with the harmony on; the loaded Sound-Preset has Double-String on and the Geigen-Preset an
    // old level curve; a double stop is recorded too (Profimodus step 8, only stored)
    vm::Settings before;
    before.triad = true;
    before.doubleString = true;
    const vm::Curve old = vm::curve::make ({ { 55.0f, 6.0f }, { 62.0f, -5.0f } });
    before.harmonyLevelCurve = old;
    auto in = calSoundSession (false, before);
    {
        cal::Take dsTake;
        dsTake.id.step = cal::Step::doubleStop;
        dsTake.id.variant = 2;
        dsTake.sampleRate = 48000.0;
        dsTake.audio.assign ((size_t) cal::exampleLength (dsTake.id, in.instrument, 48000.0), 0.0f);
        cal::renderExample (dsTake.id, in.instrument, 48000.0, dsTake.audio.data(), (int) dsTake.audio.size());
        in.takes.push_back (dsTake);
    }
    const auto r = calRun (in);
    check (r.ok && r.soundMeasured, "the session is analysed");

    // Double-String in the Sound-Preset changes nothing: the same values as without it
    cal::Inputs inOff = in;
    inOff.before.doubleString = false;
    const auto rOff = calRun (inOff);
    check (r.soundVoices == 2 && rOff.soundVoices == 2, "the harmonizer is measured with its 2 voices, not the octave shifter (%d / %d)",
           r.soundVoices, rOff.soundVoices);
    check (vm::sameProfileValues (r.detectionAfter, rOff.detectionAfter) && r.soundAfter.level == rOff.soundAfter.level
               && r.soundAfter.formant == rOff.soundAfter.formant && std::abs (r.soundAfter.harmonyGainDb - rOff.soundAfter.harmonyGainDb) < 1.0e-6f
               && r.after.notes == rOff.after.notes && r.findings.size() == rOff.findings.size(),
           "Double-String in the Sound-Preset: the same result as without it");

    // the measured curve: one point per played string, carried by the profile values too
    const auto* g = calChange (r, "harmonyLevelCurve@55");
    const auto* d = calChange (r, "harmonyLevelCurve@62");
    check (g != nullptr && g->measured && d != nullptr && d->measured && r.soundAfter.level.count == 2,
           "the level is measured on G and D (%d points)", r.soundAfter.level.count);
    check (! sameNear (r.soundAfter.level, old), "the measured curve differs from the old one (G %.1f, D %.1f dB)",
           (double) vm::curve::value (r.soundAfter.level, 55.0f), (double) vm::curve::value (r.soundAfter.level, 62.0f));
    check (r.detectionAfter.levelCurve == r.soundAfter.level && r.detectionBefore.levelCurve == old,
           "detectionAfter (the Geigen-Preset) carries the measured curve, detectionBefore the old one");

    // "Speichern": saveDetection, then saveSound (and the old order gives the same curve now)
    vm::Settings live = before;
    r.detectionAfter.applyTo (live);
    r.soundAfter.applyTo (live);
    vm::Settings oldOrder = before;
    r.soundAfter.applyTo (oldOrder);
    r.detectionAfter.applyTo (oldOrder);
    check (live.harmonyLevelCurve == r.soundAfter.level && oldOrder.harmonyLevelCurve == r.soundAfter.level,
           "after saving the engine has the measured curve, in either order");

    // the settings file and the Geigen-Preset written from it (MainComponent::saveSettings)
    vm::Settings disk;
    check (sf::fromText (sf::toText (live), disk) && sameNear (disk.harmonyLevelCurve, r.soundAfter.level), "the settings file holds the curve");
    vm::ProfileList profiles;
    const int id = profiles.add ("Meine Geige", vm::ProfileValues::of (before, 0.06f));
    profiles.setActive (id);
    profiles.updateActive (vm::ProfileValues::of (disk, 0.06f));
    check (profiles.activeProfile() != nullptr && sameNear (profiles.activeProfile()->values.levelCurve, r.soundAfter.level),
           "the Geigen-Preset holds the measured curve");

    // the next start: the profile applied to the engine; then a Sound-Preset is loaded
    vm::Settings next;
    profiles.activeProfile()->values.clamped().applyTo (next);
    check (sameNear (next.harmonyLevelCurve, r.soundAfter.level), "after a reload the engine has the measured curve");
    vm::Settings preset;
    preset.harmonyLevelCurve = vm::curve::flat (-3.0f);
    vm::keepOnPresetLoad (preset, next);
    check (sameNear (preset.harmonyLevelCurve, r.soundAfter.level), "a Sound-Preset load keeps the Geigen-Preset's curve");

    // "Zuruecksetzen": the values from before bring the old curve back
    vm::Settings reverted = live;
    r.detectionBefore.applyTo (reverted);
    r.soundBefore.applyTo (reverted);
    check (reverted.harmonyLevelCurve == old, "Zuruecksetzen brings the old curve back");

    // report.json: the level per string is filed under the profile, the double stop names its variant
    const std::string dir = cal::detail::temporaryFolder ("viologic-calib22-level");
    cal::ExportInfo info;
    check (cal::writeReportJson (dir, in, r, info, "saved"), "report.json written");
    const std::string json = calReadFile (dir + "/report.json");
    CalJson parsed (json);
    check (parsed.parse(), "report.json is valid JSON");
    int levelRows = 0, levelInProfile = 0, soundInPreset = 0;
    for (size_t at = json.find ("{\"key\":\""); at != std::string::npos; at = json.find ("{\"key\":\"", at + 1))
    {
        const std::string row = json.substr (at, json.find ('}', at) - at);
        const bool profileScope = row.find ("\"scope\":\"profile\"") != std::string::npos;
        if (row.find ("\"key\":\"harmonyLevelCurve@") != std::string::npos)
        {
            ++levelRows;
            levelInProfile += profileScope ? 1 : 0;
        }
        if (row.find ("\"key\":\"formantCurve@") != std::string::npos || row.find ("\"key\":\"harmonyGainDb\"") != std::string::npos)
            soundInPreset += profileScope ? 0 : 1;
    }
    check (levelRows == 4 && levelInProfile == levelRows, "the level per string has scope profile (%d of %d)", levelInProfile, levelRows);
    check (soundInPreset >= 2, "formant and harmony level stay scope preset (%d)", soundInPreset);
    check (json.find ("\"id\":\"s8-doppel-terz-sexte\",\"step\":8") != std::string::npos
               && json.find ("\"variant\":2,\"file\":\"audio/s8-doppel-terz-sexte.wav\"") != std::string::npos,
           "the double stop has its variant in report.json");
    check (cal::detail::removeFolder (dir), "the temporary folder is gone");
}
