// ViolinMIDI - tests for the automatic calibration (2.1, core/Calibration.h,
// core/CalibrationReport.h): the protocol, the live counter, every derived
// value on synthetic sessions with injected problems, the harmonizer part, the
// report folder and the determinism of the analysis. The long end-to-end run
// only with --long.
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// Calibration.h and CalibrationReport.h are included at its top.
#pragma once

namespace cal = vm::calib;

//==============================================================================
// A synthetic calibration session: every take of the protocol rendered with the
// test synth, with problems injected on request.

struct CalOptions
{
    double fs = 48000.0;
    double levelDb = -20.0;                 ///< the tone level (forte in step 1)
    double pianoDb = -12.0;                 ///< the legato runs (piano), relative to levelDb
    double noiseDb = -80.0;                 ///< the floor noise of every take
    std::vector<cal::Step> steps;           ///< the steps to play (empty: all); the rest is skipped
    std::vector<int> strings;               ///< the strings to play (empty: all)
    bool squeaks = false;                   ///< every bow start: an octave squeak (weak fundamental and odd harmonics)
    double squeakMs = 30.0;
    double squeakFundamental = 0.0;         ///< Timbre::fundamentalGain during a squeak
    double squeakOdd = 0.05;                ///< Timbre::oddGain during a squeak: the string flips to its second mode
    bool flips = false;                     ///< runs: the string flips to its octave in the middle of every other note
    double flipMs = 15.0;
    double flipFundamental = 0.0, flipOdd = 0.05;   ///< the timbre of a flip
    bool scratch = false;                   ///< long notes: a stretch of bow noise without a tone in the middle
    double scratchMs = 25.0;
    bool blips = false;                     ///< runs: 30 ms at +7 semitones 40 ms after some note starts
    bool tails = false;                     ///< open strokes ring on at -6 dB, decaying 30 dB/s
    bool piezo = false;                     ///< a pickup resonance: +12 dB, Q 4 at 3.2 kHz
    bool clip = false;                      ///< step 1 of the lowest string reaches full scale
    double detuneCents[cal::kMaxStrings] = {};
    double stringLevel[cal::kMaxStrings] = {};   ///< per string, added to levelDb
    unsigned seed = 1;
};

/** The notes of a run on the string `open`: stepwise up and down, within [open, open + 10]. */
inline std::vector<int> calRunNotes (int open)
{
    std::vector<int> n;
    for (int d : { 0, 2, 4, 5, 7, 9, 10, 9, 7, 5, 4, 2, 0 })
        n.push_back (open + d);
    return n;
}

inline std::vector<int> calHighNotes()
{
    return { 81, 83, 84, 86, 88, 86, 84, 83, 81, 79, 81 };
}

inline void calPeaking (std::vector<float>& x, double fs, double hz, double gainDb, double q)
{
    const double A = std::pow (10.0, gainDb / 40.0), w0 = 2.0 * kPi * hz / fs, al = std::sin (w0) / (2.0 * q), c = std::cos (w0);
    const double b0 = 1 + al * A, b1 = -2 * c, b2 = 1 - al * A, a0 = 1 + al / A, a1 = -2 * c, a2 = 1 - al / A;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (float& v : x)
    {
        const double y = (b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
        x2 = x1; x1 = v; y2 = y1; y1 = y;
        v = (float) y;
    }
}

/** One take of the protocol as audio. */
inline cal::Take calRenderTake (const cal::TakeId& id, const cal::Instrument& in, const CalOptions& o, unsigned seed)
{
    cal::Take take;
    take.id = id;
    take.sampleRate = o.fs;
    const int s = id.string;
    const int open = id.step == cal::Step::eHigh ? 76 : (s >= 0 ? in.open[s] : 0);
    const double detune = s >= 0 ? o.detuneCents[s] / 100.0 : 0.0;
    const double level = o.levelDb + (s >= 0 ? o.stringLevel[s] : 0.0);
    const double piano = level + o.pianoDb;

    std::vector<Segment> segs;
    std::vector<double> bowStarts, longMiddles, flipStarts;
    double t = 0.0;
    const auto push = [&segs, &t] (const Segment& g) { segs.push_back (g); t += g.duration; };
    const auto bowStart = [&bowStarts, &t] { bowStarts.push_back (t); };

    const auto strokeTail = [&] (double gap, double note)
    {
        if (o.tails)
        {
            Segment tail = tone (note, gap, level - 6.0, 0.0);
            tail.decayDbPerSec = 30.0;
            push (tail);
        }
        else
            push (rest (gap));
    };

    const auto run = [&] (const std::vector<int>& notes, int kind, double lvl)
    {
        // kind 0 legato, 1 detache, 2 staccato
        push (rest (0.3));
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const double n = notes[i] + detune;
            const bool blip = o.blips && i % 3 == 1 && i + 1 < notes.size();
            const double len = kind == 0 ? 0.35 : (kind == 1 ? 0.28 : 0.12);
            if (kind != 0 || i == 0)
                bowStart();
            if (kind == 0 && i > 0)
                push (slide (notes[i - 1] + detune, n, 0.02, lvl));
            if (blip)
            {
                push (tone (n, 0.04, lvl, kind == 0 && i > 0 ? 0.0 : 0.015));
                push (tone (n + 7.0, 0.03, lvl, 0.0));
                push (tone (n, len - 0.07, lvl, 0.0));
            }
            else
            {
                if (o.scratch && kind != 2 && len >= 0.25)
                    longMiddles.push_back (t + 0.5 * len);
                if (o.flips && kind != 2 && i % 2 == 1)
                    flipStarts.push_back (t + 0.5 * len);
                push (tone (n, len, lvl, kind == 0 && i > 0 ? 0.0 : 0.015));
            }
            if (kind == 1)
                push (rest (0.04));
            if (kind == 2)
                push (rest (0.12));
        }
        push (rest (0.4));
    };

    switch (id.step)
    {
        case cal::Step::silence:
            push (rest (3.5));
            break;
        case cal::Step::openLong:
            push (rest (0.3));
            bowStart();
            if (o.scratch)
                longMiddles.push_back (t + 2.0);
            push (tone (open + detune, 4.0, level, 0.03));
            push (rest (0.6));
            break;
        case cal::Step::openShort:
            push (rest (0.3));
            for (int i = 0; i < 6; ++i)
            {
                bowStart();
                push (tone (open + detune, 0.4, level - 3.0, 0.02));
                strokeTail (0.35, open + detune);
            }
            break;
        case cal::Step::openStaccato:
            push (rest (0.3));
            for (int i = 0; i < 8; ++i)
            {
                bowStart();
                push (tone (open + detune, 0.15, level - 3.0, 0.01));
                strokeTail (0.25, open + detune);
            }
            break;
        case cal::Step::runLegato:   run (calRunNotes (open), 0, piano); break;
        case cal::Step::runDetache:  run (calRunNotes (open), 1, level - 3.0); break;
        case cal::Step::runStaccato: run (calRunNotes (open), 2, level - 3.0); break;
        case cal::Step::eHigh:       run (calHighNotes(), id.variant, id.variant == 0 ? piano : level - 3.0); break;
    }

    Synth synth (o.fs, seed);
    Signal sig = synth.render (segs, Timbre(), o.noiseDb);
    // squeaks and flips: the same render with the string in its second mode, crossfaded in
    const auto modeTwo = [&] (const std::vector<double>& starts, double len, double fundamental, double odd)
    {
        if (starts.empty())
            return;
        Synth synthB (o.fs, seed);
        Timbre weak;
        weak.fundamentalGain = fundamental;
        weak.oddGain = odd;
        const Signal sq = synthB.render (segs, weak, o.noiseDb);
        const double fade = 0.003;
        for (double b : starts)
            for (size_t i = (size_t) (std::max (0.0, b - fade) * o.fs); i < sig.samples.size() && (double) i / o.fs < b + len + fade; ++i)
            {
                const double u = (double) i / o.fs - b;
                const double w = u < 0.0 ? 1.0 + u / fade : (u <= len ? 1.0 : 1.0 - (u - len) / fade);
                sig.samples[i] = (float) (w * sq.samples[i] + (1.0 - w) * sig.samples[i]);
            }
    };
    if (o.squeaks)
        modeTwo (bowStarts, o.squeakMs * 0.001, o.squeakFundamental, o.squeakOdd);
    modeTwo (flipStarts, o.flipMs * 0.001, o.flipFundamental, o.flipOdd);
    if (o.scratch)
    {
        // bow noise in the band the engine listens to (below 5 kHz), as loud as the tone: the
        // level stays, the pitch is gone
        std::mt19937 rng (seed * 31 + 7);
        std::normal_distribution<double> g (0.0, 1.0);
        const double len = o.scratchMs * 0.001, ramp = 0.002;
        vm::Biquad lp1, lp2, hp;
        lp1.setLowpass (o.fs, 2500.0, 0.54119610);
        lp2.setLowpass (o.fs, 2500.0, 1.30656296);
        hp.setHighpass (o.fs, 300.0, 0.70710678);
        for (double m : longMiddles)
        {
            const size_t a = (size_t) ((m - 0.5 * len) * o.fs), b = std::min (sig.samples.size(), (size_t) ((m + 0.5 * len) * o.fs));
            double ms = 0.0;
            for (size_t i = a; i < b; ++i)
                ms += (double) sig.samples[i] * sig.samples[i];
            const double r = std::sqrt (ms / (double) std::max<size_t> (b - a, 1));
            std::vector<double> noise (b - a);
            double nms = 0.0;
            for (size_t i = 0; i < noise.size() + 2400; ++i)
            {
                const double y = hp.process (lp2.process (lp1.process (g (rng))));
                if (i >= 2400)
                {
                    noise[i - 2400] = y;
                    nms += y * y;
                }
            }
            const double scale = r / std::sqrt (nms / (double) std::max<size_t> (noise.size(), 1) + 1.0e-30);
            for (size_t i = a; i < b; ++i)
            {
                const double u = (double) (i - a) / o.fs, v = (double) (b - i) / o.fs;
                const double toneGain = std::max (0.0, 1.0 - std::min (u, v) / ramp);
                sig.samples[i] = (float) (toneGain * sig.samples[i] + (1.0 - toneGain) * scale * noise[i - a]);
            }
        }
    }
    if (o.piezo)
        calPeaking (sig.samples, o.fs, 3200.0, 12.0, 4.0);
    if (o.clip && id.step == cal::Step::openLong && s == 0)
    {
        float peak = 0.0f;
        for (float v : sig.samples)
            peak = std::max (peak, std::abs (v));
        for (float& v : sig.samples)
            v = v / peak;
    }
    take.audio = std::move (sig.samples);
    return take;
}

inline bool calWanted (const CalOptions& o, const cal::TakeId& id)
{
    if (! o.steps.empty() && std::find (o.steps.begin(), o.steps.end(), id.step) == o.steps.end())
        return false;
    if (id.step == cal::Step::silence || o.strings.empty())
        return true;
    return std::find (o.strings.begin(), o.strings.end(), id.string) != o.strings.end();
}

/** The whole protocol of `in` with the options; takes not wanted are skipped. */
inline cal::Inputs calSession (const cal::Instrument& in, const CalOptions& o, const vm::Settings& before = vm::Settings())
{
    cal::Inputs inputs;
    inputs.instrument = in;
    inputs.before = before;
    inputs.measureSound = false;
    const auto list = cal::protocol (in);
    std::vector<cal::Take> takes (list.size());
    std::vector<int> jobs;
    for (size_t i = 0; i < list.size(); ++i)
    {
        takes[i].id = list[i];
        takes[i].sampleRate = o.fs;
        takes[i].skipped = ! calWanted (o, list[i]);
        if (! takes[i].skipped)
            jobs.push_back ((int) i);
    }
    cal::detail::parallelFor ((int) jobs.size(), 4, [&] (int j)
    {
        const size_t i = (size_t) jobs[(size_t) j];
        takes[i] = calRenderTake (list[i], in, o, o.seed * 1000u + (unsigned) i * 17u + 3u);
    });
    inputs.takes = std::move (takes);
    return inputs;
}

inline const cal::Change* calChange (const cal::Result& r, const std::string& key)
{
    for (const auto& c : r.changes)
        if (c.key == key)
            return &c;
    return nullptr;
}

inline bool calHasFinding (const cal::Result& r, const std::string& idPrefix, cal::Verdict v)
{
    for (const auto& f : r.findings)
        if (f.id.rfind (idPrefix, 0) == 0 && f.verdict == v)
            return true;
    return false;
}

inline cal::Result calRun (const cal::Inputs& in, int threads = 4)
{
    cal::Analyzer::Control control;
    return cal::Analyzer::run (in, control, threads);
}

inline void calPrintChanges (const cal::Result& r)
{
    if (! gVerbose)
        return;
    for (const auto& c : r.changes)
        if (c.measured)
            info ("%-20s %8.2f -> %8.2f (wanted %8.2f)%s%s  %s", c.key.c_str(), c.before, c.after, c.wanted,
                  c.changed ? " changed" : "", c.limit == cal::Limit::high ? " LIMIT" : "", c.reason.c_str());
    for (const auto& f : r.findings)
        info ("finding %s [%s] %s", f.id.c_str(), cal::verdictName (f.verdict).c_str(), f.text.c_str());
    info ("metrics before: notes %d missed %d oct %d wrong %d drop %d spur %d retrig %d gliss %d lat %.1f hang %.1f",
          r.before.notes, r.before.missed, r.before.octaveErrors, r.before.wrongNotes, r.before.dropouts, r.before.spurious,
          r.before.missedRetriggers, r.before.glissBlips, (double) r.before.latencyMedianMs, (double) r.before.hangP90Ms);
    info ("metrics after:  notes %d missed %d oct %d wrong %d drop %d spur %d retrig %d gliss %d lat %.1f hang %.1f",
          r.after.notes, r.after.missed, r.after.octaveErrors, r.after.wrongNotes, r.after.dropouts, r.after.spurious,
          r.after.missedRetriggers, r.after.glissBlips, (double) r.after.latencyMedianMs, (double) r.after.hangP90Ms);
}

//==============================================================================
void calibInstrument()
{
    check (vm::calib::kOpenNotes[vm::calib::kMaxStrings - 1] == 76, "the E string is on top");

    struct Case { int lowest, strings, bottom; };
    for (const Case c : { Case { 34, 7, 34 }, Case { 41, 6, 41 }, Case { 48, 5, 48 }, Case { 55, 4, 55 },
                          Case { 50, 4, 55 }, Case { 47, 5, 48 }, Case { 28, 7, 34 }, Case { 60, 4, 55 },
                          Case { 35, 7, 34 }, Case { 36, 6, 41 }, Case { 49, 5, 48 } })
    {
        const auto in = cal::Instrument::fromLowestNote (c.lowest);
        check (in.strings == c.strings && in.lowest() == c.bottom, "lowest note %d: %d strings from %d, expected %d from %d",
               c.lowest, in.strings, in.lowest(), c.strings, c.bottom);
        check (in.open[in.strings - 1] == 76, "lowest note %d: the top string is %d", c.lowest, in.open[in.strings - 1]);
        for (int s = 1; s < in.strings; ++s)
            check (in.open[s] - in.open[s - 1] == 7, "lowest note %d: strings in fifths", c.lowest);
    }
    check (cal::Instrument::withStrings (3).strings == 4 && cal::Instrument::withStrings (9).strings == 7, "4 .. 7 strings");

    for (int n = 4; n <= 7; ++n)
    {
        const auto in = cal::Instrument::withStrings (n);
        const auto p = cal::protocol (in);
        // 2.4: + the 3rd position on every string below E
        check ((int) p.size() == 1 + 6 * n + 3 + (n - 1), "%d strings: %d takes, expected %d", n, (int) p.size(), 1 + 6 * n + 3 + (n - 1));
        check (p.front().step == cal::Step::silence, "the quiet take comes first");
        // steps in order, lowest string first; step 7 three times on the E string
        int lastStep = 0;
        bool ordered = true;
        std::set<std::string> names;
        for (size_t i = 1; i < p.size(); ++i)
        {
            ordered = ordered && (int) p[i].step >= lastStep;
            if ((int) p[i].step == lastStep && p[i].step != cal::Step::eHigh)
                ordered = ordered && p[i].string == p[i - 1].string + 1;
            lastStep = (int) p[i].step;
            names.insert (cal::takeName (p[i], in));
        }
        check (ordered, "%d strings: protocol order", n);
        check (names.size() == p.size() - 1, "%d strings: take names are unique", n);
        const auto& e7c = p[p.size() - (size_t) n];   // 2.4: the 3rd-position takes follow step 7
        check (e7c.step == cal::Step::eHigh && e7c.variant == 2 && e7c.string == n - 1, "step 7c on the E string");
        check (p.back().step == cal::Step::thirdPosition && p.back().string == n - 2, "2.4: the 3rd position last, up to the A string");
    }

    const auto five = cal::Instrument::withStrings (5);
    cal::TakeId id;
    check (cal::takeName (id, five) == "s0-ruhe", "quiet take name");
    id.step = cal::Step::openLong; id.string = 1;
    check (cal::takeName (id, five) == "s1-g", "s1-g: %s", cal::takeName (id, five).c_str());
    id.step = cal::Step::eHigh; id.string = 4; id.variant = 0;
    check (cal::takeName (id, five) == "s7-e-legato", "s7-e-legato: %s", cal::takeName (id, five).c_str());
    id.variant = 1;
    check (cal::takeName (id, five) == "s7-e-detache", "s7-e-detache");
    id.step = cal::Step::runStaccato; id.string = 0; id.variant = 0;
    check (cal::takeName (id, five) == "s6-c", "s6-c");
    id.string = 0;
    check (cal::takeName (id, cal::Instrument::withStrings (7)) == "s6-b", "B-flat string: s6-b");

    // goals
    id.step = cal::Step::openShort; id.string = 1;
    auto g = cal::goalFor (id, five);
    check (g.notes == 6 && g.separated && g.lowNote < 55.0f && g.highNote > 55.0f && g.highNote - g.lowNote < 1.1f, "step 2: 6 separated strokes on G3");
    id.step = cal::Step::runDetache;
    g = cal::goalFor (id, five);
    check (g.notes == 12 && std::abs (g.lowNote - 54.0f) < 0.01f && std::abs (g.highNote - 65.0f) < 0.01f, "step 5: 12 notes in [o-1, o+10]");
    id.step = cal::Step::eHigh;
    g = cal::goalFor (id, five);
    check (g.notes == 10 && std::abs (g.lowNote - 79.0f) < 0.01f && std::abs (g.highNote - 90.0f) < 0.01f, "step 7: 10 notes in [79, 90]");
    g = cal::goalFor (cal::TakeId(), five);
    check (std::abs (g.sustainSec - 3.0f) < 0.01f && g.maxTakeSec > 89.0f, "quiet take: 3 s, at most 90 s");

    // the order of the takes in the wizard
    {
        cal::detail::TakeFlow f;
        const auto four = cal::Instrument::withStrings (4);
        f.reset (cal::protocol (four));
        f.start();
        using S = cal::detail::TakeFlow::State;
        check (f.current() == 0 && f.step() == 0 && f.state (0) == S::current && ! f.canGoOn(), "the quiet take first");
        check (! f.next(), "no Weiter while a take records");
        f.finishCurrent();
        check (f.current() == -1 && f.canGoOn() && f.state (0) == S::done, "after the quiet take: Weiter");
        check (f.next() && f.step() == 1 && f.current() == 1, "step 1, lowest string first");
        f.finishCurrent();
        check (f.current() == 2 && ! f.canGoOn(), "the next string comes by itself");
        f.skipCurrent();
        check (f.current() == 3 && f.state (2) == S::skipped, "a skipped string");
        f.finishCurrent();
        f.finishCurrent();
        check (f.current() == -1 && f.canGoOn(), "every string of step 1 done or skipped: Weiter");
        check (f.redo (2) && f.current() == 2 && f.state (2) == S::current && ! f.canGoOn(), "a skipped string again");
        check (! f.redo (6), "a take of a later step cannot be recorded yet");
        f.finishCurrent();
        check (f.state (2) == S::done && f.canGoOn(), "done again, Weiter");
        check (f.next() && f.current() == 5 && f.step() == 2, "step 2 begins with its lowest string");
        check (f.redo (1) && f.state (5) == S::open && f.current() == 1, "re-recording step 1's G sets the current take back to open");
        f.finishCurrent();
        check (f.current() == 5, "then back to the open take of step 2");
        for (int step = 2; step <= 8; ++step)   // 2.4: step 8, the 3rd position
        {
            while (f.current() >= 0)
                f.finishCurrent();
            if (step < 8)
                check (f.next(), "step %d -> %d", step, step + 1);
        }
        check (f.complete() && ! f.next(), "the protocol is complete; Weiter starts the analysis");
        int done = 0;
        for (int i = 0; i < f.size(); ++i)
            done += f.state (i) == S::done ? 1 : 0;
        check (done == f.size(), "every take done (%d of %d)", done, f.size());
    }

    // texts
    check (cal::stringName (34) == "B-Saite" && cal::stringName (55) == "G-Saite" && cal::stringName (76) == "E-Saite", "string names");
    check (cal::noteText (55.0f, false) == "G3", "note text G3: %s", cal::noteText (55.0f, false).c_str());
    check (cal::noteText (54.96f, true) == "G3 \xe2\x88\x92" "4 ct", "G3 -4 ct with a minus sign: %s", cal::noteText (54.96f, true).c_str());
    check (cal::noteText (34.0f, false) == "B\xe2\x99\xad" "1", "B-flat 1: %s", cal::noteText (34.0f, false).c_str());
    check (cal::stepTarget (cal::Step::runDetache) == "Alltags-Spielgef\xc3\xbchl, Durchgangst\xc3\xb6ne im Hybrid-Modus, Saiten-Balance",
           "Messziel of step 5 word for word");
    check (cal::instruction (id, five).find ("E-Saite in der 3. Lage") != std::string::npos, "step 7 instruction");
    for (int v = 0; v <= 4; ++v)
        check (! cal::verdictName ((cal::Verdict) v).empty(), "verdict name %d", v);
    check (cal::detail::number (-18.5, 1) == "\xe2\x88\x92" "18,5" && cal::detail::signedNumber (6.5, 1) == "+6,5",
           "German numbers: %s %s", cal::detail::number (-18.5, 1).c_str(), cal::detail::signedNumber (6.5, 1).c_str());
}

void calibLiveCounter()
{
    const auto in = cal::Instrument::withStrings (4);   // G D A E
    const double fs = 48000.0;
    const auto feed = [fs] (cal::LiveCounter& lc, const std::vector<float>& x, double untilSec = 1.0e9)
    {
        const size_t end = std::min (x.size(), (size_t) (untilSec * fs));
        for (size_t pos = 0; pos < end; pos += 480)
            lc.push (x.data() + pos, (int) std::min<size_t> (480, end - pos));
    };
    cal::TakeId g2; g2.step = cal::Step::openShort; g2.string = 0;

    {   // 6 strokes on G -> 6 and done
        std::vector<Segment> segs = { rest (0.3) };
        for (int i = 0; i < 6; ++i) { segs.push_back (tone (55, 0.4, -20.0, 0.02)); segs.push_back (rest (0.3)); }
        Synth s (fs, 11);
        const auto sig = s.render (segs, Timbre());
        cal::LiveCounter lc;
        lc.begin (g2, in, fs, -85.0f);
        feed (lc, sig.samples);
        check (lc.progress().notes == 6 && lc.progress().done, "6 strokes: %d counted, done %d", lc.progress().notes, (int) lc.progress().done);
        check (lc.progress().wrongNotes == 0 && ! lc.progress().clipped, "6 strokes: no wrong notes, no clipping");
        check (std::abs (lc.progress().fraction - 1.0f) < 1.0e-6f && lc.progress().needed == 6, "fraction 1 of 6");
        check (lc.progress().quietSec > 0.1f, "quiet after the last stroke: %.2f s", (double) lc.progress().quietSec);
    }
    {   // strokes on D during a G take -> wrong notes and the hint
        std::vector<Segment> segs = { rest (0.3) };
        for (int i = 0; i < 4; ++i) { segs.push_back (tone (62, 0.4, -20.0, 0.02)); segs.push_back (rest (0.3)); }
        Synth s (fs, 12);
        const auto sig = s.render (segs, Timbre());
        cal::LiveCounter lc;
        lc.begin (g2, in, fs, -85.0f);
        feed (lc, sig.samples);
        check (lc.progress().wrongNotes >= 3 && lc.progress().notes == 0, "D strokes in a G take: %d wrong, %d counted",
               lc.progress().wrongNotes, lc.progress().notes);
        check (cal::hintText (lc.progress(), g2, in).find ("Richtige Saite?") != std::string::npos,
               "hint for the wrong string: %s", cal::hintText (lc.progress(), g2, in).c_str());
    }
    {   // a 4 s tone: done after 3 s, not before
        cal::TakeId g1; g1.step = cal::Step::openLong; g1.string = 0;
        Synth s (fs, 13);
        const auto sig = s.render ({ rest (0.3), tone (55, 4.0, -20.0, 0.03), rest (0.3) }, Timbre());
        cal::LiveCounter lc;
        lc.begin (g1, in, fs, -85.0f);
        feed (lc, sig.samples, 2.9);
        check (! lc.progress().done && lc.progress().sustainSec > 2.2f, "after 2.9 s: not done (%.2f s steady)", (double) lc.progress().sustainSec);
        cal::LiveCounter lc2;
        lc2.begin (g1, in, fs, -85.0f);
        feed (lc2, sig.samples);
        check (lc2.progress().done && lc2.progress().sustainSec >= 3.0f, "4 s tone: done, %.2f s steady", (double) lc2.progress().sustainSec);
        check (lc2.progress().heardPitch < 0.0f || std::abs (lc2.progress().heardPitch - 55.0f) < 0.3f, "heard pitch");
    }
    {   // the quiet take: silence is done after 3 s; a note in it is reported
        Synth s (fs, 14);
        const auto quiet = s.render ({ rest (3.4) }, Timbre(), -80.0);
        cal::LiveCounter lc;
        lc.begin (cal::TakeId(), in, fs, -120.0f);
        feed (lc, quiet.samples);
        check (lc.progress().done && ! lc.progress().playedInSilence, "quiet take: done %d, played %d",
               (int) lc.progress().done, (int) lc.progress().playedInSilence);

        Synth s2 (fs, 15);
        const auto played = s2.render ({ rest (1.0), tone (62, 0.5, -20.0, 0.02), rest (1.5) }, Timbre(), -80.0);
        cal::LiveCounter lc2;
        lc2.begin (cal::TakeId(), in, fs, -120.0f);
        feed (lc2, played.samples);
        check (lc2.progress().playedInSilence && ! lc2.progress().done, "a note in the quiet take: played %d, done %d (%.2f s quiet)",
               (int) lc2.progress().playedInSilence, (int) lc2.progress().done, (double) lc2.progress().sustainSec);
    }
    {   // clipping, a run, and a quiet player
        cal::TakeId run; run.step = cal::Step::runDetache; run.string = 1;   // D
        std::vector<Segment> segs = { rest (0.3) };
        for (int n : calRunNotes (62)) { segs.push_back (tone (n, 0.28, -20.0, 0.015)); segs.push_back (rest (0.04)); }
        Synth s (fs, 16);
        auto sig = s.render (segs, Timbre());
        cal::LiveCounter lc;
        lc.begin (run, in, fs, -85.0f);
        feed (lc, sig.samples);
        check (lc.progress().notes >= 12 && lc.progress().done && lc.progress().wrongNotes == 0, "D run: %d notes, %d wrong",
               lc.progress().notes, lc.progress().wrongNotes);

        sig.samples[sig.samples.size() / 2] = 0.99f;
        cal::LiveCounter clipped;
        clipped.begin (run, in, fs, -85.0f);
        feed (clipped, sig.samples);
        check (clipped.progress().clipped, "a sample at 0.99 is clipping");
        check (cal::hintText (clipped.progress(), run, in).find ("leiser") != std::string::npos, "the clipping hint comes first");

        Synth s2 (fs, 17);
        const auto soft = s2.render ({ rest (0.3), tone (62, 1.0, -70.0, 0.02), rest (0.5) }, Timbre(), -95.0);
        cal::LiveCounter quiet;
        quiet.begin (run, in, fs, -85.0f);
        feed (quiet, soft.samples);
        cal::Progress p = quiet.progress();
        p.tooQuiet = true;   // the hint for it
        check (cal::hintText (p, run, in).find ("Sehr leise") != std::string::npos, "the too-quiet hint");
    }
    {   // probe settings
        const auto s = cal::LiveCounter::probeSettings (in, -85.0f);
        check (std::abs (s.gateDb + 70.0f) < 0.01f && std::abs (s.gateOffDb + 76.0f) < 0.01f && s.lowestNote == 54
               && ! s.triad && ! s.keyFilter && ! s.audioHarmony && s.harmonySource == vm::HarmonySource::FixedKey,
               "probe: In N0+15, Out In-6, lowest one below G, no harmony or filters");
        check (std::abs (cal::LiveCounter::probeSettings (in, -120.0f).gateDb + 60.0f) < 0.01f, "probe without N0: -60 dB");
    }
}

/** The after values of `r` as the settings of a pass-B run. */
inline vm::Settings calCandidate (const cal::Inputs& in, const cal::DetectionValues& v)
{
    vm::Settings s = cal::detail::probeBase (in.before, v.lowestNote);
    v.applyTo (s);
    return s;
}

/** The detailed evaluation of every usable take of these steps with the values `v`, summed. */
inline cal::detail::EvalDetail calEvalSteps (const cal::Inputs& in, const cal::Result& r, const cal::DetectionValues& v,
                                             std::initializer_list<cal::Step> steps)
{
    cal::detail::EvalDetail sum;
    vm::Settings probe = in.before;
    probe.lowestNote = std::min (in.before.lowestNote, in.instrument.lowest() - 1);
    for (const auto& t : in.takes)
    {
        if (t.skipped || std::find (steps.begin(), steps.end(), t.id.step) == steps.end())
            continue;
        const auto refs = cal::referenceNotes (cal::measurePass (t, probe), t, in.instrument, r.noiseFloorDb0);
        const auto d = cal::detail::evaluateDetail (t, refs, calCandidate (in, v), nullptr);
        cal::detail::add (sum.m, d.m);
        sum.octaveOnset += d.octaveOnset;
        sum.octaveInside += d.octaveInside;
        sum.pitchDropouts += d.pitchDropouts;
        sum.outDropouts += d.outDropouts;
        sum.blips.insert (sum.blips.end(), d.blips.begin(), d.blips.end());
        sum.hangMs.insert (sum.hangMs.end(), d.hangMs.begin(), d.hangMs.end());
    }
    return sum;
}

void calibLevels()
{
    using St = cal::Step;
    const auto in = cal::Instrument::withStrings (4);
    CalOptions o;
    o.strings = { 0, 1 };
    o.steps = { St::silence, St::openLong, St::openShort, St::openStaccato, St::runLegato };

    {   // tones at -20 dB, noise at -80 dBFS (the design's example: N0 -85.6, gain +8, In -65.5)
        const auto inputs = calSession (in, o);
        const auto r = calRun (inputs);
        calPrintChanges (r);
        const auto* gain = calChange (r, "gainDb");
        const auto* gate = calChange (r, "gateDb");
        const auto* gateOff = calChange (r, "gateOffDb");
        check (r.ok && gain != nullptr && gate != nullptr && gateOff != nullptr, "the analysis ran");
        if (gain == nullptr || gate == nullptr || gateOff == nullptr)
            return;
        check (std::abs (r.noiseFloorDb0 + 85.6f) < 1.5f, "N0 %.1f dB (white noise at -80 dBFS reads -85.6)", (double) r.noiseFloorDb0);
        check (std::abs (r.detectionAfter.inputGainDb - 8.0f) <= 0.5f && gain->measured && gain->changed && gain->limit == cal::Limit::none,
               "gain %.1f dB, expected +8", (double) r.detectionAfter.inputGainDb);
        check (std::abs (r.detectionAfter.inputGainDb * 2.0f - std::round (r.detectionAfter.inputGainDb * 2.0f)) < 1.0e-4f, "gain in 0.5 dB steps");
        const float noise = r.noiseFloorDb0 + r.detectionAfter.inputGainDb;
        check (std::abs (r.detectionAfter.gateDb - (noise + 12.0f)) <= 1.0f, "In %.1f = N + 12 = %.1f", (double) r.detectionAfter.gateDb,
               (double) (noise + 12.0f));
        check (r.detectionAfter.gateOffDb <= r.detectionAfter.gateDb - 3.0f + 1.0e-4f && r.detectionAfter.gateOffDb >= noise + 4.0f - 0.5f,
               "Out %.1f between N + 4 and In - 3", (double) r.detectionAfter.gateOffDb);
        check (r.after.spurious == 0 && r.after.missed == 0, "after: %d ghost notes, %d missed", r.after.spurious, r.after.missed);
        check (r.after.notes == r.before.notes && r.after.notes >= 2 * (1 + 6 + 8 + 13) - 2, "every note is in the reference (%d)", r.after.notes);
        check (r.before.missed > 0 || r.before.spurious > 0 || r.before.latencyMedianMs >= r.after.latencyMedianMs - 1.0f,
               "the 2.0 defaults are not better than the calibrated values");
        check (! calHasFinding (r, "gain-", cal::Verdict::setup) && ! calHasFinding (r, "input-clipping", cal::Verdict::setup)
               && ! calHasFinding (r, "string-balance", cal::Verdict::setup), "no setup findings on a clean session");
        check (r.strings.size() == 4 && r.strings[0].played && r.strings[1].played && ! r.strings[2].played,
               "the strings played are marked");
        check (std::abs (r.strings[0].loudDb0 + 20.0f) < 1.0f, "loud level of G %.1f dB", (double) r.strings[0].loudDb0);
        // the guards on clean input: never switched off; 10 ms clean -> 20 ms, 5 ms clean -> 11 ms
        check (r.detectionAfter.octaveAttackGuard && r.detectionAfter.octaveSustainGuard, "clean input never switches a guard off");
        check (std::abs (r.detectionAfter.octaveAttackMs - 20.0f) < 1.0e-4f && std::abs (r.detectionAfter.octaveSustainMs - 11.0f) < 1.0e-4f,
               "clean: attack %.0f ms, sustain %.0f ms", (double) r.detectionAfter.octaveAttackMs, (double) r.detectionAfter.octaveSustainMs);

        // critique 2.9: what the calibration does not measure has no effect on it
        vm::Settings chords;
        chords.harmonySource = vm::HarmonySource::ExternalChords;
        chords.pentaFilter = true;
        chords.keyFilter = true;
        chords.scaleMode = 10;
        chords.pentaSustain = true;
        chords.freezeSolo = true;
        cal::Inputs other = inputs;
        other.before = chords;
        const auto r2 = calRun (other);
        check (vm::sameProfileValues (r2.detectionAfter, r.detectionAfter) && r2.after.notes == r.after.notes
               && r2.after.missed == r.after.missed, "chords, filters and freezes in the preset do not change the result");
    }
    {   // tones at -70 dB: the gain at its limit, a setup finding
        CalOptions q = o;
        q.levelDb = -70.0;
        q.noiseDb = -110.0;
        q.steps = { St::silence, St::openLong, St::openShort };
        const auto r = calRun (calSession (in, q));
        const auto* gain = calChange (r, "gainDb");
        check (gain != nullptr && std::abs (r.detectionAfter.inputGainDb - 36.0f) < 1.0e-4f && gain->limit == cal::Limit::high
               && gain->wanted > 36.0, "-70 dB: gain 36 with limit high (wanted %.1f)", gain != nullptr ? gain->wanted : 0.0);
        check (calHasFinding (r, "gain-high", cal::Verdict::setup), "-70 dB: setup finding");
    }
    {   // a raw peak at full scale; a string 15 dB quieter
        CalOptions c = o;
        c.clip = true;
        c.steps = { St::silence, St::openLong };
        const auto r = calRun (calSession (in, c));
        bool clipText = false;
        for (const auto& f : r.findings)
            clipText = clipText || (f.id == "input-clipping" && f.verdict == cal::Verdict::setup
                                    && f.text.find ("\xc3\xbc" "bersteuert") != std::string::npos);
        check (clipText, "full scale input: finding \"übersteuert\"");

        CalOptions b = o;
        b.stringLevel[1] = -15.0;
        b.steps = { St::silence, St::openLong };
        const auto rb = calRun (calSession (in, b));
        check (calHasFinding (rb, "string-balance", cal::Verdict::setup), "string spread 15 dB: balance finding");
        check (std::abs (rb.detectionAfter.inputGainDb - 8.0f) <= 0.5f, "the gain follows the loudest string");
    }
}

void calibOutThreshold()
{
    using St = cal::Step;
    const auto in = cal::Instrument::withStrings (4);
    CalOptions o;
    o.strings = { 0 };
    o.steps = { St::silence, St::openLong, St::openShort, St::runLegato };
    {   // clean: Out between the noise and In, no dropouts in the soft legato, short release
        const auto inputs = calSession (in, o);
        const auto r = calRun (inputs);
        const float noise = r.noiseFloorDb0 + r.detectionAfter.inputGainDb;
        check (r.detectionAfter.gateOffDb <= r.detectionAfter.gateDb - 3.0f + 1.0e-4f, "Out <= In - 3");
        check (r.detectionAfter.gateOffDb >= noise + 4.0f - 0.5f, "Out >= N + 4");
        const auto soft = calEvalSteps (inputs, r, r.detectionAfter, { St::runLegato });
        check (soft.m.dropouts == 0 && soft.m.missed == 0, "piano legato after: %d dropouts, %d missed", soft.m.dropouts, soft.m.missed);
        const auto strokes = calEvalSteps (inputs, r, r.detectionAfter, { St::openShort });
        check (! strokes.hangMs.empty() && cal::detail::percentile (strokes.hangMs, 90.0f) <= 150.0f, "release after: hang P90 %.0f ms",
               (double) cal::detail::percentile (strokes.hangMs, 90.0f));
        check (std::abs (r.after.hangP90Ms - cal::detail::percentile (strokes.hangMs, 90.0f)) < 1.0f, "the result's hang is step 2's");
        check (r.strings[0].releaseMs >= 0.0f && r.strings[0].releaseMs < 150.0f, "release time per string %.0f ms", (double) r.strings[0].releaseMs);
    }
    {   // the strings ring on after the bow: the release can only go as far as Out may (In - 3)
        CalOptions t = o;
        t.tails = true;
        const auto inputs = calSession (in, t);
        const auto r = calRun (inputs);
        calPrintChanges (r);
        const auto* gateOff = calChange (r, "gateOffDb");
        check (r.detectionAfter.gateOffDb <= r.detectionAfter.gateDb - 3.0f + 1.0e-4f, "ringing: Out <= In - 3");
        // 2.2 fix round: In and Out are judged on the same lowest note. The calibration also sets
        // lowestNote 34 -> 55 (the G string, correct); with 2.2's detection the other range moves the
        // re-attack at the next stroke by about 5 ms, and that decides whether a stroke ringing into
        // the next one counts in the hang P90 (245 or 255 ms with any In and Out).
        auto oldThresholds = r.detectionBefore;
        oldThresholds.lowestNote = r.detectionAfter.lowestNote;
        const auto ring = calEvalSteps (inputs, r, oldThresholds, { St::openShort });
        const float reachable = cal::detail::percentile (ring.hangMs, 90.0f);
        if (gVerbose)
            info ("ringing: hang P90 after %.1f ms, old In/Out on the same lowest note %.1f, before %.1f",
                  (double) r.after.hangP90Ms, (double) reachable, (double) r.before.hangP90Ms);
        check (r.after.hangP90Ms <= reachable + 10.0f,
               "ringing: the release is not longer after (%.1f ms; %.1f with the old In/Out on the same lowest note, %.1f before)",
               (double) r.after.hangP90Ms, (double) reachable, (double) r.before.hangP90Ms);
        if (r.after.hangP90Ms > 150.0f)
            check (calHasFinding (r, "hang-remaining", cal::Verdict::parameter) && gateOff != nullptr && gateOff->limit == cal::Limit::high,
                   "a release that stays long: Out am Anschlag and a parameter finding");
        const auto soft = calEvalSteps (inputs, r, r.detectionAfter, { St::runLegato });
        check (soft.m.dropouts == 0, "ringing: no dropouts in the legato (%d)", soft.m.dropouts);
    }
    {   // a noisy room: In and Out follow the noise floor
        CalOptions n = o;
        n.noiseDb = -50.0;
        const auto r = calRun (calSession (in, n));
        const float noise = r.noiseFloorDb0 + r.detectionAfter.inputGainDb;
        check (r.detectionAfter.gateDb >= noise + 6.0f - 0.5f && r.detectionAfter.gateDb > -50.0f,
               "noise at -50 dBFS: In %.1f well above the noise %.1f", (double) r.detectionAfter.gateDb, (double) noise);
        check (r.after.spurious == 0, "noise at -50 dBFS: no ghost notes after (%d)", r.after.spurious);
    }
}

void calibSearch()
{
    const auto run = [] (std::vector<int> errors, int margin, cal::Limit& limit, int& evaluated)
    {
        std::vector<float> cands;
        for (size_t i = 0; i < errors.size(); ++i)
            cands.push_back ((float) (10 * (i + 1)));
        return cal::pickSmallestMinimal (cands, [&] (float v) { return errors[(size_t) std::lround (v / 10.0f) - 1]; }, margin, limit, &evaluated);
    };
    cal::Limit limit = cal::Limit::none;
    int evaluated = 0;
    float v = run ({ 3, 1, 0, 0, 0 }, 1, limit, evaluated);
    check (std::abs (v - 40.0f) < 0.01f && evaluated == 4 && limit == cal::Limit::none, "{3,1,0,0,0}: %.0f after %d (expected index 3, 4)", (double) v, evaluated);
    v = run ({ 2, 2, 1 }, 1, limit, evaluated);
    check (std::abs (v - 30.0f) < 0.01f && limit == cal::Limit::high && evaluated == 3, "{2,2,1}: the last with limit high");
    v = run ({ 0, 0, 0, 0, 0, 0 }, 1, limit, evaluated);
    check (std::abs (v - 20.0f) < 0.01f && evaluated == 2 && limit == cal::Limit::none, "{0,0,...}: the second, early stop after 2 (%d)", evaluated);
    v = run ({ 5, 0, 3, 0, 0 }, 1, limit, evaluated);
    check (std::abs (v - 30.0f) < 0.01f && evaluated == 5, "{5,0,3,0,0}: the first minimum + 1 = 30 (%.0f)", (double) v);
    v = run ({ 4, 4, 0, 0 }, 0, limit, evaluated);
    check (std::abs (v - 30.0f) < 0.01f, "margin 0: the smallest error-free");
    v = run ({ 4, 3, 2, 1 }, 2, limit, evaluated);
    check (std::abs (v - 40.0f) < 0.01f && limit == cal::Limit::high, "the margin is clamped to the last candidate");
    v = run ({ 1, 0, 2, 0, 2 }, 1, limit, evaluated);
    check (limit == cal::Limit::high && evaluated == 5, "errors at the last candidate: limit high");
}

void calibOctaveGuards()
{
    using St = cal::Step;
    const auto in = cal::Instrument::withStrings (4);
    CalOptions o;
    o.strings = { 0 };
    o.steps = { St::silence, St::openLong, St::openStaccato, St::runDetache, St::runStaccato };
    CalOptions bad = o;
    bad.squeaks = true;          // a weak fundamental at every bow start: the attack guard can catch it
    bad.squeakFundamental = 0.1;
    bad.squeakOdd = 0.5;
    bad.squeakMs = 20.0;
    bad.flips = true;            // 25 ms octave flips inside the run notes: 30 ms of sustain guard needed
    bad.flipMs = 25.0;

    const auto inputs = calSession (in, bad);
    {   // guards on (2.0 defaults): the squeaks and flips are real errors without the guards
        const auto r0 = calRun (inputs);
        cal::DetectionValues unguarded = r0.detectionAfter;
        unguarded.octaveAttackGuard = unguarded.octaveSustainGuard = false;
        const auto without = calEvalSteps (inputs, r0, unguarded, { St::openLong, St::openStaccato, St::runDetache, St::runStaccato });
        check (without.octaveOnset > 0 && without.octaveInside > 0, "the injected squeaks and flips are octave errors without the guards (%d, %d)",
               without.octaveOnset, without.octaveInside);

        calPrintChanges (r0);
        check (r0.detectionAfter.octaveAttackGuard && r0.detectionAfter.octaveSustainGuard, "guards stay on");
        check (r0.detectionAfter.octaveAttackMs >= 10.0f - 1.0e-4f && std::abs (r0.detectionAfter.octaveAttackMs - 20.0f) < 1.0e-4f,
               "attack guard %.0f ms: the smallest error-free (10) + one step", (double) r0.detectionAfter.octaveAttackMs);
        check (r0.detectionAfter.octaveSustainMs >= 30.0f - 1.0e-4f, "sustain guard %.0f ms >= the smallest error-free (30)",
               (double) r0.detectionAfter.octaveSustainMs);
        const auto after = calEvalSteps (inputs, r0, r0.detectionAfter, { St::openLong, St::openStaccato, St::runDetache, St::runStaccato });
        const auto before = calEvalSteps (inputs, r0, r0.detectionBefore, { St::openLong, St::openStaccato, St::runDetache, St::runStaccato });
        check (after.m.octaveErrors <= before.m.octaveErrors && after.octaveOnset == 0 && after.octaveInside == 0,
               "octave errors after %d (onset %d, inside %d), before %d", after.m.octaveErrors, after.octaveOnset, after.octaveInside,
               before.m.octaveErrors);
        check (r0.after.octaveErrors <= r0.before.octaveErrors, "the result's metrics agree");
    }
    {   // guards off and errors: switched on
        cal::Inputs offInputs = inputs;
        offInputs.before.octaveAttackGuard = offInputs.before.octaveSustainGuard = false;
        const auto r = calRun (offInputs);
        const auto* ch = calChange (r, "octaveAttackGuard");
        check (r.detectionAfter.octaveAttackGuard && r.detectionAfter.octaveSustainGuard && ch != nullptr && ch->changed,
               "guards off with octave errors: both switched on");
        check (r.after.octaveErrors < r.before.octaveErrors, "octave errors %d -> %d", r.before.octaveErrors, r.after.octaveErrors);
    }
    {   // a clean session: an off guard stays off, an on guard stays on (10 ms clean -> 20 ms)
        const auto clean = calSession (in, o);
        cal::Inputs offInputs = clean;
        offInputs.before.octaveAttackGuard = offInputs.before.octaveSustainGuard = false;
        const auto rOff = calRun (offInputs);
        check (! rOff.detectionAfter.octaveAttackGuard && ! rOff.detectionAfter.octaveSustainGuard,
               "no evidence: off guards stay off");
    }
    {   // squeaks the guard cannot catch (no octave doubt): limit high and a program finding, nothing worse
        CalOptions hard = o;
        hard.steps = { St::silence, St::openStaccato };
        hard.squeaks = true;
        hard.squeakFundamental = 0.0;
        hard.squeakOdd = 0.05;
        hard.squeakMs = 30.0;
        const auto r = calRun (calSession (in, hard));
        const auto* ms = calChange (r, "octaveAttackMs");
        check (ms != nullptr && ms->limit == cal::Limit::high && calHasFinding (r, "octave-attack-remaining", cal::Verdict::program),
               "errors at 60 ms: am Anschlag and a program finding");
        check (r.after.octaveErrors <= r.before.octaveErrors, "not worse after");
    }
}

void calibBridge()
{
    using St = cal::Step;
    const auto in = cal::Instrument::withStrings (4);
    CalOptions o;
    o.strings = { 0 };
    o.steps = { St::silence, St::openLong, St::runLegato, St::runDetache };
    {
        CalOptions sc = o;
        sc.scratch = true;   // 25 ms of bow noise in the middle of the long notes
        const auto inputs = calSession (in, sc);
        const auto r = calRun (inputs);
        calPrintChanges (r);
        check (r.detectionAfter.bridgeMs >= 45.0f - 1.0e-4f, "scratch gaps: bridge %.0f ms >= 45", (double) r.detectionAfter.bridgeMs);
        const auto after = calEvalSteps (inputs, r, r.detectionAfter, { St::openLong, St::runLegato, St::runDetache });
        const auto before = calEvalSteps (inputs, r, r.detectionBefore, { St::openLong, St::runLegato, St::runDetache });
        cal::DetectionValues shortBridge = r.detectionAfter;
        shortBridge.bridgeMs = 10.0f;
        const auto tooShort = calEvalSteps (inputs, r, shortBridge, { St::openLong, St::runLegato, St::runDetache });
        check (tooShort.pitchDropouts > 0, "the gaps are dropouts with a 10 ms bridge (%d)", tooShort.pitchDropouts);
        check (after.pitchDropouts == 0, "no dropouts after (%d; before %d)", after.pitchDropouts, before.pitchDropouts);
        check (calChange (r, "bridgeMs") != nullptr && calChange (r, "bridgeMs")->limit == cal::Limit::none, "no limit");
    }
    {
        const auto r = calRun (calSession (in, o));
        check (r.detectionAfter.bridgeMs <= 30.0f + 1.0e-4f, "clean: the bridge stays or gets smaller (%.0f ms)", (double) r.detectionAfter.bridgeMs);
        check (r.after.dropouts == 0, "clean: no dropouts");
    }
}

void calibJumpGuard()
{
    using St = cal::Step;
    const auto in = cal::Instrument::withStrings (4);
    CalOptions o;
    o.strings = { 0, 1 };
    o.steps = { St::silence, St::openLong, St::runDetache, St::runStaccato };
    {
        CalOptions b = o;
        b.blips = true;   // 30 ms at +7 semitones, 40 ms after every third note start
        const auto inputs = calSession (in, b);
        const auto r = calRun (inputs);
        calPrintChanges (r);
        const auto before = calEvalSteps (inputs, r, r.detectionBefore, { St::runDetache, St::runStaccato });
        const auto after = calEvalSteps (inputs, r, r.detectionAfter, { St::runDetache, St::runStaccato });
        check (before.blips.size() >= 8, "the blips are there before (%zu)", before.blips.size());
        check (r.detectionAfter.jumpGuard, "blips: the jump guard is switched on");
        check (r.detectionAfter.jumpWindowMs >= 50.0f && r.detectionAfter.jumpLockMs >= 40.0f,
               "window %.0f >= offset + 20, lock %.0f >= duration + 10", (double) r.detectionAfter.jumpWindowMs, (double) r.detectionAfter.jumpLockMs);
        check (r.detectionAfter.jumpIntervalSemis <= 7 && r.detectionAfter.jumpIntervalSemis >= 5, "interval %d <= the blips' 7",
               r.detectionAfter.jumpIntervalSemis);
        check (4 * after.m.wrongNotes <= before.m.wrongNotes && cal::detail::score (after.m) < cal::detail::score (before.m),
               "wrong notes %d -> %d, score %d -> %d", before.m.wrongNotes, after.m.wrongNotes, cal::detail::score (before.m),
               cal::detail::score (after.m));
        if (! after.blips.empty())
            check (calHasFinding (r, "jump-blips-remaining", cal::Verdict::program), "blips left: a program finding");
    }
    {   // no blips: no change, off stays off and on stays on
        const auto clean = calSession (in, o);
        const auto rOff = calRun (clean);
        check (! rOff.detectionAfter.jumpGuard && rOff.detectionAfter.jumpIntervalSemis == 7
               && std::abs (rOff.detectionAfter.jumpLockMs - 50.0f) < 1.0e-4f, "clean: off stays off");
        cal::Inputs on = clean;
        on.before.jumpGuard = true;
        on.before.jumpIntervalSemis = 9;
        on.before.jumpWindowMs = 100.0f;
        on.before.jumpLockMs = 70.0f;
        const auto rOn = calRun (on);
        check (rOn.detectionAfter.jumpGuard && rOn.detectionAfter.jumpIntervalSemis == 9 && std::abs (rOn.detectionAfter.jumpWindowMs - 100.0f) < 1.0e-4f
               && std::abs (rOn.detectionAfter.jumpLockMs - 70.0f) < 1.0e-4f, "clean: on stays on with its values");
    }
}

void calibLowestNote()
{
    using St = cal::Step;
    CalOptions o;
    o.steps = { St::silence, St::openLong };
    {
        const auto in = cal::Instrument::withStrings (5);
        o.strings = { 0, 1 };
        const auto r = calRun (calSession (in, o));
        check (r.detectionAfter.lowestNote == 48, "5 strings: lowest note %d, expected 48", r.detectionAfter.lowestNote);
        CalOptions d = o;
        d.detuneCents[0] = -50.0;
        const auto rd = calRun (calSession (in, d));
        check (rd.detectionAfter.lowestNote == 47, "C string 50 cents low: %d, expected 47", rd.detectionAfter.lowestNote);
        check (calHasFinding (rd, "tuning", cal::Verdict::setup) && rd.strings[0].tuningCents < -40.0f, "and a tuning finding (%.0f ct)",
               (double) rd.strings[0].tuningCents);
    }
    {
        const auto in = cal::Instrument::withStrings (7);
        o.strings = { 3, 4 };   // C, F and B-flat skipped
        const auto r = calRun (calSession (in, o));
        check (r.detectionAfter.lowestNote == 55, "7 strings, the lowest three skipped: %d, expected 55", r.detectionAfter.lowestNote);
    }
    {   // without step 1 the value stays, marked as not measured
        const auto in = cal::Instrument::withStrings (4);
        CalOptions n;
        n.strings = { 0 };
        n.steps = { St::silence, St::openShort };
        vm::Settings before;
        before.lowestNote = 50;
        const auto r = calRun (calSession (in, n, before));
        const auto* ch = calChange (r, "lowestNote");
        check (ch != nullptr && ! ch->measured && r.detectionAfter.lowestNote == 50, "step 1 skipped: lowest note stays 50");
        check (ch != nullptr && ch->reason.find ("Schritt 1") != std::string::npos, "the reason names step 1: %s", ch != nullptr ? ch->reason.c_str() : "");
    }
}

void calibDeadZone()
{
    std::vector<cal::Take> takes (3);
    takes[0].id.step = cal::Step::openLong;
    takes[1].id.step = cal::Step::runLegato;
    takes[2].id.step = cal::Step::runDetache;
    const auto gaussian = [] (double sigma, int n, unsigned seed, double flickShare)
    {
        std::mt19937 rng (seed);
        std::normal_distribution<double> g (0.0, sigma);
        std::uniform_real_distribution<double> u (0.0, 1.0);
        std::vector<cal::CameraSample> v;
        for (int i = 0; i < n; ++i)
        {
            cal::CameraSample c;
            c.timeSec = 0.033 * (i / 2);
            c.take = 1 + (i % 2);
            c.valid = true;
            c.dx = (float) (0.1 + g (rng));
            c.dy = (float) (0.2 + g (rng));
            if (u (rng) < flickShare)
            {
                c.flick = true;
                c.dy += 0.4f;   // a fast flick far away
            }
            v.push_back (c);
        }
        return v;
    };
    int samples = 0;
    float p50 = 0, p95 = 0;
    cal::Limit limit = cal::Limit::none;

    auto cam = gaussian (0.02, 1500, 3, 0.0);
    float dz = cal::deadZoneFrom (cam, takes, samples, p50, p95, limit);
    const float expected = std::ceil ((p95 * 1.15f + 0.005f) * 100.0f - 1.0e-3f) / 100.0f;
    const float rayleigh95 = (float) (0.02 * std::sqrt (-2.0 * std::log (0.05)));
    check (samples == 1500 && limit == cal::Limit::none, "1500 samples used (%d)", samples);
    check (std::abs (p95 - rayleigh95) < 0.006f, "P95 of the spread %.4f, Rayleigh %.4f", (double) p95, (double) rayleigh95);
    check (std::abs (dz - expected) < 1.0e-4f && dz >= p95 * 1.15f + 0.005f - 1.0e-4f, "dead zone %.3f = ceil0.01 (P95 * 1.15 + 0.005) = %.3f",
           (double) dz, (double) expected);
    check (std::abs (dz * 100.0f - std::round (dz * 100.0f)) < 1.0e-3f, "rounded up to 0.01 (the slider's step): %.4f", (double) dz);

    // samples of other steps do not count, flicks (and +-300 ms around them) are left out
    auto other = cam;
    for (auto& c : other) c.take = 0;
    float dzOther = cal::deadZoneFrom (other, takes, samples, p50, p95, limit);
    check (dzOther < 0.0f && samples == 0, "samples outside steps 4-6 are not used");
    auto flicks = gaussian (0.02, 1500, 3, 0.02);
    float dzFlick = cal::deadZoneFrom (flicks, takes, samples, p50, p95, limit);
    check (std::abs (dzFlick - dz) <= 0.011f && samples < 1500 - 20, "2 %% flicks are ignored: %.3f vs %.3f (%d samples)",
           (double) dzFlick, (double) dz, samples);
    auto invalid = cam;
    for (size_t i = 0; i < invalid.size(); i += 2) invalid[i].valid = false;
    cal::deadZoneFrom (invalid, takes, samples, p50, p95, limit);
    check (samples == 750, "frames without the scroll do not count (%d)", samples);

    auto few = gaussian (0.02, 100, 4, 0.0);
    check (cal::deadZoneFrom (few, takes, samples, p50, p95, limit) < 0.0f && samples == 100, "100 samples: not measured");

    auto wide = gaussian (0.15, 1500, 5, 0.0);
    dz = cal::deadZoneFrom (wide, takes, samples, p50, p95, limit);
    check (std::abs (dz - 0.25f) < 1.0e-5f && limit == cal::Limit::high, "sigma 0.15: 0.25 with limit high (%.3f)", (double) dz);

    auto tiny = gaussian (0.001, 1500, 6, 0.0);
    dz = cal::deadZoneFrom (tiny, takes, samples, p50, p95, limit);
    check (std::abs (dz - 0.03f) < 1.0e-5f && limit == cal::Limit::none, "a still scroll: the minimum 0.03 (%.3f)", (double) dz);

    // through the analysis: only with the camera, into the profile value, the finding with the limit
    cal::Inputs in;
    in.instrument = cal::Instrument::withStrings (4);
    in.takes = takes;
    for (auto& t : in.takes) { t.skipped = true; }
    in.camera = gaussian (0.02, 1500, 3, 0.0);
    in.deadZoneBefore = 0.06f;
    in.cameraRan = false;
    cal::Result r = calRun (in);
    check (r.ok && std::abs (r.detectionAfter.deadZone - 0.06f) < 1.0e-6f && ! r.deadZoneMeasured, "camera off: the dead zone stays");
    in.cameraRan = true;
    r = calRun (in);
    const auto* ch = calChange (r, "padDeadZone");
    check (r.deadZoneMeasured && std::abs (r.detectionAfter.deadZone - expected) < 1.0e-4f && ch != nullptr && ch->measured,
           "camera on: the dead zone %.3f", (double) r.detectionAfter.deadZone);
    in.camera = wide;
    r = calRun (in);
    check (std::abs (r.detectionAfter.deadZone - 0.25f) < 1.0e-5f && calHasFinding (r, "deadzone-high", cal::Verdict::setup),
           "a restless scroll: 0.25 and a setup finding");
}

/** A session for the harmonizer part: G and D, open strings and detache runs, harmony on. */
inline cal::Inputs calSoundSession (bool piezo, const vm::Settings& before)
{
    using St = cal::Step;
    CalOptions o;
    o.strings = { 0, 1 };
    o.steps = { St::silence, St::openLong, St::runDetache };
    o.piezo = piezo;
    auto in = calSession (cal::Instrument::withStrings (4), o, before);
    in.measureSound = true;
    return in;
}

inline const cal::SoundZone* calZone (const cal::Result& r, int anchor)
{
    for (const auto& z : r.zones)
        if (z.anchor == anchor)
            return &z;
    return nullptr;
}

void calibSoundDefault()
{
    vm::Settings before;
    before.triad = true;            // close triad in C major, the default curves
    const auto in = calSoundSession (false, before);
    const auto r = calRun (in);
    check (r.ok && r.soundMeasured && r.soundVoicing == -1, "measured with the preset's voicing");
    check (r.zones.size() == 13, "10 curve zones and the three low strings (%zu)", r.zones.size());
    for (int anchor : { 55, 60, 62, 67 })
    {
        const auto* z = calZone (r, anchor);
        check (z != nullptr && z->measured && ! z->changed && z->coverage >= 0.6f, "zone %d measured and unchanged", anchor);
        if (z != nullptr)
            check (z->shrillBefore <= 3.0f && z->thinBefore <= 3.0f && z->muddyBefore <= 3.0f,
                   "zone %d: S %.1f D %.1f M %.1f dB, all <= 3 on the synthetic violin", anchor, (double) z->shrillBefore,
                   (double) z->thinBefore, (double) z->muddyBefore);
    }
    for (int anchor : { 69, 74, 76, 81, 84, 88 })
    {
        const auto* z = calZone (r, anchor);
        check (z != nullptr && ! z->measured && std::abs (z->kAfter - z->kBefore) < 1.0e-6f, "zone %d not played: not measured", anchor);
    }
    check (r.soundAfter.formant == r.soundBefore.formant && r.soundAfter.hiCut == r.soundBefore.hiCut,
           "nothing changed: the curves are bit-identical");
    for (const auto& c : r.changes)
        if (c.key.find ('@') != std::string::npos)
            check (! c.changed, "%s unchanged", c.key.c_str());

    // harmony off in the preset: the reference voicing (close triad, diatonic) and the result says so
    vm::Settings off;
    off.triad = false;
    cal::Inputs in2 = in;
    in2.before = off;
    const auto r2 = calRun (in2);
    check (r2.soundVoicing == 0 && r2.soundMeasured && r2.soundAfter.formant == r2.soundBefore.formant,
           "harmony off: measured with the reference voicing");
}

void calibSoundPiezo()
{
    vm::Settings before;
    before.triad = true;
    before.formantCurve = vm::curve::flat (0.0f);   // the body moves with the pitch: the pickup peak moves up
    const auto in = calSoundSession (true, before);
    const auto r = calRun (in);
    const vm::Curve oldF = vm::curve::sanitised (before.formantCurve, 0.0f, 1.0f, vm::curve::defaultFormant());
    const vm::Curve oldC = vm::curve::sanitised (before.hiCutCurve, vm::curve::kHiCutLowHz, vm::curve::kHiCutHighHz, vm::curve::defaultHiCut());
    bool anyChanged = false;
    for (int anchor : { 55, 60, 62, 67 })
    {
        const auto* z = calZone (r, anchor);
        check (z != nullptr && z->measured, "zone %d measured", anchor);
        if (z == nullptr)
            continue;
        const float worstBefore = std::max (z->shrillBefore, std::max (z->thinBefore, z->muddyBefore));
        const float worstAfter = std::max (z->shrillDb, std::max (z->thinDb, z->muddyDb));
        check (worstBefore > 3.0f, "zone %d: the piezo peak is found (%.1f dB)", anchor, (double) worstBefore);
        check (worstBefore - worstAfter >= 1.5f || calHasFinding (r, "sound-unfixable-" + std::to_string (anchor), cal::Verdict::parameter),
               "zone %d: %.1f -> %.1f dB or a finding", anchor, (double) worstBefore, (double) worstAfter);
        check (std::abs (z->kAfter - z->kBefore) <= 0.3f + 1.0e-4f, "zone %d: |dk| %.2f <= 0.3", anchor, (double) std::abs (z->kAfter - z->kBefore));
        check (z->cutAfter <= z->cutBefore + 1.0e-3f && z->cutAfter >= std::max (2000.0f, 0.5f * z->cutBefore) - 1.0e-3f,
               "zone %d: cut-off %.0f within [max (2000, c0/2), c0 = %.0f]", anchor, (double) z->cutAfter, (double) z->cutBefore);
        check (std::abs (z->kAfter * 100.0f - std::round (z->kAfter * 100.0f)) < 1.0e-3f, "k rounded to 0.01");
        anyChanged = anyChanged || z->changed;
    }
    check (anyChanged, "the piezo peak changes the curves");
    const auto& f = r.soundAfter.formant;
    const auto& c = r.soundAfter.hiCut;
    check (f == vm::curve::sanitised (f, 0.0f, 1.0f, vm::curve::defaultFormant())
           && c == vm::curve::sanitised (c, vm::curve::kHiCutLowHz, vm::curve::kHiCutHighHz, vm::curve::defaultHiCut()),
           "the new curves are sanitised");
    check (f.count == 10 && c.count == 10, "10 anchors (%d, %d)", f.count, c.count);
    const int anchors[10] = { 55, 60, 62, 67, 69, 74, 76, 81, 84, 88 };
    for (int i = 0; i < 10 && i < f.count; ++i)
    {
        check (std::abs (f.x[i] - (float) anchors[i]) < 1.0e-4f, "anchor %d at %.1f", anchors[i], (double) f.x[i]);
        const auto* z = calZone (r, anchors[i]);
        const bool changed = z != nullptr && z->changed;
        if (! changed)
        {
            check (std::abs (vm::curve::value (f, (float) anchors[i]) - vm::curve::value (oldF, (float) anchors[i])) < 1.0e-4f,
                   "unchanged zone %d keeps its formant value", anchors[i]);
            check (std::abs (vm::curve::value (c, (float) anchors[i], true) - vm::curve::value (oldC, (float) anchors[i], true)) < 0.5f,
                   "unchanged zone %d keeps its cut-off", anchors[i]);
        }
        check (vm::curve::value (c, (float) anchors[i], true) <= vm::curve::value (oldC, (float) anchors[i], true) + 0.5f,
               "the cut-off never rises (zone %d)", anchors[i]);
    }
    // the low strings: the curve starts at G3, they can only be reported
    for (int anchor : { 34, 41, 48 })
    {
        const auto* z = calZone (r, anchor);
        check (z != nullptr && ! z->changed, "zone of the %d string is never applied", anchor);
    }
}

/** Wet minus dry in the step-1 and step-5 notes, both band-limited as the mix level measures. */
inline double calWetMinusDry (const cal::Inputs& in, const cal::Result& r)
{
    vm::Settings s = cal::neutralised (in.before);
    r.detectionAfter.applyTo (s);
    r.soundAfter.applyTo (s);
    s.triad = true;
    s.audioHarmony = true;
    s.dryKill = true;
    vm::Settings probe = in.before;
    probe.lowestNote = std::min (in.before.lowestNote, in.instrument.lowest() - 1);
    double wet = 0.0, dry = 0.0;
    for (const auto& t : in.takes)
    {
        if (t.skipped || (t.id.step != cal::Step::openLong && t.id.step != cal::Step::runDetache))
            continue;
        vm::Engine e;
        e.prepare (t.sampleRate);
        vm::MidiEventList ev;
        ev.reserve (4096);
        std::vector<float> l (t.audio.size()), rr (t.audio.size());
        for (size_t pos = 0; pos < t.audio.size(); pos += 128)
        {
            ev.clear();
            e.process (t.audio.data() + pos, (int) std::min<size_t> (128, t.audio.size() - pos), s, ev, l.data() + pos, rr.data() + pos);
        }
        const auto filt = [&t] (const std::vector<float>& x)
        {
            vm::Biquad hp, lp;
            hp.setHighpass (t.sampleRate, 150.0, 0.70710678);
            lp.setLowpass (t.sampleRate, 6000.0, 0.70710678);
            std::vector<double> y (x.size());
            for (size_t i = 0; i < x.size(); ++i)
                y[i] = lp.process (hp.process (x[i]));
            return y;
        };
        const auto fd = filt (t.audio), fl = filt (l), fr = filt (rr);
        for (const auto& n : cal::referenceNotes (cal::measurePass (t, probe), t, in.instrument, r.noiseFloorDb0))
        {
            const size_t a = (size_t) ((n.tOn + 0.08) * t.sampleRate), b = (size_t) ((n.tOff - 0.04) * t.sampleRate);
            for (size_t i = a; i < b && i < fd.size(); ++i)
            {
                wet += 0.5 * (fl[i] * fl[i] + fr[i] * fr[i]);
                dry += fd[i] * fd[i];
            }
        }
    }
    return 10.0 * std::log10 (wet / dry);
}

void calibMix()
{
    vm::Settings before;
    before.triad = true;
    const auto in = calSoundSession (false, before);
    const auto r = calRun (in);
    const auto* ch = calChange (r, "harmonyGainDb");
    check (ch != nullptr && ch->measured && r.soundAfter.harmonyGainDb >= -24.0f && r.soundAfter.harmonyGainDb <= 6.0f,
           "the harmony level is measured (%.1f dB)", (double) r.soundAfter.harmonyGainDb);
    const double wd = calWetMinusDry (in, r);
    check (std::abs (wd - cal::kMixTargetDb) <= 1.0, "rendered again with the result: wet - dry %.2f dB, target %.0f", wd, (double) cal::kMixTargetDb);
    check (r.soundVoices == 2, "close triad at A4: 2 voices besides the violin (%d)", r.soundVoices);

    // the violin itself in the output and loud playing: the level is lowered until the peak fits
    vm::Settings loud = before;
    loud.dryKill = false;
    loud.harmonyGainDb = 0.0f;
    using St = cal::Step;
    CalOptions o;
    o.strings = { 1 };
    o.steps = { St::silence, St::openLong, St::runDetache };
    o.levelDb = -6.0;
    auto inLoud = calSession (cal::Instrument::withStrings (4), o, loud);
    inLoud.measureSound = true;
    const auto rl = calRun (inLoud);
    const auto* cl = calChange (rl, "harmonyGainDb");
    check (cl != nullptr && calHasFinding (rl, "output-peak", cal::Verdict::setup) && cl->after < cl->wanted - 0.4,
           "the output would clip: level %.1f below the wanted %.1f, and a setup finding", cl != nullptr ? cl->after : 0.0,
           cl != nullptr ? cl->wanted : 0.0);

    // a seventh chord measures 3 voices; the rule for every preset (5.3) uses it
    vm::Settings seventh = before;
    seventh.voicing = 1;
    check (cal::detail::voicesAt69 (seventh) == 3, "seventh chord at A4: 3 voices");
    check (std::abs (cal::detail::levelForVoices (-6.0f, 2, 3) - (-6.0f + 10.0f * std::log10 (2.0f / 3.0f))) < 1.0e-4f,
           "2 measured voices, a preset with 3: -1.8 dB");
}

void calibDeterminism()
{
    using St = cal::Step;
    vm::Settings before;
    before.triad = true;
    CalOptions o;
    o.strings = { 0 };
    o.steps = { St::silence, St::openLong, St::openStaccato, St::runDetache };
    o.blips = true;
    auto in = calSession (cal::Instrument::withStrings (4), o, before);
    in.measureSound = true;
    in.professional = true;
    cal::Analyzer::Control c1, c4;
    const auto r1 = cal::Analyzer::run (in, c1, 1);
    const auto r4 = cal::Analyzer::run (in, c4, 4);
    cal::ExportInfo info;
    info.createdAt = "2026-11-28T20:31:05+01:00";
    const auto j1 = cal::detail::reportJsonText (in, r1, info, "pending");
    const auto j4 = cal::detail::reportJsonText (in, r4, info, "pending");
    check (r1.ok && r4.ok && j1 == j4, "1 and 4 threads give the identical report (%zu / %zu bytes)", j1.size(), j4.size());
    check (std::abs (c1.progress.load() - 1.0f) < 1.0e-6f && c1.phase.load() == 2, "progress ends at 1 in the report phase");

    // cancel: stops and says so
    cal::Analyzer::Control cc;
    cc.cancel.store (true);
    const auto rc = cal::Analyzer::run (in, cc, 2);
    check (rc.cancelled && ! rc.ok, "a cancelled analysis is not ok");
}

//==============================================================================
// A minimal JSON reader for the report test: syntax and the key paths ("takes[].id").

struct CalJson
{
    const std::string& t;
    size_t i = 0;
    std::set<std::string> keys;
    std::map<std::string, std::string> scalars;   // path -> raw text of numbers, strings, true/false/null

    explicit CalJson (const std::string& text) : t (text) {}
    void ws() { while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t')) ++i; }
    bool lit (const char* w) { const size_t n = std::strlen (w); if (t.compare (i, n, w) != 0) return false; i += n; return true; }
    bool str (std::string* out)
    {
        if (i >= t.size() || t[i] != '"') return false;
        ++i;
        std::string s;
        while (i < t.size() && t[i] != '"')
        {
            if ((unsigned char) t[i] < 0x20) return false;
            if (t[i] == '\\')
            {
                ++i;
                if (i >= t.size() || std::strchr ("\"\\/bfnrtu", t[i]) == nullptr) return false;
                if (t[i] == 'u') { if (i + 4 >= t.size()) return false; i += 4; }
            }
            s += t[i++];
        }
        if (i >= t.size()) return false;
        ++i;
        if (out != nullptr) *out = s;
        return true;
    }
    bool number()
    {
        const size_t start = i;
        if (i < t.size() && t[i] == '-') ++i;
        while (i < t.size() && (std::isdigit ((unsigned char) t[i]) || t[i] == '.' || t[i] == 'e' || t[i] == 'E' || t[i] == '+' || t[i] == '-')) ++i;
        return i > start && std::isdigit ((unsigned char) t[i - 1]);
    }
    bool value (const std::string& path)
    {
        ws();
        if (i >= t.size()) return false;
        const size_t start = i;
        bool ok = false;
        if (t[i] == '{')
        {
            ++i; ws();
            if (i < t.size() && t[i] == '}') { ++i; return true; }
            while (true)
            {
                ws();
                std::string k;
                if (! str (&k)) return false;
                const std::string p = path.empty() ? k : path + "." + k;
                keys.insert (p);
                ws();
                if (i >= t.size() || t[i] != ':') return false;
                ++i;
                if (! value (p)) return false;
                ws();
                if (i < t.size() && t[i] == ',') { ++i; continue; }
                if (i < t.size() && t[i] == '}') { ++i; return true; }
                return false;
            }
        }
        if (t[i] == '[')
        {
            ++i; ws();
            if (i < t.size() && t[i] == ']') { ++i; return true; }
            while (true)
            {
                if (! value (path + "[]")) return false;
                ws();
                if (i < t.size() && t[i] == ',') { ++i; continue; }
                if (i < t.size() && t[i] == ']') { ++i; return true; }
                return false;
            }
        }
        if (t[i] == '"') ok = str (nullptr);
        else if (lit ("true") || lit ("false") || lit ("null")) ok = true;
        else ok = number();
        if (ok && scalars.count (path) == 0)
            scalars[path] = t.substr (start, i - start);
        return ok;
    }
    bool parse() { if (! value ("")) return false; ws(); return i == t.size(); }
};

inline std::string calReadFile (const std::string& path)
{
    std::ifstream f (path, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

void calibReport()
{
    using St = cal::Step;
    vm::Settings before;
    before.triad = true;
    before.gateDb = -50.0f;
    CalOptions o;
    o.strings = { 0 };
    o.steps = { St::silence, St::openLong, St::runDetache };
    auto in = calSession (cal::Instrument::withStrings (4), o, before);
    in.professional = true;
    in.cameraRan = true;
    in.takes[1].preroll = 480;
    in.takes[1].liveHops.resize (3);
    in.takes[1].liveHops[1].hop = 7;
    in.takes[1].liveHops[1].stageNote = 55;
    in.takes[1].blocks.push_back ({ 100, 128, 2, 123456789ull, 1 });
    for (int i = 0; i < 20; ++i)
        in.camera.push_back ({ 0.033 * i, 1, i % 3 != 0, 0.01f * (float) i, -0.02f, i == 5 });
    auto r = calRun (in);
    r.zones.push_back (cal::SoundZone());
    r.zones.back().coverage = std::numeric_limits<float>::quiet_NaN();
    r.findings.push_back ({ "test-quote", "setup", cal::Verdict::ok, 1, "Ein \"Zitat\" und ein \\ Backslash\nzweite Zeile \xe2\x80\x93 Gr\xc3\xbc\xc3\x9f" "e", "dev", "{}" });

    cal::ExportInfo info;
    info.createdAt = "2026-11-28T20:31:05+01:00";
    info.appVersion = "2.1.0";
    info.profile = "Meine Geige \xe2\x80\x9e" "alt\xe2\x80\x9c";
    info.presetSlot = 3;
    info.presetName = "Ballade";
    info.device = "Test-Interface";
    const std::string dir = cal::detail::temporaryFolder ("viologic-calib-test");
    const std::string folder = dir + "/VioLogic Einmessen 2026-11-28 20-31";
    std::string error;
    std::atomic<float> progress { 0.0f };
    const bool written = cal::writeDiagnosis (folder, in, r, info, error, &progress);
    check (written && error.empty() && std::abs (progress.load() - 1.0f) < 1.0e-6f, "the folder is written (%s)", error.c_str());

    for (const char* f : { "README.txt", "report.json", "session.txt", "takes.tsv", "settings-before.txt", "settings-after.txt",
                           "camera.csv", "telemetry/blocks.csv", "audio/s1-g.wav", "telemetry/s1-g.csv", "telemetry/s1-g-live.csv",
                           "audio/s0-ruhe.wav", "audio/s5-g.wav" })
        check (cal::detail::exists (folder + "/" + f), "%s written", f);
    check (! cal::detail::exists (folder + "/audio/s2-g.wav"), "a skipped take has no file");

    // the WAV back, sample-exact
    std::vector<float> back;
    double rate = 0.0;
    check (vm::wav::read (folder + "/audio/s1-g.wav", back, rate) && back == in.takes[1].audio && std::abs (rate - 48000.0) < 1.0e-9,
           "s1-g.wav reads back sample-exact (%zu samples)", back.size());

    // the folder back into the analysis' inputs
    cal::Inputs again;
    cal::ExportInfo info2;
    std::string why;
    check (cal::readDiagnosis (folder, again, info2, why), "readDiagnosis: %s", why.c_str());
    check (again.takes.size() == in.takes.size() && again.instrument.strings == 4 && again.professional && again.cameraRan,
           "the same session (%zu takes)", again.takes.size());
    bool same = again.takes.size() == in.takes.size();
    for (size_t i = 0; same && i < in.takes.size(); ++i)
        same = again.takes[i].audio == in.takes[i].audio && again.takes[i].skipped == in.takes[i].skipped
            && again.takes[i].preroll == in.takes[i].preroll && cal::takeName (again.takes[i].id, again.instrument)
            == cal::takeName (in.takes[i].id, in.instrument);
    check (same, "every take with its samples, preroll and id");
    check (vm::settingsfile::toText (again.before) == vm::settingsfile::toText (in.before), "the settings before, as text");
    check (again.camera.size() == in.camera.size() && again.camera[5].flick && ! again.camera[3].valid, "the camera samples");
    check (again.takes[1].liveHops.size() == 3 && again.takes[1].liveHops[1].hop == 7 && again.takes[1].liveHops[1].stageNote == 55,
           "the live hops");
    check (again.takes[1].blocks.size() == 1 && again.takes[1].blocks[0].hostTimeNs == 123456789ull, "the block stamps");
    check (info2.profile == info.profile && info2.presetSlot == 3 && info2.presetName == "Ballade", "the export info");
    const auto rAgain = calRun (again);
    check (vm::sameProfileValues (rAgain.detectionAfter, r.detectionAfter), "the replayed analysis gives the same values");

    // report.json: valid JSON with every key of the schema; NaN as null; UTF-8 and escapes intact
    const std::string json = calReadFile (folder + "/report.json");
    CalJson p (json);
    check (p.parse(), "report.json is valid JSON (stopped at byte %zu of %zu)", p.i, json.size());
    for (const char* k : { "schema", "decision", "createdAt", "mode", "app.version", "app.os", "app.cpu", "audio.device",
                           "audio.inputChannel", "audio.sampleRate", "audio.bufferSize", "audio.outputDevice", "instrument.strings",
                           "instrument.openNotes", "instrument.lowestNoteSetting", "instrument.profile", "preset.slot", "preset.name",
                           "preset.harmony", "preset.voicing", "preset.measuredWith", "camera.running", "camera.samples", "files.session",
                           "files.takes", "files.settingsBefore", "files.settingsAfter", "files.camera", "settingsBefore", "settingsAfter",
                           "settingsBefore.gateDb", "settingsAfter.formantCurve",
                           "takes", "takes[].id", "takes[].step", "takes[].stepName", "takes[].string", "takes[].openNote", "takes[].variant",
                           "takes[].file", "takes[].telemetry", "takes[].live", "takes[].seconds", "takes[].prerollSeconds",
                           "takes[].lostSamples", "takes[].interrupted", "takes[].skipped", "takes[].refNotes", "takes[].refNotes[].note",
                           "takes[].refNotes[].on", "takes[].refNotes[].off", "takes[].refNotes[].sustainDb0", "takes[].refNotes[].separated",
                           "takes[].refNotes[].folded", "takes[].metricsBefore.notes", "takes[].metricsAfter.hangP90Ms",
                           "measurements.noiseFloorDb0", "measurements.strings[].open", "measurements.strings[].loudDb0",
                           "measurements.strings[].wetMinusDryDb", "measurements.zones[].anchor", "measurements.zones[].kBefore",
                           "measurements.zones[].cutAfter", "measurements.zones[].kLimit", "measurements.zones[].before.shrillDb",
                           "measurements.zones[].after.dullDb", "measurements.zones[].clickShare", "measurements.zones[].voiceLatencyMs",
                           "measurements.camera.samples", "measurements.camera.zero", "measurements.camera.p95", "measurements.detache.medianMs",
                           "measurements.detache.shareAboveHybridSnap", "changes[].key", "changes[].label", "changes[].scope",
                           "changes[].unit", "changes[].before", "changes[].after", "changes[].wanted", "changes[].limit",
                           "changes[].measured", "changes[].changed", "changes[].reason", "metrics.before.notes", "metrics.after.missed",
                           "metrics.perStep[].step", "findings[].id", "findings[].area", "findings[].verdict", "findings[].severity",
                           "findings[].text", "findings[].dev", "findings[].evidence", "replay" })
        check (p.keys.count (k) == 1, "report.json has %s", k);
    check (p.scalars["schema"] == "\"viologic-calibration/1\"" && p.scalars["decision"] == "\"pending\"", "schema and decision");
    check (json.find ("\"coverage\":null") != std::string::npos, "NaN is written as null");
    check (json.find ("Ein \\\"Zitat\\\" und ein \\\\ Backslash\\nzweite Zeile \xe2\x80\x93 Gr\xc3\xbc\xc3\x9f" "e") != std::string::npos,
           "quotes, backslash and line break escaped, UTF-8 as it is");
    for (const auto& [path, v] : p.scalars)
        if (path == "changes[].scope")
            check (v == "\"profile\"" || v == "\"preset\"", "scope %s", v.c_str());
        else if (path == "findings[].verdict")
            check (v == "\"ok\"" || v == "\"values\"" || v == "\"setup\"" || v == "\"parameter\"" || v == "\"program\"", "verdict %s", v.c_str());

    // the decision changes in place
    check (cal::writeReportJson (folder, in, r, info, "saved"), "writeReportJson");
    const std::string saved = calReadFile (folder + "/report.json");
    CalJson ps (saved);
    check (ps.parse() && ps.scalars["decision"] == "\"saved\"" && saved.size() + 2 == json.size(), "decision saved, the rest the same");

    // the text of the settings after: the calibrated values
    vm::Settings afterText;
    check (vm::settingsfile::fromText (calReadFile (folder + "/settings-after.txt"), afterText)
           && vm::sameProfileValues (cal::DetectionValues::of (afterText, 0.0f), [&] { auto v = r.detectionAfter; v.deadZone = 0.0f; return v; }())
           && afterText.formantCurve == r.soundAfter.formant, "settings-after.txt holds the values after");

    // a second folder of the same name gets " (2)"; the helpers clean up
    check (cal::detail::uniqueFolder (dir, "VioLogic Einmessen 2026-11-28 20-31") == folder + " (2)", "the next folder is \" (2)\"");
    check (! cal::readDiagnosis (dir + "/nothing", again, info2, why) && ! why.empty(), "a missing folder is an error: %s", why.c_str());
    check (cal::detail::removeFolder (dir) && ! cal::detail::exists (dir), "the temporary folder is gone");
}

void calibSettingsText()
{
    // the calibrated fields survive the text the report and the tools use
    vm::Settings e = s21Random (5);
    e.formantCurve = vm::curve::make ({ { 55.0f, 0.12f }, { 60.0f, 0.2f }, { 88.0f, 0.9f } });
    vm::Settings back;
    std::vector<std::string> unknown;
    check (sf::fromText (sf::toText (e) + "calibrationFuture=1\n", back, &unknown), "the text reads back");
    check (unknown.size() == 1 && unknown[0] == "calibrationFuture", "an unknown key is reported, not applied");
    check (vm::sameProfileValues (cal::DetectionValues::of (back, 0.0f), cal::DetectionValues::of (e, 0.0f)),
           "the 13 detection values through the text");
    check (back.formantCurve == e.formantCurve && back.hiCutCurve == e.hiCutCurve && std::abs (back.harmonyGainDb - e.harmonyGainDb) < 1.0e-5f,
           "the sound values through the text");

    // what the result writes stays inside the ranges 2.0 reads (calibration 5.5)
    cal::DetectionValues v;
    v.inputGainDb = 40.0f;
    v.gateDb = -10.0f;
    v.gateOffDb = 5.0f;
    v.deadZone = 0.4f;
    v.lowestNote = 10;
    const auto c = v.clamped();
    check (c.inputGainDb <= 36.0f && c.gateDb <= -20.0f && c.gateOffDb <= c.gateDb && c.deadZone <= 0.25f && c.lowestNote >= 28,
           "clamped to the ranges");
    vm::Settings s;
    c.applyTo (s);
    vm::Settings s2;
    check (sf::fromText (sf::toText (s), s2) && sf::toText (s2) == sf::toText (s), "the clamped values write and read back unchanged");
}

void calibFields()
{
    // copyCalibratedFields: exactly the 16 fields (13 detection, 3 sound), nothing else
    vm::Settings from = s21Random (77), into = s21Differ (from);
    from.formantCurve = vm::curve::flat (0.4f);
    from.hiCutCurve = vm::curve::flat (5000.0f);
    into.formantCurve = vm::curve::defaultFormant();
    into.hiCutCurve = vm::curve::defaultHiCut();
    const vm::Settings untouched = into;
    cal::copyCalibratedFields (from, into);
    int copied = 0, kept = 0;
    for (const auto& f : sf::table())
    {
        const bool profile = f.scope == sf::Field::Scope::profile;
        const bool sound = std::string (f.key) == "harmonyGainDb";
        const double now = f.get (into);
        if (profile || sound)
        {
            check (std::abs (now - f.get (from)) < 1.0e-6, "%s copied", f.key);
            ++copied;
        }
        else
        {
            check (std::abs (now - f.get (untouched)) < 1.0e-6, "%s left alone", f.key);
            ++kept;
        }
    }
    check (into.formantCurve == from.formantCurve && into.hiCutCurve == from.hiCutCurve, "both curves copied");
    check (copied + 2 == 20, "20 calibrated fields (%d table rows + 2 curves; 2.3: + bleedSuppression; 2.4: + its options)", copied);
    check (into.voicingVoices == untouched.voicingVoices && into.freeVoicing == untouched.freeVoicing, "the voices stay");

    // the value sets round trip
    const auto dv = cal::DetectionValues::of (from, 0.12f);
    vm::Settings back;
    dv.applyTo (back);
    check (vm::sameProfileValues (cal::DetectionValues::of (back, 0.12f), dv), "DetectionValues of/applyTo round trip");
    const auto sv = cal::SoundValues::of (from);
    vm::Settings back2;
    sv.applyTo (back2);
    check (back2.formantCurve == from.formantCurve && back2.hiCutCurve == from.hiCutCurve
           && std::abs (back2.harmonyGainDb - from.harmonyGainDb) < 1.0e-6f, "SoundValues of/applyTo round trip");

    // neutralised (critique 2.9): nothing the calibration does not measure acts in its runs
    vm::Settings live = from;
    live.harmonySource = vm::HarmonySource::ExternalChords;
    live.pentaFilter = true;
    live.keyFilter = true;
    live.pentaSustain = true;
    live.freezeSolo = live.freezeHarmony = true;
    live.bowAssist = true;
    live.mpe = true;
    live.enabled = false;
    live.harmonyHall = live.harmonyOffsetAudio = true;
    const auto n = cal::neutralised (live);
    check (! n.harmonyHall && ! n.harmonyOffsetAudio && live.harmonyHall && live.harmonyOffsetAudio,
           "neutralised measures without hall or offset and leaves the saved settings alone");
    check (n.harmonySource == vm::HarmonySource::FixedKey && ! n.pentaFilter && ! n.keyFilter && ! n.freezeSolo
           && ! n.freezeHarmony && ! n.bowAssist && ! n.mpe && n.enabled, "neutralised: FixedKey, no filters, no freezes");
    check (std::abs (n.gateDb - live.gateDb) < 1.0e-6f && n.lowestNote == live.lowestNote && n.voicing == live.voicing,
           "neutralised keeps the rest");

    // the voice-count rule of "Auf alle Presets anwenden" (calibration 5.3): 1 -> 3 voices is -4.8 dB
    check (std::abs (cal::detail::levelForVoices (0.0f, 1, 3) + 4.77f) < 0.05f, "1 -> 3 voices: %.2f dB",
           (double) cal::detail::levelForVoices (0.0f, 1, 3));
    check (std::abs (cal::detail::levelForVoices (-3.0f, 2, 2) + 3.0f) < 1.0e-5f, "same voice count: unchanged");
    check (std::abs (cal::detail::levelForVoices (5.0f, 4, 1) - 6.0f) < 1.0e-5f, "clamped to +6");
    check (std::abs (cal::detail::levelForVoices (-23.0f, 1, 10) + 24.0f) < 1.0e-5f, "clamped to -24");
}

/** About 100 s of a synthetic session through the whole analysis: only with --long. */
void calibEndToEnd()
{
    if (! gLongTests)
    {
        info ("skipped; run with --long");
        return;
    }
    vm::Settings before;   // the 2.0 defaults: 7 strings, guards on, the default curves
    before.triad = true;
    CalOptions o;
    auto in = calSession (cal::Instrument::withStrings (4), o, before);
    in.measureSound = true;
    in.professional = true;
    double audio = 0.0;
    for (const auto& t : in.takes)
        audio += (double) t.audio.size() / t.sampleRate;
    const auto start = std::chrono::steady_clock::now();
    cal::Analyzer::Control control;
    const auto r = cal::Analyzer::run (in, control, 1);
    const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    info ("4-string session, %.0f s of audio: analysis %.1f s on one thread", audio, sec);
    calPrintChanges (r);
    check (r.ok, "the analysis completes");
    check (sec < 60.0, "under 60 s on one thread (%.1f s)", sec);
    check (vm::sameProfileValues (r.detectionAfter.clamped(), r.detectionAfter), "every value in its range");
    check (r.detectionAfter.lowestNote == 55, "4 strings: lowest note 55");
    check (cal::detail::score (r.after) <= cal::detail::score (r.before), "after not worse: score %d -> %d",
           cal::detail::score (r.before), cal::detail::score (r.after));
    check (r.after.missed <= r.before.missed && r.after.octaveErrors <= r.before.octaveErrors && r.after.spurious <= r.before.spurious,
           "no metric worse");
    check (r.soundAfter.harmonyGainDb >= -24.0f && r.soundAfter.harmonyGainDb <= 6.0f, "the level in range");
    const std::string dir = cal::detail::temporaryFolder ("viologic-calib-e2e");
    std::string error;
    check (cal::writeDiagnosis (dir + "/x", in, r, cal::ExportInfo(), error), "the whole folder is written");
    cal::detail::removeFolder (dir);
}
